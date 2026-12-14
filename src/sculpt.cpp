#include <runeal/sculpt.hpp>
#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace runeal {
namespace {
constexpr float infinity=std::numeric_limits<float>::max();
struct Value {
    float distance=infinity;
    unsigned primitive=0;
};
struct Segment {
    vec3 origin,direction,across;
    float start,radius,change,length,blend,offset;
    size_t stroke;
    glm::ivec3 lower,upper;
    float parameter(vec3 p) const {
        if(length<=std::abs(change)) return change>0.f?1.f:0.f;
        // Projection onto the side of a cone with spherical end caps.
        // A plain projection onto the axis would pinch tapering branches.
        float h=glm::dot(p-origin,direction);
        vec3 radial=(p-origin)-direction*h;
        float d=h+offset*glm::length(radial);
        return std::clamp(d/length,0.f,1.f);
    }
    float distance(vec3 p) const {
        float t=parameter(p);
        return glm::length((p-origin)-direction*(length*t))-(radius+change*t);
    }
};

struct FieldLayer {
    std::vector<Value> values;
    std::vector<unsigned> vertices;
    std::vector<glm::ivec2> span;
    explicit FieldLayer(glm::ivec2 cells):values(size_t(cells.x)*cells.y),vertices(values.size()),
          span(cells.y,glm::ivec2(cells.x,0)) {}
    void clear(int width) {
        // Only the region touched on the previous pass needs resetting.
        for(size_t y=0;y<span.size();y++) {
            auto& range=span[y];
            if(range.x<=range.y) {
                std::fill_n(values.data()+y*width+range.x,range.y-range.x+1,Value{});
                range={width,0};
            }
        }
    }
};

struct Grid {
    vec3 origin;
    float dx;
    glm::ivec3 size;
    Grid(Bounds bounds,float spacing):origin(bounds.min-vec3(spacing*3.f)),dx(spacing) {
        vec3 dims=glm::ceil((bounds.max-bounds.min)/dx)+vec3(7);
        if(!(glm::all(glm::lessThan(dims,vec3(1<<24))) && dims.x*dims.y<INT32_MAX))
            throw std::length_error("Sculpture lattice exceeds index range");
        size=glm::ivec3(dims);
    }
    vec3 point(int x,int y,int z) const {return origin+vec3(x,y,z)*dx;}
    glm::ivec3 cell(vec3 p) const {
        return glm::clamp(glm::ivec3(glm::floor((p-origin)/dx)),glm::ivec3(0),size-1);
    }
};

struct Slices {
    const Grid& grid;
    std::vector<Value> working;
    std::vector<size_t> touched;
    explicit Slices(const Grid& grid):grid(grid),working(size_t(grid.size.x)*grid.size.y) {}
    void stamp(const Segment& segment,unsigned id,int z) {
        if(z<segment.lower.z || z>segment.upper.z) return;
        for(int y=segment.lower.y;y<=segment.upper.y;y++)
            for(int x=segment.lower.x;x<=segment.upper.x;x++) {
                size_t j=size_t(y)*grid.size.x+x;
                float d=segment.distance(grid.point(x,y,z));
                if(d>=working[j].distance) continue;
                if(working[j].distance==infinity) touched.push_back(j);
                working[j]={d,id};
            }
    }
    void merge(FieldLayer& layer,std::span<const Segment> segments) {
        for(auto j:touched) {
            auto& existing=layer.values[j];
            auto& candidate=working[j];
            int x=int(j%grid.size.x);
            auto& range=layer.span[j/grid.size.x];
            range.x=std::min(range.x,x);
            range.y=std::max(range.y,x);
            float dist=candidate.distance;
            float amount=segments[candidate.primitive].blend;
            if(existing.distance<infinity) {
                float k=std::min(amount,segments[existing.primitive].blend);
                float overlap=k-std::abs(existing.distance-dist);
                if(overlap>0) amount=0.25f*overlap*overlap/k;
                else amount=0;
                if(existing.distance>dist) existing=candidate;
                existing.distance-=amount;
            } else existing=candidate;
            candidate={};
        }
        touched.clear();
    }
    void at(int z,std::span<const Segment> segments,FieldLayer& layer) {
        layer.clear(grid.size.x);
        for(unsigned i=0;i<segments.size();i++) {
            stamp(segments[i],i,z);
            // Accumulate one distance per stroke before the smooth minimum.
            // This keeps subdivision of a straight stroke from leaving lumps.
            if(i+1==segments.size() || segments[i].stroke!=segments[i+1].stroke)
                merge(layer,segments);
        }
    }
};

// Surface nets. A mixed-sign lattice cell receives one vertex at the
// centroid of its edge crossings. The gradient of the trilinear field
// gives a continuous normal without requiring extra layers of storage.
struct Crossings {
    vec3 point{0},normal{0};
    unsigned nearest=0;
    float distance=infinity;
    explicit Crossings(const Value (&corners)[8]) {
        unsigned count=0;
        for(int axis=0;axis<3;axis++) {
            int offset=1<<axis;
            for(int i=0;i<8;i++) {
                if(i&offset) continue;
                auto a=corners[i],b=corners[i+offset];
                if((a.distance<0)==(b.distance<0)) continue;
                vec3 v(i&1,(i>>1)&1,(i>>2)&1);
                v[axis]=a.distance/(a.distance-b.distance);
                point+=v;
                count++;
                Value close=std::abs(a.distance)<std::abs(b.distance)?a:b;
                if(std::abs(close.distance)<distance) {
                    distance=std::abs(close.distance);
                    nearest=close.primitive;
                }
            }
        }
        point/=float(count);
        for(int axis=0;axis<3;axis++) {
            int u=(axis+1)%3,v=(axis+2)%3;
            for(int i=0;i<4;i++) {
                int j=(i&1)*(1<<u)+(i>>1)*(1<<v);
                float weight=(i&1?point[u]:1.f-point[u])*(i&2?point[v]:1.f-point[v]);
                normal[axis]+=weight*(corners[j+(1<<axis)].distance-corners[j].distance);
            }
        }
        normal=glm::dot(normal,normal)>1.e-21f?glm::normalize(normal):vec3(0,1,0);
    }
};

void connect(Geometry& g,bool negative,unsigned a,unsigned b,unsigned c,unsigned d) {
    // Use the shorter diagonal on saddles and narrow features.
    auto length2=[&](unsigned i,unsigned j) {
        vec3 d=g.mesh.vertices[i].position-g.mesh.vertices[j].position;
        return glm::dot(d,d);
    };
    if(!negative) std::swap(b,d);
    if(length2(a,c)<=length2(b,d)) g.quad(a,b,c,d);
    else g.quad(b,c,d,a);
}
} // namespace


