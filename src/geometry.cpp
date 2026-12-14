#include <runeal/geometry.hpp>

#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <unordered_map>

namespace runeal {
namespace {
vec3 tangent(vec3 axis) {
    return glm::normalize(glm::cross(axis, std::abs(axis.y)<0.85f ? vec3(0,1,0) : vec3(1,0,0)));
}
vec3 normalized(vec3 v) {
    if(!(glm::dot(v,v)>1e-16f)) throw std::invalid_argument("Degenerate edge");
    return glm::normalize(v);
}
}
uint32_t Geometry::vertex(Vertex v) {
    mesh.vertices.push_back(v);
    return uint32_t(mesh.vertices.size()-1);
}
void Geometry::triangle(uint32_t a,uint32_t b,uint32_t c) {
    mesh.indices.insert(mesh.indices.end(), {a,b,c});
}
void Geometry::quad(uint32_t a,uint32_t b,uint32_t c,uint32_t d) {
    triangle(a,b,c); triangle(a,c,d);
}
void Geometry::face(vec3 a,vec3 b,vec3 c,vec3 d,vec3 col,float ao) {
    vec3 n = normalized(glm::cross(b-a,d-a));
    auto base = vertex({a,n,{0,0},vec4(col,1),{ao,0}});
    vertex({b,n,{1,0},vec4(col,1),{ao,0}});
    vertex({c,n,{1,1},vec4(col,1),{ao,0}});
    vertex({d,n,{0,1},vec4(col,1),{ao,0}});
    quad(base,base+1,base+2,base+3);
}
// Offset the six faces of the inner box by a sphere. Adjacent patches
// have identical boundary positions and normals but independent UVs.
void Geometry::roundedBox(const mat4& transform,vec3 color,float radius,int segments) {
    if(!(radius>0 && segments>=1 && segments<=32))
        throw std::invalid_argument("Invalid box fillet");
    glm::mat3 axes(transform);
    vec3 half;
    for(int i=0;i<3;i++) {
        float span=glm::length(axes[i]);
        if(!(span>1.e-7f)) throw std::invalid_argument("Degenerate rounded box");
        axes[i]/=span;
        half[i]=span*0.5f;
    }
    float determinant=glm::determinant(axes);
    if(!(std::abs(determinant)>1.e-6f)) throw std::invalid_argument("Degenerate rounded box axes");
    glm::mat3 normals=glm::transpose(glm::inverse(axes));
    radius=std::min(radius,0.91f*std::min({half.x,half.y,half.z}));
    auto core=half-radius;
    int width=2*(segments+1);
    auto sample=[&](int k,float extent) {
        int h=std::min(k,width-1-k);
        float v=extent-radius*(float(h)/segments);
        return k<=segments?-v:v;
    };
    for(int i=0;i<3;i++) for(int s:{-1,1}) {
        int u=(i+1)%3,v=(i+2)%3;
        for(int y=0;y<width;y++) for(int x=0;x<width;x++) {
            vec3 p;
            p[i]=s*half[i];
            p[u]=sample(x,half[u]);
            p[v]=sample(y,half[v]);
            vec3 inside=glm::clamp(p,-core,core);
            vec3 n=glm::normalize(p-inside);
            vec3 q=inside+n*radius;
            vec2 uv=vec2(q[u]/half[u],q[v]/half[v])*0.5f+0.5f;
            auto k=vertex({vec3(transform[3])+axes*q,glm::normalize(normals*n),uv,vec4(color,1)});
            if(x && y) {
                if(determinant*s>0) quad(k-width-1,k-width,k,k-1);
                else quad(k-width-1,k-1,k,k-width);
            }
        }
    }
}
void Geometry::box(const mat4& m,vec3 col) {
    if(edgeRadius>0.f) {
        roundedBox(m,col,edgeRadius,edgeSegments);
        return;
    }
    vec3 mid(m[3]);
    for (int i=0;i<3;i++) {
        vec3 x=vec3(m[(i+1)%3])*0.5f, y=vec3(m[(i+2)%3])*0.5f;
        vec3 a=mid+vec3(m[i])*0.5f, b=mid-vec3(m[i])*0.5f;
        face(a-x-y,a+x-y,a+x+y,a-x+y,col);
        face(b+x-y,b-x-y,b-x+y,b+x+y,col);
    }
}
void Geometry::box(vec3 mid,vec3 size,vec3 col) {box(place(mid,size),col);}
void Geometry::beam(vec3 a,vec3 b,vec2 widths,vec3 col) {
    vec3 d=normalized(b-a), x=tangent(d);
    box(mat4(vec4(x*widths.x,0),vec4(glm::cross(d,x)*widths.y,0),vec4(b-a,0),vec4((a+b)*0.5f,1)),col);
}
void Geometry::cylinder(vec3 a,vec3 b,float r0,float r1,vec3 col,int sides,bool caps) {
    if(sides<3 || r0<0 || r1<0) throw std::invalid_argument("Invalid cylinder");
    vec3 d=normalized(b-a), x=tangent(d), y=glm::cross(d,x);
    float slope = (r0-r1)/glm::length(b-a);
    uint32_t center = uint32_t(mesh.vertices.size());
    if(caps) {
        vertex({a,-d,{0.5f,0.5f},vec4(col,1)});
        vertex({b, d,{0.5f,0.5f},vec4(col,1)});
    }
    for(int j=0;j<=sides;j++) {
        float u=float(j)/sides;
        float angle=glm::two_pi<float>()*u;
        vec2 uv=vec2(std::cos(angle),std::sin(angle));
        vec3 q=x*uv.x+y*uv.y, n=glm::normalize(q+d*slope);
        uint32_t base=vertex({a+r0*q,n,{u,0},vec4(col,1)});
        vertex({b+r1*q,n,{u,1},vec4(col,1)});
        if(caps) {
            vertex({a+r0*q,-d,0.5f+0.5f*uv,vec4(col,1)});
            vertex({b+r1*q, d,0.5f+0.5f*uv,vec4(col,1)});
        }
        if(!j) continue;
        uint32_t prev=base-(caps?4:2);
        quad(prev,base,base+1,prev+1);
        if(caps && r0>0) triangle(center,base+2,prev+2);
        if(caps && r1>0) triangle(center+1,prev+3,base+3);
    }
}
void Geometry::tube(std::span<const vec4> points, vec3 colour, int sides) {
    if(points.size()<2 || sides<3) throw std::invalid_argument("Invalid tube");
    vec3 axis=tangent(normalized(vec3(points[1]-points[0])));
    float distance=0;
    for(size_t i=0;i<points.size();i++) {
        vec3 d=normalized(vec3(points[std::min(i+1,points.size()-1)]-points[i?i-1:i]));
        if(i) distance+=glm::length(vec3(points[i]-points[i-1]));
        if(std::abs(glm::dot(d,axis))>0.999f) axis=tangent(d);
        vec3 y=glm::normalize(glm::cross(d,axis));
        axis=glm::cross(y,d);
        for(int j=0;j<=sides;j++) {
            float u=float(j)/sides;
            float a=glm::two_pi<float>()*u;
            vec3 n=axis*std::cos(a)+y*std::sin(a);
            uint32_t index=vertex({vec3(points[i])+n*points[i].w,n,{u,distance},vec4(colour,1)});
            if(i && j) quad(index-sides-2,index-sides-1,index,index-1);
        }
    }
}
void Geometry::sweep(std::span<const vec3> path,std::span<const vec2> section,
                     vec3 initialUp,vec3 colour,bool caps) {
    if(path.size()<2 || section.size()<3) throw std::invalid_argument("Invalid sweep");
    const size_t count=section.size();
    auto distances=[](auto points,bool closed){
        std::vector<float> arc(points.size()+int(closed));
        for(size_t i=1;i<arc.size();i++) {
            float step=glm::length(points[i%points.size()]-points[i-1]);
            if(!(step>1e-7f)) throw std::invalid_argument("Invalid sweep edge");
            arc[i]=arc[i-1]+step;
        }
        for(auto& a:arc) a/=arc.back();
        return arc;
    };
    const auto along=distances(path,false),around=distances(section,true);
    std::vector<vec2> normals(count);
    vec2 average(0);
    for(size_t i=0;i<count;i++) {
        vec2 before=glm::normalize(section[i]-section[(i+count-1)%count]);
        vec2 after=glm::normalize(section[(i+1)%count]-section[i]);
        auto bisector=before+after;
        if(!(glm::dot(bisector,bisector)>1e-10f))
            throw std::invalid_argument("Folded sweep profile");
        normals[i]=glm::normalize(vec2(bisector.y,-bisector.x));
        average+=section[i];
    }
    average/=float(count);
    vec3 direction=normalized(path[1]-path[0]);
    vec3 right=normalized(glm::cross(initialUp,direction));
    for(size_t i=0;i<path.size();i++) {
        vec3 d=normalized(path[std::min(i+1,path.size()-1)]-path[i?i-1:i]);
        // Shortest rotation that aligns consecutive tangents. Parallel
        // transport works even where a Frenet frame would flip at inflection.
        vec3 axis=glm::cross(direction,d);
        float divisor=1+glm::dot(direction,d);
        if(divisor<1e-6f) throw std::invalid_argument("Reverse sweep tangent");
        right+=glm::cross(axis,right)+glm::cross(axis,glm::cross(axis,right))/divisor;
        auto up=normalized(glm::cross(d,right));
        right=glm::cross(up,d);
        direction=d;
        auto offset=[&](vec2 p){return right*p.x+up*p.y;};
        for(size_t j=0;j<=count;j++) {
            auto k=vertex({path[i]+offset(section[j%count]),offset(normals[j%count]),
                      {around[j],along[i]},vec4(colour,1)});
            if(i && j) quad(k-count-2,k-count-1,k,k-1);
        }
    }
    if(!caps) return;
    uint32_t first=uint32_t(mesh.vertices.size()-path.size()*(count+1));
    for(int end=0;end<=1;end++) {
        vec3 d=end?direction:normalized(path[0]-path[1]);
        size_t start=first+(end?path.size()-1:0)*(count+1);
        vec3 mid(0);
        uint32_t center=vertex({mid,d,average,vec4(colour,1)});
        for(size_t j=0;j<count;j++) {
            auto p=mesh.vertices[start+j].position;
            mid+=p;
            vertex({p,d,section[j],vec4(colour,1)});
        }
        mesh.vertices[center].position=mid/float(count);
        for(size_t j=0;j<count;j++) {
            auto a=uint32_t(center+1+j),b=uint32_t(center+1+(j+1)%count);
            if(end) triangle(center,a,b);
            else triangle(center,b,a);
        }
    }
}
void Geometry::sphere(const mat4& m,vec3 colour,int slices,int rings) {
    if(slices<3 || rings<2) throw std::invalid_argument("Invalid sphere");
    glm::mat3 nm=glm::transpose(glm::inverse(glm::mat3(m)));
    for(int j=0;j<=rings;j++) {
        float v=float(j)/rings;
        float a=v*glm::pi<float>();
        for(int i=0;i<=slices;i++) {
            float u=float(i)/slices;
            float b=glm::two_pi<float>()*u;
            vec3 q(std::sin(a)*std::cos(b),std::cos(a),std::sin(a)*std::sin(b));
            uint32_t idx=vertex({vec3(m*vec4(q,1)),glm::normalize(nm*q),{u,v},vec4(colour,1)});
            if(i && j) quad(idx-slices-2,idx-slices-1,idx,idx-1);
        }
    }
}
void Geometry::icosphere(const mat4& m,vec3 colour,int subdivisions) {
    float determinant=glm::determinant(glm::mat3(m));
    if(subdivisions<0 || subdivisions>8 || !(std::abs(determinant)>1.e-18f))
        throw std::invalid_argument("Invalid geodesic sphere");
    size_t scale=size_t(1)<<(2*subdivisions);
    if(mesh.vertices.size()+scale*10+2>UINT32_MAX)
        throw std::length_error("Geometry exceeds the 32-bit index range");
    constexpr float t=glm::golden_ratio<float>();
    std::vector<vec3> points{{-1,t,0},{1,t,0},{-1,-t,0},{1,-t,0},
                             {0,-1,t},{0,1,t},{0,-1,-t},{0,1,-t},
                             {t,0,-1},{t,0,1},{-t,0,-1},{-t,0,1}};
    points.reserve(scale*10+2);
    for(auto& point:points) point=glm::normalize(point);
    std::vector<glm::uvec3> faces{
        {0,11,5},{0,5,1},{0,1,7},{0,7,10},{0,10,11},
        {1,5,9},{5,11,4},{11,10,2},{10,7,6},{7,1,8},
        {3,9,4},{3,4,2},{3,2,6},{3,6,8},{3,8,9},
        {4,9,5},{2,4,11},{6,2,10},{8,6,7},{9,8,1}};
    for(int level=0;level<subdivisions;level++) {
        std::vector<glm::uvec3> child;
        std::unordered_map<uint64_t,uint32_t> midpoints;
        child.reserve(faces.size()*4);
        midpoints.reserve(faces.size()*3/2);
        auto between=[&](uint32_t a,uint32_t b) {
            uint64_t key=(uint64_t(std::min(a,b))<<32)|std::max(a,b);
            auto [it,added]=midpoints.emplace(key,uint32_t(points.size()));
            if(added) points.push_back(glm::normalize(points[a]+points[b]));
            return it->second;
        };
        for(auto f:faces) {
            uint32_t a=between(f.x,f.y),b=between(f.y,f.z),c=between(f.z,f.x);
            child.insert(child.end(),{{f.x,a,c},{f.y,b,a},{f.z,c,b},{a,b,c}});
        }
        faces.swap(child);
    }
    uint32_t base=uint32_t(mesh.vertices.size());
    glm::mat3 nm=glm::transpose(glm::inverse(glm::mat3(m)));
    mesh.vertices.reserve(mesh.vertices.size()+points.size());
    mesh.indices.reserve(mesh.indices.size()+faces.size()*3);
    for(auto p:points) {
        auto uv=vec2(p.x,p.z)*0.5f+0.5f;
        vertex({vec3(m*vec4(p,1)),glm::normalize(nm*p),uv,vec4(colour,1)});
    }
    for(auto f:faces) {
        if(determinant<0) std::swap(f.y,f.z);
        triangle(base+f.x,base+f.y,base+f.z);
    }
}
void Geometry::append(const Mesh& source,const mat4& transform,vec3 tint) {
    if(&source==&mesh) throw std::invalid_argument("Cannot append a mesh to itself");
    if(!mesh.vertices.empty() && mesh.influences.empty()!=source.influences.empty())
        throw std::invalid_argument("Cannot merge rigid and skinned geometry");
    if(mesh.vertices.size()+source.vertices.size()>UINT32_MAX)
        throw std::length_error("Geometry exceeds the 32-bit index range");
    uint32_t start=uint32_t(mesh.vertices.size());
    glm::mat3 normal=glm::transpose(glm::inverse(glm::mat3(transform)));
    mesh.influences.insert(mesh.influences.end(),source.influences.begin(),source.influences.end());
    for(auto v:source.vertices) {
        v.position=vec3(transform*vec4(v.position,1));
        v.normal=glm::normalize(normal*v.normal);
        v.color*=vec4(tint,1);
        vertex(v);
    }
    for(auto i:source.indices) mesh.indices.push_back(start+i);
}
Mesh Geometry::finish() {
    Mesh result=std::move(mesh);
    mesh={};
    result.validate();
    return result;
}

// PCG permutation with a compact 32-bit LCG state.
uint32_t Random::next() {
    state=state*747796405u+2891336453u;
    uint32_t w=((state>>((state>>28)+4))^state)*277803737u;
    return (w>>22)^w;
}
float Random::unit() { return float(next()>>8)*(1.0f/16777216.f); }
float Random::range(float a,float b) { return a+(b-a)*unit(); }
int Random::integer(int a,int b) {
    if(a>b) throw std::invalid_argument("Invalid random range");
    uint64_t count=uint64_t(int64_t(b)-a)+1;
    return int(a+int64_t((uint64_t(next())*count)>>32));
}
vec2 Random::rectangle(vec2 lo,vec2 hi) {
    // Sequence the draws explicitly: C++ does not specify function argument order.
    float y=range(lo.y,hi.y);
    float x=range(lo.x,hi.x);
    return {x,y};
}
vec2 Random::disk() {
    float a=unit()*glm::two_pi<float>();
    return std::sqrt(unit())*vec2(std::cos(a),std::sin(a));
}
vec3 Random::direction() {
    float y=range(-1,1);
    float r=std::sqrt(std::max(0.f,1-y*y));
    float a=unit()*glm::two_pi<float>();
    return {r*std::cos(a),y,r*std::sin(a)};
}
} // namespace runeal
