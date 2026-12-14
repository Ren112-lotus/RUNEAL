#include "valley.hpp"
#include "shore.hpp"
#include "workers.hpp"
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>

namespace valley {
namespace {
float segment(vec2 p,vec2 a,vec2 b) {
    return glm::length(p-glm::mix(a,b,saturate(glm::dot(p-a,b-a)/glm::dot(b-a,b-a))));
}
float ellipse(vec2 q,vec2 mid,vec2 radii) {
    return (1.f-glm::length((q-mid)/radii))*std::min(radii.x,radii.y);
}
}

float World::trail(vec2 q) const {
    float a=segment(q,{2.8f,19.4f},{-5.4f,12.7f});
    a=std::min(a,segment(q,{-5.4f,12.7f},{-8.9f,6}));
    a=std::min(a,segment(q,{-8.9f,6},bridgeStart));
    a=std::min(a,segment(q,bridgeEnd,{7.25f,-28.55f}));
    a=std::min(a,segment(q,{7.25f,-28.55f},towerCenter));
    return a;
}
float World::terrain(vec2 p) const {
    float rugged=noise.fbm(p*0.051f,5);
    vec2 q=p+vec2(noise.fbm(p*0.075f,3),noise.fbm(p*0.085f+73.4f,3))*1.95f;
    float islet=ellipse(q,{13.5f,-35.6f},{18.5f,13.5f});
    islet=std::max(islet,ellipse(q,{4.6f,-26.2f},{8.1f,5.3f}));
    float left=ellipse(q,{-31,-1.6f},{23.3f,16.8f});
    left=std::max(left,ellipse(q,{-16.f,5.5f},{9.6f,14.1f}));
    float front=q.y-10.1f-0.37f*q.x+1.25f*std::cos(q.x*0.47f);
    front=std::max(front,ellipse(q,{-5.8f,9.2f},{4.35f,5.5f}));
    float right=ellipse(q,{49,-16},{19,21});
    right=std::max(right,ellipse(q,{36,6},{15,9}));
    float reef=ellipse(q,{-55.3f,-42.f},{15,8});
    reef=std::max(reef,ellipse(q,{18.4f,-75.f},{24.8f,8.9f}));
    float signedShore=std::max({islet,left,front,right,reef});
    float h=std::min(1.57f,signedShore*0.68f);
    h+=rugged*0.8f+noise.fbm(p*0.64f,4)*0.32f;
    h+=std::max(0.f,left-4.f)*(0.43f+0.18f*rugged);
    h+=std::max(0.f,front-5.2f)*0.144f;
    h+=std::max(0.f,right-1.4f)*(0.71f+0.45f*rugged);
    h+=std::max(0.f,reef-1.2f)*(0.48f+0.27f*rugged);
    float islandHill=ellipse(q,{22,-37},{8.6f,9.2f});
    h+=std::max(0.f,islandHill)*(0.46f+rugged*0.29f);
    h=glm::mix(h,1.64f+0.04f*rugged,1-glm::smoothstep(5.55f,8.25f,glm::length(p-towerCenter)));
    float path=trail(p);
    float steps=p.y< -14?bridgeBase-0.06f+0.34f*saturate((bridgeEnd.y-p.y)*0.18f):
                bridgeBase-0.05f+0.046f*std::max(0.f,p.y-bridgeStart.y);
    h=glm::mix(h,steps+0.046f*rugged,1-glm::smoothstep(1.0f,2.48f,path));
    float edge=glm::smoothstep(68.f,92.f,glm::length(p*vec2(1,0.83f)));
    return glm::mix(std::max(h,-5.7f+1.3f*rugged),-6.7f,edge);
}

void World::landscape() {
    if(quality==Quality::Ultra) alpine();
    else {
    // The summit is a separate, densely sampled volcanic cone. Angular noise
    // makes runoff channels follow the slope instead of crossing the ridges.
    const vec2 summit{-152,-473};
    Noise crags(seed+197);
    constexpr unsigned resolutions[]={152,288,424,604};
    auto resolution=resolutions[int(quality)];
    HeightField cone(summit-vec2(255),vec2(510),{resolution,resolution},[&](vec2 p){
        vec2 delta=(p-summit)*vec2(0.78f,1.16f);
        float r=glm::length(delta);
        vec2 radial=delta/std::max(15.f,r);
        float a=crags.fbm(p*0.013f,4);
        float u=std::max(0.f,(r-15.f)/212.f);
        float h=148.f*sq(std::max(0.f,1.f-u*0.72f))-10.5f*u;
        float channels=crags.fbm(radial*12.3f+vec2(a,0.004f*r),5,0.61f);
        h+=(channels*9.8f+a*11.9f)*glm::smoothstep(0.f,63.f,r);
        h+=crags.fbm(p*0.09f,5,0.58f)*3.1f;
        h+=crags.fbm(p*0.34f,3)*1.21f;
        h-=std::max(0.f,r-197.f)*0.56f;
        return h;
    });
    cone.erode(3,1.05f);
    auto iceCap=[&](vec3 p,vec3 n) {
        vec2 q=xz(p);
        float crest=crags.fbm(q*0.038f,5);
        float drift=crags.fbm(q*0.22f,3);
        float snowLine=0.79f-(p.y-74.f)*0.0092f;
        float cover=glm::smoothstep(snowLine-0.07f,snowLine+0.065f,n.y+crest*0.18f+drift*0.07f);
        vec3 rock=mixColor(0x202942,0x494d61,0.45f+drift);
        vec3 ice=mixColor(0xcddffd,0xfffaf2,0.6f+0.4f*crest+drift*0.48f);
        return glm::mix(rock,ice,cover);
    };
    Model summitModel{scene.mesh(cone.build(iceCap)),snow};
    summitModel.castsShadow=false;
    summitModel.farMesh=scene.mesh(cone.build(iceCap,2));
    summitModel.lodDistance=630;
    scene.add(summitModel);
    }

    // Concentric terrain strips have independent silhouettes and overlap at the water line.
    struct Ridge {float radius,height,contrast,detail; int sections,rows; uint32_t dark,light;};
    const Ridge layers[]={
        {375,69,42,1.42f,868,68,0x435068,0x8c95a1},
        {221,39,23,1.08f,774,66,0x243e4b,0x637e75},
        {137,22,13,0.87f,704,61,0x142e32,0x457052},
        {94,12,8,0.66f,644,52,0x132f29,0x4f793d}
    };
    runeal::detail::Workers workers(interactive?8:1);
    for(int k=0;k<4;k++) {
        auto l=layers[k];
        constexpr float detail[]={0.32f,0.58f,0.76f,1.f};
        l.sections=int(l.sections*detail[int(quality)]);
        l.rows=int(l.rows*detail[int(quality)]);
        if(quality==Quality::Ultra) {
            l.sections*=k==3 || k==0?3:2;
            l.rows*=2;
        }
        Noise hNoise(seed+17*k+40);
        auto ridge=[&](float angle,float r) {
            vec2 dir(std::sin(angle),-std::cos(angle));
            vec2 point=dir*r;
            float falloff=std::max(0.f,1.f-sq((r-l.radius)/(l.radius*0.37f)));
            float gap=glm::smoothstep(0.14f,0.97f,glm::length(dir-vec2(-0.03f,-1.0f)));
            float a=hNoise.fbm(point*(0.41f/l.height),6,0.54f);
            float jag=hNoise.ridges(point*(1.0f/l.height),5)-0.48f;
            float h=(l.height+l.contrast*(a+jag*0.42f))*(0.47f+gap*0.84f);
            if(quality==Quality::Ultra) {
                // From front to back the valley opens into successively
                // higher, differently oriented spurs.
                float spine=hNoise.fbm(dir*4.15f+vec2(7.24f,9.14f),4);
                float split=hNoise.fbm(point*(1.3f/l.height),4);
                float u=(r-l.radius*(1.f+0.149f*spine+0.034f*split))/(l.radius*0.41f);
                falloff=std::max(0.f,1.f-sq(u));
                float depth[]={0.695f,0.56f,0.452f,0.364f};
                float vista=depth[k]+gap*(1.25f-depth[k])+0.113f*spine;
                vec2 offset=point*(4.65f/l.height);
                float crags=hNoise.ridges(offset+vec2(0.76f*split),4)-0.467f;
                float strata=hNoise.fbm(point*vec2(0.51f,0.82f),3);
                h=std::max(0.05f,vista)*(l.height+l.contrast*(a+0.246f*jag+0.154f*split));
                h+=l.detail*(1.31f*crags+0.42f*strata);
            }
            return xyz(point,falloff*(h+8)-8.f);
        };
        Geometry hills;
        auto columns=unsigned(l.sections+1);
        hills.mesh.vertices.resize(columns*(l.rows+1));
        workers.run(l.rows+1,[&](size_t j) {
            float v=float(j)/l.rows;
            float r=l.radius*(0.60f+0.8f*v);
            for(int i=0;i<=l.sections;i++) {
                float u=float(i)/l.sections;
                float angle=glm::two_pi<float>()*u;
                vec3 pos=ridge(angle,r);
                hills.mesh.vertices[j*columns+i]={pos,{0,1,0},{u,v}};
            }
        });
        hills.mesh.indices.reserve(size_t(l.rows)*l.sections*6);
        for(int j=1;j<=l.rows;j++) for(int i=1;i<=l.sections;i++) {
            auto idx=j*columns+i;
            hills.quad(idx-columns-1,idx-columns,idx,idx-1);
        }
        hills.mesh.computeNormals();
        auto paintRidge=[&](Vertex& v) {
            float a=hNoise.fbm(xz(v.position)*0.23f,4);
            float amount=saturate(0.16f+v.normal.y*0.62f+a*0.42f);
            vec3 c=mixColor(l.dark,l.light,amount);
            if(quality==Quality::Ultra) {
                vec2 q=xz(v.position);
                float cut=hNoise.fbm(q*0.067f,4);
                float rock=1-glm::smoothstep(0.463f,0.822f,v.normal.y+cut*0.36f+0.19f*a);
                rock=std::max(rock,1.f-glm::smoothstep(0.24f,1.59f,v.position.y+0.571f*a));
                auto granite=mixColor(0x242629,0x786955,0.491f+a*0.71f);
                c=glm::mix(c*(0.52f+0.61f*amount),granite,rock);
            }
            if(k==0) c=glm::mix(c,color(0xd2dce4),glm::smoothstep(82.f,129.f,v.position.y+a*19.f)*saturate(v.normal.y*2.f-0.45f));
            v.color=vec4(c,1);
        };
        workers.run(l.rows+1,[&](size_t j) {
            for(unsigned i=0;i<columns;i++) paintRidge(hills.mesh.vertices[j*columns+i]);
        });
        if(k>=1) {
            Random groves(seed+201*k);
            int attempts=k==1?4600:k==2?5300:7200;
            if(quality==Quality::Ultra) attempts=k==3?10500:13500;
            auto surface=[&](float angle,float fraction) {
                // Match the two actual triangles of the ridge grid. Sampling
                // the underlying noise here would leave some roots in mid-air.
                float u=angle*l.sections/glm::two_pi<float>();
                float v=(fraction-0.6f)*l.rows/0.8f;
                int i=std::min(int(u),l.sections-1),j=std::min(int(v),l.rows-1);
                float x=u-i,y=v-j;
                auto vertex=[&](int a,int b) {
                    return hills.mesh.vertices[(j+b)*(l.sections+1)+i+a].position;
                };
                return x>=y ? vertex(0,0)*(1-x)+vertex(1,0)*(x-y)+vertex(1,1)*y
                            : vertex(0,0)*(1-y)+vertex(0,1)*(y-x)+vertex(1,1)*x;
            };
            for(int i=0;i<attempts;i++) {
                float angle=groves.range(0,glm::two_pi<float>());
                float fraction=groves.range(0.64f,1.14f);
                auto p=quality==Quality::Ultra?surface(angle,fraction):ridge(angle,l.radius*fraction);
                if(p.y<0.2f || p.y>52.f) continue;
                float pocket=hNoise.fbm(xz(p)*0.039f,3);
                if(quality==Quality::Ultra) {
                    float scrub=hNoise.fbm(xz(p)*0.145f+167.91f,3);
                    float moisture=0.27f+pocket+0.42f*scrub-0.0031f*p.y;
                    if(moisture<0 || groves.unit()>0.36f+moisture) continue;
                } else if(pocket<-0.26f || (p.y>19.f && pocket<0.04f)) continue;
                float h=groves.range(2.3f,6.3f)*(1.1f+pocket*0.34f);
                forest.emplace_back(p-vec3(0,quality==Quality::Ultra?0.f:0.67f,0),h);
            }
        }
        if(quality==Quality::Ultra && k==3) {
            screeBanks(*this,hills.mesh);
            flora::garden::reedBeds(*this,hills.mesh);
        }
        if(quality==Quality::Ultra && interactive) {
            // A single ring encloses every camera in the valley. Divide it
            // along existing edges so that the rear arc can be culled from
            // the main, reflected and light views independently.
            constexpr int sector=96;
            for(int first=0;first<l.sections;first+=sector) {
                int n=std::min(sector,l.sections-first);
                Geometry patch;
                patch.mesh.vertices.reserve((n+1)*(l.rows+1));
                patch.mesh.indices.reserve(6*n*l.rows);
                for(int j=0;j<=l.rows;j++) for(int i=0;i<=n;i++) {
                    auto idx=patch.vertex(hills.mesh.vertices[j*(l.sections+1)+first+i]);
                    if(i && j) patch.quad(idx-n-2,idx-n-1,idx,idx-1);
                }
                scene.add(this->detail(model(patch,ground),Detail::Ridge));
            }
        } else add(hills,ground,mat4(1),quality==Quality::Ultra);
    }
    shore=std::make_unique<HeightField>(vec2(-96,-111),vec2(192),glm::uvec2(512),
        [this](vec2 p){return terrain(p);},interactive?8:1);
    auto paint=[&](vec3 p,vec3 n) {
        vec2 q=xz(p);
        float v=noise.fbm(q*0.46f,4);
        float mottling=noise.fbm(q*0.077f+6.f,4);
        vec3 meadow=mixColor(0x405d2d,0x8eae40,0.55f+mottling+v*0.7f);
        vec3 rocky=mixColor(0x444341,0x958774,0.5f+v);
        vec3 path=mixColor(0x9f7859,0xc0ac80,0.45f+v);
        float pathDist=trail(q)+v*0.36f;
        meadow=glm::mix(path,meadow,glm::smoothstep(0.65f,1.75f,pathDist));
        float green=glm::smoothstep(0.12f,0.91f,p.y+0.48f*v)*glm::smoothstep(0.62f,0.91f,n.y);
        return glm::mix(rocky,meadow,green);
    };
    // Each tile gets its own bounds and independently selected detail level.
    struct Tile {Mesh nearTile,farTile;};
    std::array<Tile,64> shoreTiles;
    workers.run(shoreTiles.size(),[&](size_t i) {
        glm::uvec2 origin{unsigned(i%8)*64,unsigned(i/8)*64};
        shoreTiles[i].nearTile=shore->tile(origin,{64,64},paint,1,1.4f);
        shoreTiles[i].farTile=shore->tile(origin,{64,64},paint,4,1.4f);
    });
    for(auto& [nearTile,farTile]:shoreTiles) {
        if(quality!=Quality::Ultra && nearTile.bounds.max.y<-2.0f) continue;
        Model tile{scene.mesh(std::move(nearTile)),ground};
        tile.farMesh=scene.mesh(std::move(farTile));
        tile.lodDistance=62;
        scene.add(tile);
    }
}
} // namespace valley
