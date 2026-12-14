#pragma once

#include "valley.hpp"
#include <glm/gtc/constants.hpp>
#include <cmath>

namespace valley::craft {
inline constexpr float pi=glm::pi<float>();
inline const vec3 red=color(0xc3341b), cherry=color(0x9c2217), lacquer=color(0x581d19);
inline const vec3 brass=color(0xe8b45b), iron=color(0x283237), cream=color(0xffe8bb);
inline const vec3 plinth=color(0x777673);
inline vec3 up(float h) {return {0,h,0};}

// The short arcs next to the flat portions leave the straight faces flat
// when vertex normals are interpolated over a long run of timber.
inline std::vector<vec2> moulding(vec2 size,float radius) {
    std::vector<vec2> section;
    auto inner=size*0.5f-radius;
    for(int i=0;i<4;i++) {
        vec2 corner=inner*vec2(i==0||i==3?1.f:-1.f,i<2?1.f:-1.f);
        for(float u:{0.f,0.025f,0.25f,0.5f,0.75f,0.975f,1.f}) {
            float angle=(i+u)*pi*0.5f;
            section.push_back(corner+radius*vec2(std::cos(angle),std::sin(angle)));
        }
    }
    return section;
}

// Profiles are radius / height pairs. Repeated heights form turned lips
// and collars. Keep the seam split in UV, but not in position or normal.
inline void turn(Geometry& g,vec3 center,std::span<const vec2> profile,vec3 tint,int sides=24) {
    for(size_t i=0;i<profile.size();i++) {
        auto next=profile[std::min(i+1,profile.size()-1)];
        auto prev=profile[i?i-1:i];
        auto slope=glm::normalize(next-prev);
        for(int k=0;k<=sides;k++) {
            float a=2*pi*(k%sides)/sides;
            vec3 d(std::cos(a),0,-std::sin(a));
            vec3 normal=d*slope.y-up(slope.x);
            auto index=g.vertex({center+up(profile[i].y)+d*profile[i].x,normal,
                         {k/float(sides),float(i)/(profile.size()-1)},vec4(tint,1)});
            if(i && k) g.quad(index-sides-2,index-sides-1,index,index-1);
        }
    }
}
inline void turn(Geometry& g,vec3 p,std::initializer_list<vec2> profile,vec3 tint,int sides=24) {
    turn(g,p,std::span<const vec2>(profile.begin(),profile.size()),tint,sides);
}

void carvedLantern(World& world,const mat4& base,uint32_t seed);
void shrineGate(World& world,Geometry& wood,Geometry& bronze,Geometry& tile,const mat4& base,
                bool flooded);
void tiledRoof(Geometry& slate,Geometry& timber,Geometry& metal,float y,float radius,
               float inner,bool top,uint32_t seed);
void facade(Geometry& timber,Geometry& metal,Geometry& paper,float radius,
            float floor,float eave,int level,int side);
Image shojiAtlas();
vec2 shojiCoordinates(int level,int side,int index,vec2 local);
} // namespace valley::craft
