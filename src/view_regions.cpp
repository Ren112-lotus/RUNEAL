#include "view_regions.hpp"

#include <algorithm>
#include <cmath>

namespace runeal::detail {

mat4 Region::crop(Size s) const {
    if(empty()) return mat4(1);
    // Remap the selected clip interval to [-w,w]. Depth and w stay
    // untouched so that the LOD calculation still measures actual pixels.
    mat4 m(1);
    m[0].x=float(s.width)/width;
    m[1].y=float(s.height)/height;
    m[3].x=(float(s.width)-2.f*x-width)/width;
    m[3].y=(float(s.height)-2.f*y-height)/height;
    return m;
}

ShadowScroll shadowScroll(const mat4& previous,const mat4& current,Size size) {
    // Only the X/Y translation is allowed to change. In particular a
    // different Z transform would make the stored depth comparisons wrong.
    for(unsigned i=0;i<3;++i) if(previous[i]!=current[i]) return {};
    if(previous[3].z!=current[3].z || previous[3].w!=current[3].w) return {};
    vec2 move=0.5f*vec2(size.width,size.height)*vec2(current[3]-previous[3]);
    vec2 pixels=glm::round(move);
    if(!(glm::length(move-pixels)<0.01f) ||
       std::abs(pixels.x)>0.5f*size.width || std::abs(pixels.y)>0.5f*size.height)
        return {};
    int x=int(pixels.x),y=int(pixels.y);
    // The alpha test repeats on a 64-texel lattice. Using the same phase
    // on either side of the seam keeps filtered leaf coverage continuous.
    if((!x && !y) || x%64 || y%64) return {};
    auto dx=uint32_t(std::abs(x)),dy=uint32_t(std::abs(y));
    uint32_t w=size.width-dx,h=size.height-dy;
    if(uint64_t(w)*h*2<uint64_t(size.width)*size.height) return {};
    ShadowScroll result;
    result.size=size;
    result.source={x<0?dx:0,y<0?dy:0,w,h};
    result.destination={x>0?dx:0,y>0?dy:0,w,h};
    // The vertical strip includes the corner, the horizontal strip does not.
    result.exposed[0]={x>0?0:w,0,dx,size.height};
    result.exposed[1]={result.destination.x,y>0?0:h,w,dy};
    return result;
}

Region reflectionRegion(const Camera& camera,float aspect,const Water& water,Size size) {
    if(!water.enabled || camera.position.y<=water.level) return {};
    auto forward=camera.direction();
    auto right=glm::normalize(glm::cross(forward,camera.up));
    auto up=glm::cross(right,forward);
    float slope=std::tan(glm::radians(camera.verticalFov*0.5f));
    // Vertical component of the unnormalised primary ray in UV space.
    // At either end of a screen dimension take the minimum over the
    // orthogonal dimension. This also handles rolled cameras.
    float dx=right.y*slope*aspect,dy=-up.y*slope;
    float lowest=forward.y-std::abs(dx)-std::abs(dy)-1e-5f;
    if(lowest>0.f) return {};
    auto interval=[&](float d,float waveOffset,uint32_t pixels) {
        // Allow the maximum displacement in lake() including all three
        // noise octaves and the travelling sine, jitter and both linear taps.
        float fraction=std::min(1.f,-lowest/std::max(2*std::abs(d),1e-12f));
        fraction+=waveOffset*std::abs(water.waves);
        auto count=uint32_t(std::ceil(std::min(1.f,fraction)*pixels));
        count=std::min(pixels,count+3);
        return glm::uvec2{d<0?pixels-count:0u,count};
    };
    auto x=interval(dx,0.80f*0.015f,size.width);
    auto y=interval(dy,0.85f*0.032f*1.4f,size.height);
    return {x.x,y.x,x.y,y.y};
}

namespace {
template<unsigned N> struct Boundaries {
    float distances[N+1];
    explicit Boundaries(vec4 axis,vec4 w) {
        for(unsigned i=0;i<=N;++i) {
            float t=2.f*i/N-1.f;
            distances[i]=glm::length(vec3(axis)-vec3(w)*t);
        }
    }
    // Each tile side is a plane through the eye. Intersect a light
    // sphere with these planes even when it crosses the near clip plane.
    glm::uvec2 interval(float axis,float w,float radius) const {
        unsigned lo=0,hi=N;
        float step=w*(2.f/N),base=axis+w;
        while(lo<N && base-step*(lo+1)>radius*distances[lo+1]) ++lo;
        while(hi>lo && base-step*(hi-1)<-radius*distances[hi-1]) --hi;
        return {lo,hi};
    }
};
}

void LightTiles::build(const mat4& clip,std::span<const PointLight> lights,bool lake) {
    *this={};
    if(lights.empty()) return;
    auto t=glm::transpose(clip);
    Boundaries<columns> x(t[0],t[3]);
    Boundaries<rows> y(t[1],t[3]);
    for(unsigned i=0;i<lights.size() && i<32;i++) {
        auto& lamp=lights[i];
        vec4 p=clip*vec4(lamp.position,1.f);
        float range=std::abs(lamp.light.radius);
        // Match the water glints and the minimum radius of the surface
        // falloff. Pad the sphere slightly for matrix roundoff.
        float radius=(lake?1.7f*range:std::max(range,0.032f))+0.002f+std::abs(p.w)*1e-5f;
        if(p.w < -radius) continue;
        auto a=x.interval(p.x,p.w,radius);
        auto b=y.interval(p.y,p.w,radius);
        for(unsigned row=b.x;row<b.y;row++)
            for(unsigned col=a.x;col<a.y;col++)
                masks[row][col]|=1u<<i;
    }
}

} // namespace runeal::detail

