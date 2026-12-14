#include "craft.hpp"
#include "mincho.hpp"

namespace valley {
namespace {
using namespace craft;
void finial(Geometry& bronze,vec3 p) {
    // A weathered giboshi, including the flared collar and the pointed bud.
    vec3 dark=color(0x3a4241),copper=color(0x79503a);
    turn(bronze,p,{{0.07f,0.f},{0.137f,0.f},{0.142f,0.009f},{0.142f,0.038f},
        {0.128f,0.056f},{0.102f,0.062f},{0.097f,0.073f},{0.083f,0.091f},{0.081f,0.124f},
        {0.097f,0.139f},{0.097f,0.145f},{0.073f,0.152f}},dark,32);
    turn(bronze,p,{{0.143f,0.012f},{0.145f,0.017f},{0.145f,0.022f},{0.141f,0.026f}},copper);
    turn(bronze,p,{{0.076f,0.143f},{0.089f,0.15f},{0.106f,0.17f},{0.114f,0.194f},
        {0.112f,0.214f},{0.103f,0.24f},{0.077f,0.27f},{0.038f,0.302f},{0.018f,0.325f},
        {0.009f,0.345f},{0.0001f,0.349f}},color(0xaf7b43),32);
    bronze.cylinder(p+up(0.064f),p+up(0.077f),0.105f,0.105f,brass,32);
}
void chochin(Geometry& paper,Geometry& metal,vec3 center,float radius,float halfHeight) {
    constexpr int slices=48,rows=120;
    for(int j=0;j<=rows;j++) {
        float v=float(j)/rows;
        float y=v*2.f-1.f;
        float profile=std::pow(1.f-0.79f*y*y,0.46f);
        float t=2*pi*20.f*v;
        float r=radius*profile*(0.995f-0.009f*std::cos(t));
        for(int i=0;i<=slices;i++) {
            float u=float(i)/slices;
            float a=2*pi*(i%slices)/slices;
            vec3 d(std::cos(a),0,-std::sin(a));
            vec3 normal=glm::normalize(d+up(0.62f*y/profile-0.215f*std::sin(t)));
            auto k=paper.vertex({center+up(halfHeight*y)+d*r,normal,{2.f+u,v},vec4(1)});
            if(i && j) paper.quad(k-slices-2,k-slices-1,k,k-1);
        }
    }
    vec3 dark=color(0x272223);
    for(float s:{-1.f,1.f}) {
        float base=halfHeight*s;
        auto cap=center+up(base);
        float h=0.041f;
        metal.cylinder(cap-up(h*0.48f),cap+up(h*0.48f),radius*0.594f,radius*0.594f,dark,40);
        metal.cylinder(cap-up(0.004f),cap+up(0.004f),radius*0.601f,radius*0.601f,brass,40);
        auto end=cap+up(h*0.75f*s);
        metal.cylinder(end-up(0.015f),end+up(0.015f),radius*0.49f,radius*0.49f,dark,32);
    }
}

void metalBand(Geometry& g,vec3 p,vec2 d,float y,float height,vec3 tint) {
    float angle=std::atan2(-d.y,d.x);
    g.box(place(p+up(y),{0.203f,height,0.202f},angle),tint);
    for(float s:{-1.f,1.f}) {
        vec3 axis=xyz(d*s,0);
        vec3 bolt=p+axis*0.103f+up(y);
        g.cylinder(bolt-axis*0.004f,bolt+axis*0.011f,0.019f,0.014f,brass,12);
    }
}

void roof(Geometry& slate,Geometry& timber,Geometry& metal,float y,float r,float inner,
          float rise,bool top) {
    constexpr int slices=28,rows=10;
    for(int side=0;side<4;side++) {
        float angle=side*pi*0.5f;
        vec3 f(std::sin(angle),0,std::cos(angle)), x(f.z,0,-f.x);
        auto point=[&](float u,float v) {
            float corner=sq(sq(u))*v*v;
            float w=glm::mix(inner,r,v)+0.14f*corner;
            return f*w+x*(w*u)+up(y+rise*std::pow(1.f-v,1.95f)+corner*r*0.115f);
        };
        for(int i=0;i<slices;i++) {
            float a=2.f*i/slices-1,b=2.f*(i+1)/slices-1;
            vec3 tile=mixColor(0x263139,0x405560,float((i*17+side*5)%23)/23.f);
            for(int j=0;j<rows;j++) {
                float v=float(j)/rows,w=float(j+1)/rows;
                vec3 p=point(a,v), q=point(b,v), c=point(b,w), d=point(a,w);
                slate.face(p,d,c,q,tile*(j%2?0.97f:1.03f));
                // Raised seams and overlapping courses break the specular highlight.
                if(i%2==0) slate.beam(p+up(0.026f),d+up(0.026f),{0.069f,0.082f},tile*1.21f);
            }
            vec3 e=point(a,1), h=point(b,1);
            slate.beam(e,h,{0.205f,0.16f},iron);
            timber.beam(e-up(0.15f),h-up(0.15f),{0.147f,0.12f},red);
            timber.beam(e-up(0.236f),h-up(0.236f),{0.118f,0.063f},cream*0.86f);
            vec3 under=point(a,0.21f)-up(0.65f);
            vec3 other=point(b,0.21f)-up(0.65f);
            timber.face(e-up(0.22f),under,other,h-up(0.22f),lacquer*0.78f);
            timber.beam(e-up(0.272f),under-up(0.14f),{0.091f,0.09f},red);
            timber.box(e-up(0.27f),vec3(0.116f,0.105f,0.12f),cream);
        }
        for(int j=0;j<rows;j++) {
            vec3 a=point(1,float(j)/rows)+up(0.103f);
            vec3 b=point(1,float(j+1)/rows)+up(0.103f);
            slate.beam(a,b,{0.22f,0.23f},iron);
        }
        vec3 tip=point(1,1);
        vec3 outward=glm::normalize(f+x);
        slate.beam(tip+up(0.1f),tip+outward*0.22f+up(0.39f),{0.17f,0.15f},iron);
        metal.sphere(place(tip+outward*0.22f+up(0.42f),vec3(0.083f)),brass,8,5);
        metal.cylinder(tip-up(0.55f),tip,0.017f,0.017f,brass,6);
        metal.cylinder(tip-up(0.74f),tip-up(0.54f),0.135f,0.06f,brass,8);
        timber.box(tip-up(0.84f),{0.044f,0.25f,0.044f},red);
    }
    if(top) {
        float base=y+rise;
        slate.box(up(base-0.09f),{inner*2.2f,0.38f,inner*2.2f},iron);
        metal.cylinder(up(base),up(base+0.55f),0.59f,0.255f,brass,20);
        metal.cylinder(up(base+0.4f),up(base+4.1f),0.155f,0.038f,brass,14);
        for(int i=0;i<9;i++) {
            float z=base+0.61f+0.259f*i;
            float radius=0.47f-0.032f*i;
            metal.cylinder(up(z),up(z+0.085f),radius,radius*0.93f,brass,20);
        }
        for(int side=0;side<4;side++) {
            float a=side*pi*0.5f;
            vec3 o(std::cos(a),0,std::sin(a));
            metal.beam(up(base+2.87f),up(base+3.32f)+o*0.25f,vec2(0.05f),brass);
            metal.beam(up(base+3.32f)+o*0.25f,up(base+3.73f),vec2(0.05f),brass);
        }
        metal.sphere(place(up(base+3.99f),{0.17f,0.215f,0.17f}),brass,12,7);
        metal.cylinder(up(base+4.04f),up(base+4.54f),0.093f,0.006f,brass,12);
    }
}

void pagoda(World& world) {
    Geometry timber,stone,slate,metal,panels,paper;
    bool fine=world.quality>=Quality::High;
    if(fine) {
        timber.edgeRadius=0.009f; timber.edgeSegments=1;
        stone.edgeRadius=0.026f;
        metal.edgeRadius=0.004f; metal.edgeSegments=1;
        auto paperMaterial=world.scene.get(world.window);
        paperMaterial.emissive=world.scene.texture(shojiAtlas());
        world.scene.update(world.window,paperMaterial);
    }
    mat4 base=place(xyz(towerCenter,towerFloor),vec3(1),-0.34f);
    stone.box(up(-0.26f),{10.45f,0.58f,10.45f},plinth);
    stone.box(up(0.07f),{9.83f,0.14f,9.83f},plinth*1.4f);
    for(int step=0;step<4;step++) {
        stone.box({0,-0.22f+step*0.15f,6.12f-step*0.39f},{3.8f,0.19f,0.58f},plinth*1.15f);
    }
    float bottom=0.21f;
    for(int level=0;level<5;level++) {
        float r=3.52f-level*0.426f;
        float height=level==0?3.62f:2.91f;
        float eave=bottom+height-0.35f;
        float width=r+2.04f-level*0.067f;
        timber.box(up(bottom),{r*2+1.7f,0.26f,r*2+1.7f},lacquer);
        timber.box(up(bottom+0.13f),{r*2+1.84f,0.115f,r*2+1.84f},red);
        timber.box(up(eave-0.41f),{r*2+0.4f,0.32f,r*2+0.4f},cherry);
        for(int side=0;side<4;side++) {
            float angle=side*pi*0.5f;
            vec3 f(std::sin(angle),0,std::cos(angle)), x(f.z,0,-f.x);
            auto block=[&](Geometry& g,float a,float b,float z,vec3 size,vec3 col) {
                g.box(place(x*a+up(b)+f*z,size,angle),col);
            };
            int bays=level==0 ? 5:3;
            float step=2*r/bays;
            if(fine) facade(timber,metal,panels,r,bottom,eave,level,side);
            else {
            for(int i=0;i<bays;i++) {
                float a=(i+0.5f)*step-r;
                bool door=i==bays/2 || level!=0;
                float panelHeight=height-1.39f;
                block(timber,a,bottom+0.8f+panelHeight*0.5f,r-0.07f,
                      {step, panelHeight+0.65f,0.16f},door?lacquer:cream);
                block(timber,a,bottom+0.39f,r+0.02f,{step,0.51f,0.15f},door?cherry:cream*0.85f);
                if(door) {
                    block(panels,a,bottom+0.66f+panelHeight*0.46f,r+0.044f,
                          {step-0.32f,panelHeight*0.88f,0.045f},vec3(1));
                    for(int b=1;b<6;b++) block(timber,a+(step-0.31f)*(b/6.f-0.5f),
                        bottom+0.66f+panelHeight*0.46f,r+0.089f,
                        {b==3?0.071f:0.035f,panelHeight*0.92f,0.055f},lacquer*0.5f);
                    for(int b=1;b<4;b++) block(timber,a,bottom+0.66f+panelHeight*b*0.23f,
                                             r+0.088f,{step-0.31f,0.035f,0.045f},lacquer*0.5f);
                }
            }
            for(int i=0;i<=bays;i++) {
                vec3 col=f*(r+0.065f)+x*(i*step-r);
                timber.cylinder(col+up(bottom+0.16f),col+up(eave-0.09f),0.15f,0.131f,red,10);
                metal.cylinder(col+up(bottom+0.17f),col+up(bottom+0.43f),0.174f,0.165f,iron,10);
                for(int row=0;row<3;row++) {
                    float b=eave-0.75f+row*0.197f;
                    block(timber,i*step-r,b,r+0.25f+row*0.16f,
                          {0.46f+row*0.23f,0.17f,0.48f+row*0.16f},row==1?cream:red);
                }
            }
            block(timber,0,eave-0.82f,r+0.11f,{2*r+0.36f,0.17f,0.19f},red);
            block(timber,0,eave-0.49f,r+0.56f,{2*r+1.2f,0.12f,0.23f},red);
            }
            float outer=r+0.83f;
            int posts=level==0?12:10;
            for(int j=0;j<=posts;j++) {
                if(!level && side==0 && std::abs(j-posts/2)<2) continue;
                float u=2.f*j/posts-1;
                block(timber,outer*u,bottom+0.55f,outer,{0.093f,0.84f,0.093f},red);
                if(fine) {
                    vec3 p=x*outer*u+up(bottom)+f*outer;
                    block(metal,outer*u,bottom+0.954f,outer,{0.108f,0.086f,0.108f},iron);
                    block(metal,outer*u,bottom+0.997f,outer,{0.117f,0.022f,0.117f},brass);
                    turn(metal,p,{{0.049f,0.991f},{0.054f,1.017f},{0.033f,1.041f},
                        {0.042f,1.058f},{0.044f,1.074f},{0.028f,1.094f},{0.001f,1.123f}},brass,12);
                } else block(metal,outer*u,bottom+0.99f,outer,{0.116f,0.086f,0.116f},brass);
            }
            for(int j=0;j<3;j++) {
                float h=bottom+0.35f+0.265f*j;
                if(!level && side==0) {
                    for(float sign:{-1.f,1.f}) block(timber,outer*0.67f*sign,h,outer,
                        {outer*0.67f,0.088f,0.113f},j==2?red:cherry);
                } else block(timber,0,h,outer,{2*outer+0.08f,0.088f,0.113f},j==2?red:cherry);
            }
            if(level==0 || level==2) for(float sign:{-1.f,1.f}) {
                vec3 anchor=f*(r+0.93f)+x*(sign*r*0.74f)+up(eave-1.0f);
                if(fine) chochin(paper,metal,anchor,0.23f,0.33f);
                else paper.sphere(place(anchor,{0.23f,0.35f,0.23f}),vec3(1),14,8);
                timber.cylinder(anchor+up(0.27f),anchor+up(0.77f),0.044f,0.04f,iron,6);
                timber.cylinder(anchor-up(0.36f),anchor-up(0.29f),0.1f,0.13f,iron,8);
                if(!level) world.lantern(vec3(base*vec4(anchor,1)),4);
            }
        }
        // Leave a narrow mortise under the next veranda. A full-height
        // hip would otherwise project through the walking surface above.
        auto inner=level==4?0.48f:r+(fine?0.249f:-0.53f);
        if(fine) tiledRoof(slate,timber,metal,eave,width,inner,level==4,world.seed+level*214u);
        else roof(slate,timber,metal,eave,width,inner,level==4?2.44f:1.14f,level==4);
        bottom+=height;
    }
    world.add(stone,world.stone,base);
    world.add(timber,world.wood,base);
    world.add(slate,world.tiles,base);
    world.add(metal,world.gold,base);
    world.add(panels,world.window,base);
    world.add(paper,world.lamps,base,false);
}

void gate(World& world,vec2 center,float direction,float height,float scale) {
    Geometry timber,bronze,top,inscription;
    bool fine=world.quality>=Quality::High;
    if(fine) {
        timber.edgeRadius=0.029f;
        bronze.edgeRadius=0.009f;
        top.edgeRadius=0.004f;
    }
    mat4 base=place(xyz(center,height),vec3(scale),direction);
    for(float sign:{-1.f,1.f}) {
        vec3 foot(sign*2.38f,-0.37f,0);
        vec3 head(sign*2.15f,5.94f,0);
        int sides=fine?44:18;
        timber.cylinder(foot,head,0.32f,0.255f,red,sides);
        bronze.cylinder(foot,glm::mix(foot,head,0.244f),0.378f,0.341f,iron,sides);
        bronze.cylinder(glm::mix(foot,head,0.24f),glm::mix(foot,head,0.267f),0.355f,0.355f,brass,sides);
        if(fine) {
            auto collar=[&](float t,float half,float r,vec3 c) {
                bronze.cylinder(glm::mix(foot,head,t-half),glm::mix(foot,head,t+half),r,r,c,sides);
            };
            collar(0.244f,0.004f,0.369f,color(0xb9793b));
            collar(0.271f,0.005f,0.352f,iron);
            collar(0.754f,0.012f,0.291f,iron);
            collar(0.754f,0.002f,0.298f,brass);
            collar(0.91f,0.013f,0.291f,iron);
            collar(0.922f,0.004f,0.306f,brass);
            bronze.box({sign*3.25f,4.32f,0},{0.11f,0.39f,0.35f},iron);
            bronze.box({sign*3.20f,4.32f,0},{0.021f,0.393f,0.355f},brass);
            for(float y:{4.245f,4.389f})
                bronze.cylinder({sign*3.25f,y,0.166f},{sign*3.25f,y,0.187f},0.021f,0.014f,brass,12);
        }
        timber.box({sign*2.15f,5.56f,0},{0.87f,0.22f,0.73f},cherry);
        timber.box({sign*2.79f,4.53f,0},{0.24f,0.2f,0.55f},lacquer);
    }
    timber.box({0,4.32f,0},{6.59f,0.37f,0.34f},red);
    timber.box({0,5.052f,0},{0.4f,1.24f,0.34f},red);
    bronze.box({0,5.067f,0.211f},{0.74f,1.06f,0.133f},brass);
    top.box({0,5.067f,0.296f},{0.63f,0.935f,0.05f},iron);
    inscription.append(Font::extrude(mincho,U'花',0.32f,0.015f,fine?8:3),place({0,5.261f,0.32f}),brass);
    inscription.append(Font::extrude(mincho,U'霞',0.334f,0.015f,fine?8:3),place({0,4.867f,0.32f}),brass);
    for(float sign:{-1.f,1.f}) {
        bronze.box({0.276f*sign,5.067f,0.321f},{0.012f,0.861f,0.009f},brass);
        bronze.box({0,5.067f+0.425f*sign,0.321f},{0.551f,0.012f,0.009f},brass);
        for(float t:{-1.f,1.f}) {
            auto end=vec3(0.241f*sign,5.067f+t*0.391f,0.326f);
            bronze.cylinder(end-vec3(0,0,0.006f),end+vec3(0,0,0.006f),0.021f,0.016f,brass,10);
        }
    }
    if(fine) shrineGate(world,timber,bronze,top,base,height<0);
    else {
    auto eave=[](float t) {return vec3(4.35f*t,5.83f+0.565f*sq(sq(t)),0);};
    auto rope=[](float t) {return vec3(2.22f*t,3.41f+0.56f*sq(t),0.23f);};
    for(int i=0;i<26;i++) {
        float a=i/13.f-1.f,b=(i+1)/13.f-1.f;
        auto strip=[&](Geometry& g,float width,float y,float h,float span,vec3 col) {
            auto p=eave(a*span)+up(y), q=eave(b*span)+up(y);
            vec3 z(0,0,width*0.5f),v=up(h*0.5f);
            g.face(p+z-v,q+z-v,q+z+v,p+z+v,col);
            g.face(q-z-v,p-z-v,p-z+v,q-z+v,col);
            g.face(p+z+v,q+z+v,q-z+v,p-z+v,col);
            g.face(q+z-v,p+z-v,p-z-v,q-z-v,col);
            if(i==0) g.face(p-z-v,p+z-v,p+z+v,p-z+v,col);
            if(i==25) g.face(q+z-v,q-z-v,q-z+v,q+z+v,col);
        };
        strip(timber,0.84f,0,0.39f,0.953f,red);
        strip(top,1.02f,0.265f,0.228f,1.0f,iron);
        strip(bronze,0.87f,0.146f,0.034f,0.969f,brass);
        timber.cylinder(rope(a),rope(b),0.064f,0.064f,color(0xc29754),7,false);
    }
    for(int i=-4;i<=4;i++) {
        vec3 p=rope(i/5.f);
        if(i%2==0) {
            timber.beam(p,p-up(0.25f)+vec3(0.115f,0,0),{0.042f,0.13f},cream);
            timber.beam(p-up(0.19f),p-up(0.46f)+vec3(0.135f,0,0),{0.042f,0.117f},cream);
        } else timber.cylinder(p-up(0.42f),p,0.078f,0.038f,color(0xd6b460),9);
    }
    }
    world.add(timber,world.wood,base);
    world.add(bronze,world.metal,base);
    world.add(top,world.tiles,base);
    world.add(inscription,world.gold,base);
}

void bridge(World& world) {
    Geometry timber,boards,metal,stone,lamps;
    bool fine=world.quality>=Quality::High;
    if(fine) {
        timber.edgeRadius=0.014f;
        metal.edgeRadius=0.0035f;
        stone.edgeRadius=0.012f;
        boards.edgeRadius=0.006f;
    }
    vec2 axis=glm::normalize(bridgeEnd-bridgeStart);
    vec2 side(-axis.y,axis.x);
    auto point=[&](float t,float x,float h=0.f){
        return xyz(glm::mix(bridgeStart,bridgeEnd,t)+side*x,bridgeHeight(t)+h);
    };
    for(int j=0;j<94;j++) {
        float t=(j+0.5f)/94.f;
        vec3 c=mixColor(0x73462c,0xa4734e,world.random.unit());
        vec3 a=point(j/94.f,0), b=point((j+1)/94.f,0);
        vec3 across=xyz(side,0), normal=glm::normalize(glm::cross(across,b-a));
        auto plank=[&](float thick,float span,float offset,vec3 paint) {
            boards.box(mat4(vec4(across*3.52f,0),vec4(normal*thick,0),vec4((a-b)*span,0),
                            vec4(point(t,0)-normal*offset,1)),paint);
        };
        plank(0.115f,0.974f,0.0575f,c);
        plank(0.069f,1.02f,0.14f,lacquer*0.45f);
        for(float x:{-1.34f,1.34f}) {
            auto p=point(t,x);
            metal.cylinder(p-normal*0.012f,p+normal*0.006f,0.023f,0.021f,iron,12);
            if(fine) {
                metal.cylinder(p+normal*0.004f,p+normal*0.009f,0.015f,0.011f,iron*1.4f,12);
                metal.cylinder(p-normal*0.009f,p+normal*0.002f,0.033f,0.031f,iron*0.8f,20);
            }
        }
    }
    for(float sign:{-1.f,1.f}) {
        if(fine) {
            auto rail=[&](float x,float height,vec2 size,float round,vec3 paint) {
                std::array<vec3,145> arc;
                for(size_t j=0;j<arc.size();j++)
                    arc[j]=point(float(j)/(arc.size()-1),sign*x,height);
                timber.sweep(arc,moulding(size,round),up(1),paint);
            };
            rail(1.61f,0.19f,{0.111f,0.10f},0.011f,cherry);
            rail(1.61f,0.57f,{0.111f,0.10f},0.011f,cherry);
            rail(1.61f,0.962f,{0.164f,0.15f},0.023f,red);
            rail(1.46f,-0.45f,{0.31f,0.63f},0.022f,cherry);
            rail(1.63f,-0.28f,{0.13f,0.114f},0.012f,red);
            rail(1.594f,-0.67f,{0.104f,0.094f},0.009f,lacquer);
        }
        for(int j=0;j<36;j++) {
            float a=j/36.f,b=(j+1)/36.f;
            if(!fine) {
            for(int k=0;k<3;k++) {
                float height=k==0?0.19f:k==1?0.57f:0.964f;
                timber.beam(point(a,sign*1.61f,height),point(b,sign*1.61f,height),
                    k==2?vec2(0.155f,0.15f):vec2(0.111f,0.1f),k==2?red:cherry);
            }
            timber.beam(point(a,sign*1.46f,-0.45f),point(b,sign*1.46f,-0.45f),
                        {0.31f,0.63f},cherry);
            timber.beam(point(a,sign*1.63f,-0.28f),point(b,sign*1.63f,-0.28f),
                        {0.13f,0.114f},red);
            }
            if(j%3) timber.beam(point(a,sign*1.61f,0),point(a,sign*1.61f,0.93f),vec2(0.087f),red);
        }
        for(int j=0;j<=12;j++) {
            float t=j/12.f;
            vec3 p=point(t,sign*1.61f);
            float orient=std::atan2(-side.y,side.x);
            timber.box(place(p+up(0.51f),{0.19f,1.36f,0.19f},orient),red);
            if(fine) {
                metalBand(metal,p,side,0.091f,0.164f,iron);
                metalBand(metal,p,side,1.084f,0.089f,iron);
                for(float h:{0.185f,1.135f})
                    metal.box(place(p+up(h),{0.217f,0.017f,0.217f},orient),brass*0.76f);
                timber.box(place(p+up(0.042f),{0.276f,0.081f,0.271f},orient),lacquer);
                for(float h:{0.57f,0.96f}) {
                    auto out=xyz(side*sign,0);
                    vec3 base=p+out*0.101f+up(h);
                    metal.cylinder(base-out*0.009f,base+out*0.006f,0.047f,0.041f,iron,16);
                    metal.cylinder(base+out*0.006f,base+out*0.017f,0.021f,0.016f,brass,12);
                }
            }
            if(!fine || j%4==0) metal.cylinder(p+up(1.13f),p+up(1.26f),0.162f,0.102f,iron,fine?40:12);
            if(j%4==0) {
                if(fine) chochin(lamps,metal,p+up(1.54f),0.228f,0.286f);
                else lamps.sphere(place(p+up(1.54f),{0.227f,0.303f,0.227f}),vec3(1),24,16);
                if(fine) turn(metal,p,{{0.094f,1.86f},{0.074f,1.88f},{0.03f,1.899f},
                                        {0.015f,1.928f},{0.0001f,1.937f}},brass);
                else metal.cylinder(p+up(1.79f),p+up(1.88f),0.151f,0.118f,iron,12);
                world.lantern(p+up(1.54f));
            } else {
                if(fine) finial(metal,p+up(1.137f));
                else metal.sphere(place(p+up(1.31f),{0.098f,0.109f,0.098f}),brass,10,6);
            }
            if(j==2 || j==10) {
                vec3 z=point(t,sign*1.24f,-0.42f);
                vec3 bottom(z.x,-0.45f,z.z);
                timber.cylinder(bottom,z,0.27f,0.245f,lacquer,12);
                stone.cylinder(bottom,bottom+up(0.79f),0.425f,0.366f,plinth,12);
                for(float d:{-1.f,1.f})
                    timber.beam(z-up(1.27f),point(t+d*0.072f,sign*1.24f,-0.48f),vec2(0.227f),cherry);
                timber.beam(point(t,-1.84f,-0.73f),point(t,1.84f,-0.73f),{0.31f,0.26f},red);
            }
        }
    }
    world.add(timber,world.wood);
    world.add(boards,world.wood);
    world.add(metal,world.metal);
    world.add(stone,world.stone);
    world.add(lamps,world.lamps,mat4(1),false);
}

void stoneLantern(World& world,vec2 q,float scale) {
    Geometry stone,shade,light;

    vec3 origin=world.shore->surface(q)-up(0.09f);
    mat4 base=place(origin,vec3(scale),world.random.range(0.14f,0.8f));
    if(world.quality>=Quality::High) {
        auto location=uint32_t(int(q.x*673.f))+uint32_t(int(q.y*2097.f));
        carvedLantern(world,base,location+world.seed);
        world.lantern(origin+up(1.79f*scale),scale*3.45f);
        return;
    }
    vec3 c=color(0x827d72);
    stone.box(up(0.12f),{0.86f,0.27f,0.86f},c);
    stone.cylinder(up(0.23f),up(0.42f),0.43f,0.23f,c,8);
    stone.cylinder(up(0.4f),up(1.3f),0.166f,0.211f,c,8);
    stone.cylinder(up(1.22f),up(1.39f),0.22f,0.48f,c,8);
    stone.box(up(1.43f),{0.85f,0.12f,0.85f},c);
    for(float a:{-0.27f,0.27f}) for(float b:{-0.27f,0.27f})
        stone.box({a,1.79f,b},{0.086f,0.64f,0.086f},c);
    light.box(up(1.8f),{0.456f,0.583f,0.456f},vec3(1));
    stone.box(up(2.10f),{0.84f,0.12f,0.84f},c);
    stone.box(up(1.57f),{0.68f,0.094f,0.68f},c*0.77f);
    stone.box(up(2.008f),{0.66f,0.083f,0.66f},c*0.92f);
    for(int k=0;k<4;k++) {
        float a=k*pi*0.5f;
        vec3 out(std::cos(a),0,std::sin(a)),right(-out.z,0,out.x);
        for(float x:{-0.135f,0.135f}) {
            stone.box(up(1.79f)+out*0.247f+right*x,{0.026f,0.419f,0.026f},iron);
        }
        stone.beam(up(1.868f)+out*0.247f-right*0.253f,up(1.868f)+out*0.247f+right*0.253f,
                   {0.021f,0.029f},iron);
        for(int i=0;i<10;i++) {
            auto edge=[&](float u,float v) {
                float h=2.15f+0.292f*v+0.081f*u*u*sq(1.f-v);
                return (out+right*u)*glm::mix(0.546f,0.121f,v)+up(h);
            };
            float s=i*0.2f-1, t=s+0.2f;
            auto le=edge(s,0),ri=edge(t,0);
            stone.face(le-up(0.076f),ri-up(0.076f),ri,le,c*0.65f);
            shade.face(le,ri,edge(t,1),edge(s,1),mixColor(0x53662a,0x6f7d39,0.5f+0.4f*std::sin(i*5.7f)));
        }
    }
    stone.cylinder(up(2.426f),up(2.497f),0.18f,0.16f,c,10);
    stone.sphere(place(up(2.578f),{0.129f,0.14f,0.129f}),c,10,6);
    stone.cylinder(up(2.645f),up(2.787f),0.098f,0.006f,c,10);
    world.add(stone,world.stone,base);
    world.add(shade,world.ground,base);
    world.add(light,world.lamps,base,false);
    world.lantern(origin+up(1.79f*scale),scale*3.45f);
}
} // namespace

void World::architecture() {
    pagoda(*this);
    bridge(*this);
    gate(*this,{5.48f,-26.83f},-0.685f,1.45f,0.97f);
    gate(*this,{-20.f,-37.3f},0.31f,-0.5f,1.21f);
    for(vec2 p:{vec2(-13,-4.6f),vec2(-9.24f,-2.6f),vec2(0.7f,-25.4f),vec2(4.9f,-22.3f),
                vec2(-7.5f,6.6f),vec2(-3.46f,10.3f),vec2(7.8f,13.34f),vec2(6.52f,-30.3f)})
        stoneLantern(*this,p,p.y>8.f?0.82f:1.f);

    if(quality>=Quality::High) {
        gardenPath();
        return;
    }
    Geometry path;
    Random r(seed+901);
    for(int i=0;i<4500;i++) {
        vec2 q=r.rectangle({-13,-34},{10,22});
        if(trail(q)>1.04f || (q.y<bridgeStart.y && q.y>bridgeEnd.y)) continue;
        vec3 origin=shore->surface(q);
        float radius=r.range(0.16f,0.46f);
        auto normal=shore->normal(q);
        int sides=r.integer(5,9);
        path.cylinder(origin-normal*0.075f,origin+normal*0.027f,radius,radius*0.91f,
                      mixColor(0x776750,0xb3a58c,r.unit()),sides);
    }
    add(path,stone);
}
} // namespace valley
