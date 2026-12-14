#include <runeal/geometry.hpp>
#include "workers.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace runeal {
namespace {
constexpr vec2 gradients[]={{1,0},{-1,0},{0,1},{0,-1},
    {0.707107f,0.707107f},{-0.707107f,0.707107f},{0.707107f,-0.707107f},{-0.707107f,-0.707107f}};
vec2 rotateOctave(vec2 p) { return {0.8f*p.x-0.6f*p.y,0.6f*p.x+0.8f*p.y}; }
}
float Noise::operator()(vec2 p) const {
    glm::ivec2 i(glm::floor(p));
    vec2 f=glm::fract(p);
    vec2 s=f*f*f*(f*(f*6.f-15.f)+10.f);
    auto corner=[&](int x,int z) {
        uint32_t h=seed ^ (uint32_t(i.x+x)*0x8da6b343u) ^ (uint32_t(i.y+z)*0xd8163841u);
        h^=h>>16; h*=0x7feb352du; h^=h>>15; h*=0x846ca68bu; h^=h>>16;
        return glm::dot(gradients[h&7],f-vec2(x,z));
    };
    return 1.54f*glm::mix(glm::mix(corner(0,0),corner(1,0),s.x),
                          glm::mix(corner(0,1),corner(1,1),s.x),s.y);
}
float Noise::volume(vec3 p) const {
    constexpr vec3 directions[12]={{1,1,0},{1,-1,0},{-1,1,0},{-1,-1,0},
                                  {1,0,1},{1,0,-1},{-1,0,1},{-1,0,-1},
                                  {0,1,1},{0,1,-1},{0,-1,1},{0,-1,-1}};
    glm::ivec3 i(glm::floor(p));
    vec3 f=glm::fract(p);
    vec3 s=f*f*f*(f*(f*6.f-15.f)+10.f);
    auto corner=[&](int x,int y,int z) {
        uint32_t h=seed ^ ((uint32_t(i.x)+x)*0x8da6b343u) ^
                   ((uint32_t(i.y)+y)*0xd8163841u) ^ ((uint32_t(i.z)+z)*0xcb1ab31fu);
        h^=h>>16; h*=0x7feb352du; h^=h>>15; h*=0x846ca68bu; h^=h>>16;
        return glm::dot(directions[h%12],f-vec3(x,y,z));
    };
    auto plane=[&](int z) {
        return glm::mix(glm::mix(corner(0,0,z),corner(1,0,z),s.x),
                        glm::mix(corner(0,1,z),corner(1,1,z),s.x),s.y);
    };
    return glm::mix(plane(0),plane(1),s.z);
}
float Noise::fbm(vec3 p,int octaves,float persistence) const {
    // Orthonormal rotations keep the octave lattices uncorrelated.
    constexpr glm::mat3 spin{0.8f,-0.48f,0.36f,0.6f,0.64f,-0.48f,0.f,0.6f,0.8f};
    float a=0.65f, value=0;
    for(int i=0;i<octaves;i++) {
        value+=a*volume(p);
        a*=persistence;
        p=(spin*p)*2.03f+vec3(2.17f,3.31f,7.25f);
    }
    return value;
}
float Noise::fbm(vec2 p,int octaves,float persistence) const {
    float a=0.65f, value=0;
    for(int i=0;i<octaves;i++) {
        value+=a*(*this)(p);
        a*=persistence;
        p=rotateOctave(p)*2.03f+vec2(2.17f,3.31f);
    }
    return value;
}
float Noise::ridges(vec2 p,int octaves) const {
    float weight=1, amp=0.55f, value=0;
    for(int i=0;i<octaves;i++) {
        float h=1.f-std::abs((*this)(p));
        h=h*h*weight;
        value+=amp*h;
        weight=std::clamp(h*1.9f,0.f,1.f);
        amp*=0.51f;
        p=rotateOctave(p)*2.09f+vec2(13.73f,-1.63f);
    }
    return value;
}