void Sculpture::stroke(std::span<const vec4> path,vec3 colour,float blend) {
    if(path.empty() || !(blend>=0 && std::isfinite(blend)) || !std::isfinite(glm::length(colour)))
        throw std::invalid_argument("Invalid brush");
    for(auto p:path) {
        if(!(p.w>0.f && std::isfinite(glm::length(p))))
            throw std::invalid_argument("Invalid brush point");
    }
    strokes.push_back({std::vector<vec4>(path.begin(),path.end()),colour,blend});
}
void Sculpture::ball(vec3 p,float radius,vec3 colour,float blend) {
    vec4 sample(p,radius);
    stroke(std::span(&sample,1),colour,blend);
}
Mesh Sculpture::build(float cellSize,const Detail& detail) const {
    if(!(cellSize>0 && std::isfinite(cellSize)) || strokes.empty())
        throw std::invalid_argument("Invalid sculpture or resolution");
    Bounds bounds;
    for(auto& s:strokes) {
        for(auto p:s.points) {
            auto margin=p.w*(1+s.blend);
            bounds.expand(vec3(p)-margin);
            bounds.expand(vec3(p)+margin);
        }
    }
    Grid grid(bounds,cellSize);
    std::vector<Segment> segments;
    for(size_t id=0;id<strokes.size();id++) {
        auto& stroke=strokes[id];
        float arc=0;
        vec3 across(1,0,0);
        for(size_t i=0;i<std::max(size_t(1),stroke.points.size()-1);i++) {
            auto a=stroke.points[i],b=stroke.points[std::min(i+1,stroke.points.size()-1)];
            vec3 delta=vec3(b-a);
            float length=glm::length(delta);
            vec3 dir=length>1e-10f?delta/length:vec3(0,1,0);
            if(std::abs(glm::dot(dir,across))>0.992f)
                across=std::abs(dir.y)<0.98f?vec3(0,1,0):vec3(0,0,1);
            across=glm::normalize(across-dir*glm::dot(dir,across));
            float change=b.w-a.w;
            float offset=length>std::abs(change)?change/std::sqrt(length*length-change*change):0;
            float k=std::min(a.w,b.w)*stroke.blend;
            float margin=k+cellSize*2.5f;
            auto lo=glm::min(vec3(a)-a.w,vec3(b)-b.w)-margin;
            auto hi=glm::max(vec3(a)+a.w,vec3(b)+b.w)+margin;
            segments.push_back({vec3(a),dir,across,arc,a.w,change,length,k,offset,id,
                                grid.cell(lo),grid.cell(hi)});
            arc+=length;
        }
    }
    if(segments.size()>=UINT32_MAX) throw std::length_error("Too many brush segments");
    Geometry geometry;
    Slices sampler(grid);
    int nx=grid.size.x;
    FieldLayer layers[2]={FieldLayer(grid.size),FieldLayer(grid.size)};
    sampler.at(0,segments,layers[0]);
    for(int z=0;z<grid.size.z-1;z++) {
        auto& a=layers[z&1];
        auto& b=layers[(z+1)&1];
        sampler.at(z+1,segments,b);
        for(int y=0;y<grid.size.y-1;y++) {
            int first=std::min({a.span[y].x,a.span[y+1].x,b.span[y].x,b.span[y+1].x})-1;
            int last=std::max({a.span[y].y,a.span[y+1].y,b.span[y].y,b.span[y+1].y});
            for(int x=std::max(0,first);x<=std::min(nx-2,last);x++) {
                int i=y*nx+x;
                Value c[]={a.values[i],a.values[i+1],a.values[i+nx],a.values[i+nx+1],
                           b.values[i],b.values[i+1],b.values[i+nx],b.values[i+nx+1]};
                bool negative=c[0].distance<0;
                unsigned mask=0;
                for(int k=1;k<8;k++) mask|=unsigned((c[k].distance<0)!=negative)<<k;
                if(!mask) continue;
                auto hit=Crossings(c);
                auto& segment=segments[hit.nearest];
                vec3 p=grid.point(x,y,z)+grid.dx*hit.point;
                float t=segment.parameter(p);
                auto sideways=glm::cross(segment.direction,segment.across);
                float u=std::atan2(glm::dot(hit.normal,sideways),glm::dot(hit.normal,segment.across));
                float length=segment.start+segment.length*t;
                auto& stroke=strokes[segment.stroke];
                Vertex v{p,hit.normal,{u*stroke.points.front().w,length},vec4(stroke.colour,1)};
                if(detail)
                    detail(v,{segment.direction,segment.radius+t*segment.change,length,segment.stroke});
                if(geometry.mesh.vertices.size()>=UINT32_MAX)
                    throw std::length_error("Surface exceeds index range");
                auto k=b.vertices[i]=geometry.vertex(v);
                // The other three vertices of each of these quads have
                // already been produced in the scan over Z, then Y, then X.
                if(mask&2) connect(geometry,negative,k,b.vertices[i-nx],a.vertices[i-nx],a.vertices[i]);
                if(mask&4) connect(geometry,negative,k,a.vertices[i],a.vertices[i-1],b.vertices[i-1]);
                if(mask&16) connect(geometry,negative,k,b.vertices[i-1],b.vertices[i-nx-1],b.vertices[i-nx]);
            }
        }
    }
    if(geometry.mesh.indices.empty()) throw std::runtime_error("No isosurface, reduce cell size");
    return geometry.finish();
}
} // namespace runeal

