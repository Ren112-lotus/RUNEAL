#include "craft.hpp"

namespace valley::craft {
namespace {
// 4 x 4 screens on the first storey plus 3 x 4 on each upper storey.
// All distances for the light bake are in metres on the inner face.
constexpr int pitch=192,gutter=10,grid=8;
constexpr int span=pitch-2*gutter;
constexpr int resolution=pitch*grid;

glm::ivec2 tile(int floor,int side,int panel) {
    int i=floor?16+(floor-1)*12+side*3+panel:side*4+panel-(panel>2);
    return {i%grid,i/grid};
}
struct Lamp {
    vec2 offset;
    float depth;
    vec3 power;
    float size;
};
struct Interior {
    Lamp light[2];
    float step, shelf, transom;
    float spill, pillar;
    int level;

    Interior(int n,int side,float radius):level(n) {
        float scale=radius/3.52f;
        step=radius*2/(n==0?5:3);
        Random rng(12916u+side*1181u+n*859u);
        float flip=rng.unit()<0.5f?1.f:-1.f;
        constexpr float intensity[]={1,0.64f,0.96f,0.48f,0.83f};
        float gain=intensity[n]*rng.range(0.91f,1.07f);
        float deep=n==0?1.f:0.71f;
        float x=flip*radius*(n==0?0.568f:rng.range(0.05f,0.49f));
        light[0]={{x,rng.range(0.54f,1.56f)*deep},rng.range(0.67f,1.04f),
            gain*vec3(0.91f,0.81f,0.67f),0.139f};
        light[1]={{-flip*radius*rng.range(0.55f,0.83f),rng.range(0.46f,1.43f)*deep},
            0.42f+scale*rng.range(0.41f,0.84f),
            gain*vec3(0.78f,0.56f,0.31f)*(n==2?0.091f:n==4?0.209f:0.755f),0.088f};
        shelf=rng.range(-0.03f,0.277f);
        transom=rng.range(1.13f,1.27f)*deep;
        spill=0.037f+0.073f*gain;
        pillar=rng.range(-0.81f,0.81f);
    }

    // The projected penumbra depends on how far each partition lies
    // behind the screen. The two sources see different silhouettes.
    vec3 incident(vec2 p,const Lamp& emitter) const {
        const vec2 d=emitter.offset-p;
        float falloff=sq(emitter.depth)+glm::dot(d,d);
        float cosine=emitter.depth/std::sqrt(falloff);
        float value=cosine/(0.19f+falloff);
        const float t=0.19f/emitter.depth;
        const float width=0.025f+t*emitter.size;
        const vec2 q=p+d*t;
        // Uprights, and an inner rail of the projecting sill.
        float edge=std::abs(q.x-step*std::round(q.x/step))+0.045f;
        value*=0.33f+0.67f*glm::smoothstep(0.121f-width,0.121f+width,edge);
        value*=0.19f+0.81f*glm::smoothstep(shelf-width,shelf+width,q.y);
        if(level && q.y>transom-width) {
            float floorGlow=glm::smoothstep(transom-width,transom+width,q.y);
            value*=1.f-0.43f*floorGlow;
        }
        // A second upright and a low cabinet set further into the room.
        const vec2 back=p+d*(t*1.94f);
        const float blur=1.94f*width;
        float mask=glm::smoothstep(0.092f-blur,0.092f+blur,std::abs(back.x-pillar*step));
        float cabinet=std::max(back.x+0.52f*step,back.y-(level?0.38f:0.61f));
        value*=(0.37f+0.63f*mask)*(0.19f+0.81f*glm::smoothstep(-blur,blur,cabinet));
        return value*emitter.power;
    }

    vec3 shade(vec2 point,vec2 size,float start) const {
        vec2 border=glm::min(point,size-point);
        vec3 direct(0);
        point.x+=start;
        for(auto& emitter:light) direct+=incident(point,emitter);
        vec3 energy=direct+spill*vec3(1.f,0.74f,0.56f);
        float edge=glm::min(border.x,border.y);
        energy*=0.43f+0.57f*glm::smoothstep(0.0f,0.118f,edge);
        return energy/(1.f+energy*0.65f);
    }
};
} // namespace

vec2 shojiCoordinates(int level,int side,int panel,vec2 local) {
    auto origin=vec2(tile(level,side,panel))*float(pitch);
    return vec2(-5,0)+(origin+float(gutter)+local*float(span))/float(resolution);
}
Image shojiAtlas() {
    Image atlas{resolution,resolution,{}};
    atlas.rgba.resize(resolution*resolution*4,255);
    for(int n=0;n<5;n++) for(int side=0;side<4;side++) {
        float radius=3.52f-n*0.426f;
        const Interior room(n,side,radius);
        const vec2 size(room.step-0.264f,(n?2.91f:3.62f)-0.35f-0.824f-0.626f);
        for(int bay=0;bay<(n?3:5);bay++) {
            if(!n && bay==2) continue;
            const auto base=tile(n,side,bay)*pitch;
            float start=(bay+0.5f)*room.step-radius-0.5f*size.x;
            for(int y=0;y<pitch;y++) for(int x=0;x<pitch;x++) {
                vec2 p=glm::clamp((vec2(x,y)+(0.5f-gutter))/float(span),vec2(0),vec2(1))*size;
                auto flux=room.shade(p,size,start);
                size_t index=4*((base.y+y)*resolution+base.x+x);
                for(unsigned k=0;k<3;k++) {
                    float c=glm::clamp(flux[k],0.f,1.f);
                    float v=c<0.0031308f?12.92f*c:1.055f*std::pow(c,1.f/2.4f)-0.055f;
                    atlas.rgba[index+k]=uint8_t(255*v+0.5f);
                }
            }
        }
    }
    return atlas;
}

} // namespace valley::craft