HeightField::HeightField(vec2 origin,vec2 size,glm::uvec2 resolution,
                         const std::function<float(vec2)>& fn,unsigned workers)
    :start(origin),span(size),cells(resolution) {
    if(!cells.x || !cells.y || !(size.x>0 && size.y>0) ||
       !std::isfinite(size.x+size.y) || !std::isfinite(start.x) || !std::isfinite(start.y) ||
       (uint64_t(cells.x)+1)*(uint64_t(cells.y)+1) > UINT32_MAX || cells.x==UINT32_MAX || cells.y==UINT32_MAX)
        throw std::invalid_argument("Invalid height field dimensions");
    step=span/vec2(cells);
    heights.resize(size_t(cells.x+1)*(cells.y+1));
    auto row=[&](size_t y) {
        for(unsigned x=0;x<=cells.x;x++) {
            float h=fn(start+step*vec2(x,y));
            if(!std::isfinite(h)) throw std::invalid_argument("Invalid terrain elevation");
            heights[x+y*(cells.x+1)]=h;
        }
    };
    if(workers>1) detail::Workers(std::min(workers,cells.y+1)).run(cells.y+1,row);
    else for(unsigned y=0;y<=cells.y;y++) row(y);
}
float HeightField::sample(glm::uvec2 p) const {
    return heights[p.x+p.y*(cells.x+1)];
}
bool HeightField::contains(vec2 p) const {
    return glm::all(glm::greaterThanEqual(p,start)) && glm::all(glm::lessThanEqual(p,start+span));
}
float HeightField::at(vec2 p) const {
    // Match the triangulation in build() even on steep quads.
    vec2 g=glm::clamp((p-start)/step,vec2(0),vec2(cells));
    auto i=glm::min(glm::uvec2(g),cells-1u);
    vec2 uv=g-vec2(i);
    float a=sample(i), b=sample(i+glm::uvec2(1,0)), c=sample(i+glm::uvec2(0,1)), d=sample(i+1u);
    if(uv.x+uv.y<=1) return a+(b-a)*uv.x+(c-a)*uv.y;
    return d+(b-d)*(1-uv.y)+(c-d)*(1-uv.x);
}
vec3 HeightField::normal(vec2 p) const {
    // Use one-sided differences at the outer boundary, without flattening slopes.
    p=glm::clamp(p,start,start+span);
    vec2 a=glm::max(start,p-step), b=glm::min(start+span,p+step);
    float dx=(at({a.x,p.y})-at({b.x,p.y}))/(b.x-a.x);
    float dz=(at({p.x,a.y})-at({p.x,b.y}))/(b.y-a.y);
    return glm::normalize(vec3(dx,1,dz));
}
Mesh HeightField::build(const Paint& paint,unsigned stride) const {
    return tile({0,0},cells,paint,stride);
}
Mesh HeightField::tile(glm::uvec2 first,glm::uvec2 count,const Paint& paint,unsigned stride,float skirtDepth) const {
    if(!stride || !(skirtDepth>=0) || !count.x || !count.y || count.x%stride || count.y%stride ||
       glm::any(glm::greaterThan(first,cells)) || glm::any(glm::greaterThan(count,cells-first)))
        throw std::invalid_argument("Tile outside field or stride does not divide tile");
    Geometry g;
    unsigned row=count.x/stride+1,rows=count.y/stride+1;
    g.mesh.vertices.reserve(size_t(row)*rows+2*(row+rows));
    g.mesh.indices.reserve(size_t(row-1)*(rows-1)*6+12*(row+rows));
    for(unsigned y=0;y<=count.y;y+=stride) {
        for(unsigned x=0;x<=count.x;x+=stride) {
            auto cell=first+glm::uvec2(x,y);
            vec2 q=start+vec2(cell)*step;
            vec3 pos(q.x,sample(cell),q.y), n=normal(q);
            auto i=g.vertex({pos,n,vec2(cell)/vec2(cells),vec4(paint(pos,n),1)});
            if(x && y) {
                g.triangle(i-row-1,i-1,i-row);
                g.triangle(i-row,i-1,i);
            }
        }
    }
    if(skirtDepth>0) {
        auto skirt=[&](unsigned start,unsigned increment,unsigned n) {
            for(unsigned i=0;i<n;i++) {
                auto index=start+i*increment;
                auto v=g.mesh.vertices[index];
                v.position.y-=skirtDepth;
                auto lower=g.vertex(v);
                if(i) g.quad(index-increment,index,lower,lower-1);
            }
        };
        skirt(0,1,row); skirt(row*(rows-1),1,row);
        skirt(0,row,rows); skirt(row-1,row,rows);
    }
    return g.finish();
}
void HeightField::erode(int passes,float talus,float transfer) {
    if(passes<0 || !(talus>=0 && std::isfinite(talus)) || !(transfer>=0 && transfer<=0.25f))
        throw std::invalid_argument("Invalid thermal erosion parameters");
    std::vector<float> delta(heights.size());
    for(int k=0;k<passes;k++) {
        std::fill(delta.begin(),delta.end(),0.f);
        auto move=[&](size_t i,size_t j,float distance) {
            float diff=heights[i]-heights[j];
            float amount=std::copysign(std::max(0.f,std::abs(diff)-distance*talus)*transfer,diff);
            delta[i]-=amount; delta[j]+=amount;
        };
        for(unsigned y=0;y<=cells.y;y++) for(unsigned x=0;x<=cells.x;x++) {
            size_t i=x+(cells.x+1)*y;
            if(x<cells.x) move(i,i+1,step.x);
            if(y<cells.y) move(i,i+cells.x+1,step.y);
        }
        for(size_t i=0;i<heights.size();i++) heights[i]+=delta[i];
    }
}
void HeightField::rain(const RainErosion& storm) {
    auto unit=[](float x) {return x>=0 && x<=1;};
    if(!storm.lifetime || !unit(storm.inertia) || !unit(storm.erosion) ||
       !unit(storm.deposition) || !unit(storm.evaporation) ||
       !(storm.capacity>=0 && std::isfinite(storm.capacity)))
        throw std::invalid_argument("Invalid hydraulic erosion parameters");
    if(!storm.droplets || !storm.erosion || !storm.capacity) return;
    const unsigned pitch=cells.x+1;
    const float stride=std::min(step.x,step.y);
    const vec2 interval=stride/step;
    // The height and its first derivatives come from the same bilinear
    // patch. A piecewise planar gradient would bias streams toward a diagonal.
    struct Patch {
        uint32_t base;
        vec2 uv,gradient;
        float height;
    };
    auto samplePatch=[&](vec2 p) {
        glm::uvec2 i=glm::min(glm::uvec2(p),cells-1u);
        unsigned k=i.y*pitch+i.x;
        vec2 f=p-vec2(i);
        float a=heights[k],b=heights[k+1],c=heights[k+pitch],d=heights[k+pitch+1];
        auto slope=vec2(glm::mix(b-a,d-c,f.y),glm::mix(c-a,d-b,f.x))/step;
        return Patch{k,f,slope,glm::mix(glm::mix(a,b,f.x),glm::mix(c,d,f.x),f.y)};
    };
    auto settle=[&](Patch patch,float amount) {
        auto k=patch.base;
        float x=patch.uv.x,y=patch.uv.y;
        heights[k]+=amount*(1-x)*(1-y);
        heights[k+1]+=amount*x*(1-y);
        heights[k+pitch]+=amount*(1-x)*y;
        heights[k+pitch+1]+=amount*x*y;
    };
    // A compact, smoothly fading brush cuts the banks as well as the
    // channel. Renormalising at the edge preserves the sediment budget.
    auto scour=[&](vec2 p,float amount) {
        glm::uvec2 centre=glm::min(glm::uvec2(p+0.5f),cells);
        float sum=0;
        struct Tap {unsigned index; float weight;};
        Tap taps[25];
        unsigned count=0;
        glm::uvec2 lo=glm::max(centre,glm::uvec2(2))-2u;
        glm::uvec2 hi=glm::min(centre+2u,cells);
        for(unsigned y=lo.y;y<=hi.y;y++) for(unsigned x=lo.x;x<=hi.x;x++) {
            vec2 offset=vec2(x,y)-p;
            float w=4.84f-glm::dot(offset,offset);
            if(w>0) {
                sum+=w*w;
                taps[count++]={y*pitch+x,w*w};
            }
        }
        float scale=amount/sum;
        for(unsigned i=0;i<count;i++) heights[taps[i].index]-=scale*taps[i].weight;
    };
    Random rng(storm.seed);
    vec2 bounds=vec2(cells);
    for(uint32_t i=0;i<storm.droplets;i++) {
        vec2 p=rng.rectangle(vec2(0),bounds),direction(0);
        float water=1,sediment=0,speed2=1;
        for(unsigned j=0;j<storm.lifetime && water>0.0001f;j++) {
            auto here=samplePatch(p);
            direction=glm::mix(-here.gradient,direction,storm.inertia);
            float norm2=glm::dot(direction,direction);
            if(!(norm2>1e-12f)) break;
            direction/=std::sqrt(norm2);
            vec2 q=p+interval*direction;
            if(!(q.x>=0 && q.y>=0 && q.x<=bounds.x && q.y<=bounds.y)) break;
            float drop=here.height-samplePatch(q).height;
            float capacity=std::max(0.f,drop)*storm.capacity*water*std::sqrt(speed2);
            if(drop<0 || sediment>capacity) {
                float amount=drop<0 ? std::min(sediment,-drop) : (sediment-capacity)*storm.deposition;
                settle(here,amount);
                sediment-=amount;
            } else if(drop>0) {
                float amount=std::min(drop,(capacity-sediment)*storm.erosion);
                scour(p,amount);
                sediment+=amount;
            }
            speed2=std::clamp(speed2*0.87f+drop/stride,0.025f,12.f);
            water*=1.f-storm.evaporation;
            p=q;
        }
        settle(samplePatch(p),sediment);
    }
}
} // namespace runeal
