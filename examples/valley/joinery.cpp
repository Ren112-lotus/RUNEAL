#include "craft.hpp"

namespace valley::craft {
namespace {
const vec3 ebony=color(0x361b15),copper=color(0xba7936);
const vec3 mineral=color(0x29524d);
struct Bay {
    Geometry& wood;
    Geometry& metal;
    Geometry& paper;
    float angle;
    vec3 face,right;
    float radius,floor,eave;
    int level,side;

    vec3 local(float x,float y,float z) const {
        return face*(radius+z)+right*x+up(y);
    }
    void block(Geometry& g,float x,float y,float z,vec3 size,vec3 c) const {
        g.box(place(local(x,y,z),size,angle),c);
    }
    void stud(float x,float y,float z,float radius,vec3 c) const {
        vec3 p=local(x,y,z);
        metal.cylinder(p-face*0.009f,p+face*0.011f,radius,radius*0.66f,c,12);
    }

    void doors(float center,float span,float lo,float hi) const {
        float mid=(lo+hi)*0.5f;
        float height=hi-lo;
        for(float sign:{-1.f,1.f}) {
            float x=center+span*0.25f*sign;
            block(wood,x,mid,0.01f,{0.5f*span-0.008f,height,0.141f},lacquer);
            for(int i=0;i<5;i++) {
                float px=x+span*0.087f*(i-2);
                vec3 tint=mixColor(0x86231a,0xa42d19,0.52f+0.25f*std::sin(i*1.7f));
                block(wood,px,mid,0.077f,{span*0.087f-0.003f,height,0.031f},tint);
            }
            for(float t:{-1.f,1.f})
                block(wood,x+span*0.211f*t,mid,0.099f,{0.079f,height,0.057f},cherry);
            for(int i=0;i<4;i++) {
                float y=glm::mix(lo+0.097f,hi-0.107f,i/3.f);
                block(wood,x,y,0.121f,{span*0.49f,0.114f,0.047f},red);
                block(metal,x+sign*span*0.101f,y,0.147f,{span*0.285f,0.102f,0.027f},iron);
                float hinge=center+sign*span*0.493f;
                metal.cylinder(local(hinge,y-0.092f,0.135f),local(hinge,y+0.092f,0.135f),
                              0.031f,0.031f,copper,16);
                for(int j=0;j<3;j++) stud(x+sign*span*j*0.09f,y,0.163f,0.019f,brass);
                stud(x-sign*span*0.18f,y,0.146f,0.021f,copper);
            }
            float handle=center+sign*0.148f;
            float y=mid+0.047f;
            for(int i=0;i<10;i++) {
                float a=i*0.2f*pi;
                stud(handle+0.094f*std::cos(a),y+0.094f*std::sin(a),0.119f,0.041f,iron);
            }
            vec3 p=local(handle,y,0.13f);
            metal.cylinder(p-face*0.027f,p,0.112f,0.095f,copper,28);
            metal.cylinder(p,p+face*0.024f,0.092f,0.076f,iron,24);
            metal.sphere(place(p+face*0.041f,vec3(0.039f)),brass,12,7);
            std::vector<vec4> ring;
            for(int i=0;i<=24;i++) {
                float a=i*pi/12;
                ring.emplace_back(p+face*0.059f+right*(0.073f*std::cos(a))
                                  +up(0.078f*std::sin(a)-0.073f),0.011f);
            }
            metal.tube(ring,brass,8);
        }
    }

    void screen(float center,float span,int index,bool entry) const {
        float lo=floor+(entry?0.204f:0.626f);
        float hi=eave-0.824f;
        float h=hi-lo;
        float mid=(hi+lo)*0.5f;
        vec3 dark=ebony*0.84f;
        if(entry) doors(center,span,lo,hi);
        else {
            block(wood,center,mid,-0.067f,{span+0.157f,h+0.23f,0.117f},dark);
            block(wood,center,floor+0.396f,0.005f,{span+0.125f,0.46f,0.133f},cherry);
            block(wood,center,lo-0.031f,0.052f,{span+0.26f,0.118f,0.16f},lacquer);
            for(int sign:{-1,1}) {
                float x=center+span*0.237f*sign;
                block(wood,x,lo-0.22f,0.08f,{span*0.437f,0.194f,0.026f},lacquer);
                block(wood,x,lo-0.22f,0.096f,{span*0.399f,0.164f,0.021f},red*0.71f);
            }
            // Adjacent panels share the lighting of the same room. The
            // texture has a clamped gutter around each sheet for minification.
            vec3 a=local(center-span*0.5f,lo,0.033f);
            vec3 b=local(center+span*0.5f,lo,0.033f);
            auto panel=[&](vec3 p,float u,float v) {
                return paper.vertex({p,face,shojiCoordinates(level,side,index,{u,v})});
            };
            auto k=panel(a,0,0);
            panel(b,1,0);
            panel(b+up(h),1,1);
            panel(a+up(h),0,1);
            paper.quad(k,k+1,k+2,k+3);
            float divide=hi-0.266f;
            int columns=span>1.45f?10:8;
            for(int i=0;i<=columns;i++) {
                float x=center+span*(float(i)/columns-0.5f);
                bool frame=i==0||i==columns||i==columns/2;
                block(wood,x,mid,frame?0.087f:0.054f,{frame?0.052f:0.016f,h,frame?0.08f:0.031f},dark);
                if(frame) {
                    block(metal,x,lo+0.084f,0.127f,{0.049f,0.121f,0.011f},iron);
                    stud(x,lo+0.115f,0.135f,0.011f,copper);
                }
            }
            int rows=h>1.6f?7:5;
            for(int j=1;j<rows;j++)
                block(wood,center,glm::mix(lo,divide,float(j)/rows),0.05f,{span,0.015f,0.022f},dark);
            for(float y:{divide,hi-0.043f})
                block(wood,center,y,0.083f,{span,0.048f,0.051f},dark);
            // Small tilted slats in the transom form a band of lozenges.
            float width=span/columns;
            for(int i=0;i<columns;i++) {
                float x=center+span*(float(i)/columns-0.5f);
                for(int sign:{-1,1}) {
                    vec3 a=local(x,divide+0.109f+0.073f*sign,0.051f);
                    vec3 b=local(x+width,divide+0.109f-0.073f*sign,0.051f);
                    wood.beam(a,b,{0.019f,0.016f},lacquer);
                }
            }
        }
        block(wood,center,hi+0.116f,0,{span+0.182f,0.38f,0.139f},lacquer);
        for(int sign:{-1,1}) {
            float px=center+sign*span*0.5f;
            block(wood,px,mid,0.062f,{0.071f,h+0.179f,0.099f},red);
        }
    }


    // Three diminishing corbels advance the load from the round shaft out
    // under the purlin. The shoulders are stepped and painted at the end grain.
    void bracket(float x,bool corner) const {
        vec3 p=local(x,0,0);
        if(!corner) {
            wood.cylinder(p+up(floor+0.153f),p+up(eave-0.737f),0.162f,0.147f,red,24);
            turn(metal,p,{{0.167f,floor+0.138f},{0.195f,floor+0.206f},
                {0.187f,floor+0.227f},{0.176f,floor+0.237f},{0.166f,floor+0.365f},
                {0.171f,floor+0.387f},{0.165f,floor+0.397f}},iron,24);
            metal.cylinder(p+up(floor+0.369f),p+up(floor+0.381f),0.174f,0.174f,copper,24);
            metal.cylinder(p+up(eave-1.01f),p+up(eave-0.914f),0.15f,0.155f,iron,24);
            metal.cylinder(p+up(eave-0.998f),p+up(eave-0.981f),0.155f,0.155f,brass,24);
        }
        for(int row=0;row<3;row++) {
            float y=eave-0.826f+row*0.232f;
            float front=0.424f+row*0.246f;
            float breadth=0.397f+row*0.164f;
            block(wood,x,y,front-0.272f,{0.193f,0.136f,0.548f},cherry);
            block(wood,x,y+0.034f,front-0.116f,{breadth,0.083f,0.193f},red);
            block(wood,x,y-0.028f,front-0.116f,{breadth-0.116f,0.061f,0.166f},red);
            block(wood,x,y-0.063f,front-0.127f,{breadth-0.178f,0.017f,0.156f},cream);
            block(wood,x,y+0.13f,front-0.137f,{0.223f,0.129f,0.225f},lacquer);
            block(wood,x,y+0.148f,front-0.136f,{0.274f,0.09f,0.249f},row==1?mineral:red);
            block(wood,x,y,front+0.007f,{0.191f,0.134f,0.027f},cream*0.92f);
            block(wood,x,y-0.019f,front+0.023f,{0.12f,0.073f,0.013f},mineral);
            stud(x,y-0.016f,front+0.03f,0.032f,brass);
            for(int sign:{-1,1}) {
                float a=x+sign*(breadth*0.5f-0.071f);
                block(wood,a,y+0.094f,front-0.096f,{0.111f,0.081f,0.176f},cherry);
                block(wood,a,y+0.14f,front-0.096f,{0.136f,0.052f,0.192f},cream);
            }
        }
    }
};
} // namespace
void facade(Geometry& timber,Geometry& metal,Geometry& paper,float radius,
            float floor,float eave,int level,int side) {
    const float angle=side*pi*0.5f;
    vec3 face(std::sin(angle),0,std::cos(angle));
    Bay bay{timber,metal,paper,angle,face,{face.z,0,-face.x},radius,floor,eave,level,side};
    int count=level==0?5:3;
    float step=2*radius/count;
    for(int i=0;i<count;i++) {
        float x=(i+0.5f)*step-radius;
        bay.screen(x,step-0.264f,i,!level && i==count/2);
    }
    for(int i=0;i<=count;i++) bay.bracket(i*step-radius,i==count);
    bay.block(timber,0,eave-0.85f,0.087f,{2*radius+0.341f,0.179f,0.153f},red);
    bay.block(timber,0,eave-0.789f,0.174f,{2*radius+0.415f,0.036f,0.066f},cream);
    bay.block(timber,0,eave-0.63f,0.326f,{2*radius+0.811f,0.143f,0.158f},cherry);
    bay.block(timber,0,eave-0.399f,0.592f,{2*radius+1.255f,0.168f,0.218f},mineral);
    bay.block(timber,0,eave-0.342f,0.686f,{2*radius+1.32f,0.048f,0.074f},cream);
    bay.block(timber,0,eave-0.164f,0.796f,{2*radius+1.74f,0.192f,0.278f},red);
    bay.block(timber,0,floor-0.037f,0.822f,{2*radius+1.84f,0.152f,0.171f},cherry);
    bay.block(timber,0,floor+0.023f,0.906f,{2*radius+1.862f,0.02f,0.026f},cream);
}
} // namespace valley::craft


namespace valley::craft {
namespace {
vec3 catenary(float t) {return {2.233f*t,3.389f+0.561f*t*t,0.236f};}

// Three laid ropes with counter-twisted straw on the outside. The bundle
// thickens towards the middle of the span and is bound at each post.
void shimenawa(Geometry& fibre) {
    Random rng(14021);
    for(int i=0;i<3;i++) {
        for(int j=-1;j<7;j++) {
            std::vector<vec4> spine;
            int steps=j<0?374:520;
            for(int s=0;s<=steps;s++) {
                float t=2.f*s/steps-1;
                float phase=t*17*pi+i*pi*2/3;
                float a=phase+pi*2*j/7-t*pi*24;
                vec3 axis=glm::normalize(vec3(2.233f,t*1.122f,0));
                vec3 across(0,0,1),vertical=glm::cross(across,axis);
                auto radial=[&](float angle){return across*std::cos(angle)+vertical*std::sin(angle);};
                float radius=0.041f-0.017f*t*t;
                vec3 p=catenary(t)+radius*radial(phase);
                if(j>=0) p+=radius*radial(a)*0.84f;
                spine.emplace_back(p,radius*(j<0?0.97f:0.195f));
            }
            auto tint=mixColor(0x927349,0xd0ae72,j<0?0.14f:rng.range(0.26f,1.f));
            fibre.tube(spine,tint,j<0?10:5);
        }
    }
    for(int s:{-1,1}) {
        for(int i=0;i<7;i++) {
            float t=s*(0.846f+0.011f*i);
            auto n=glm::normalize(vec3(2.233f,t*1.122f,0));
            auto p=catenary(t);
            float r=0.073f-i*0.0012f;
            fibre.cylinder(p-n*0.016f,p+n*0.016f,r,r-0.002f,
                           mixColor(0xb8a472,0xe2d4a7,rng.unit()),16);
        }
        std::vector<vec4> binding;
        for(int i=0;i<=80;i++) {
            float t=i/80.f;
            binding.emplace_back(2.223f*s+0.298f*std::cos(4*pi*t),3.76f+0.12f*t,
                                 0.298f*std::sin(4*pi*t),0.034f);
        }
        fibre.tube(binding,color(0xc6a265),8);
    }
    for(int i=-4;i<=4;i++) {
        vec3 p=catenary(i/5.f);
        if(i%2) {
            for(int j=0;j<94;j++) {
                auto q=rng.disk();
                vec3 dir(q.x,0,q.y);
                float length=rng.range(0.398f,0.543f);
                vec3 a=p+0.026f*dir;
                vec3 tip=p+0.103f*dir-up(length)+vec3(0.034f,0,0);
                vec3 mid=glm::mix(a,tip,0.39f)-0.026f*dir;
                std::array<vec4,4> stalk{vec4(a,0.0042f),vec4(mid,0.0051f),
                    vec4(glm::mix(mid,tip,0.572f)+0.013f*dir,0.005f),vec4(tip,0.0021f)};
                fibre.tube(stalk,mixColor(0xad7230,0xf5dc8b,rng.unit()),4);
            }
            for(int k=0;k<6;k++) {
                vec3 point=p-up(0.112f+k*0.009f);
                fibre.cylinder(point,point+up(0.0081f),0.052f,0.052f,color(0xe6c480),16);
            }
        } else {
            float a=rng.range(-0.27f,0.34f);
            vec3 x=vec3(std::cos(a),0,std::sin(a)),y=glm::normalize(up(1)+x*0.19f);
            vec3 out=glm::normalize(glm::cross(x,y));
            vec3 stem=p+out*0.053f-x*0.018f;
            vec3 white=color(0xf4eedf);
            fibre.face(stem-x*0.034f-up(0.174f),stem+x*0.034f-up(0.174f),
                       stem+x*0.034f+up(0.027f),stem-x*0.034f+up(0.027f),white);
            for(int k=0;k<4;k++) {
                float t=k/4.f;
                vec3 a=stem-up(0.115f+0.113f*k)+x*(0.107f*t)+out*(0.032f*t*t);
                vec3 b=a+x*0.16f-y*0.096f-out*0.014f;
                vec3 c=b-y*0.119f+out*0.012f;
                vec3 d=a-y*0.115f;
                fibre.face(d,c,b,a,white);
                if(k<3) {
                    auto next=stem-up(0.228f+0.113f*k)+x*(0.107f*(t+0.25f))
                        +out*(0.032f*sq(t+0.25f));
                    fibre.face(c,next-up(0.087f)-out*0.011f,next,b,white*0.81f);
                }
            }
        }
    }
}
} // namespace
void shrineGate(World& world,Geometry& wood,Geometry& bronze,Geometry& tile,const mat4& base,
                bool flooded) {
    auto layer=[&](Geometry& g,float width,float y,float h,float span,float fillet,vec3 c) {
        std::vector<vec3> beam;
        for(int j=0;j<=80;j++) {
            float t=(j/40.f-1)*span;
            beam.emplace_back(4.35f*t,5.83f+0.565f*sq(sq(t))+y,0);
        }
        g.sweep(beam,moulding({width,h},fillet),up(1),c);
    };
    layer(wood,0.84f,0,0.389f,0.956f,0.03f,red);
    layer(tile,1.035f,0.259f,0.243f,1.0f,0.034f,iron);
    layer(bronze,0.897f,0.141f,0.031f,0.969f,0.008f,brass);
    layer(bronze,1.049f,0.287f,0.019f,1.f,0.004f,color(0x594837));
    layer(tile,0.942f,0.387f,0.063f,0.977f,0.017f,iron*1.46f);
    Geometry rope,granite;
    shimenawa(rope);
    for(int sign:{-1,1}) {
        float x=sign*2.36f;
        if(flooded)
            wood.cylinder({x,-7.9f,0},{x,-0.21f,0},0.401f,0.355f,lacquer,24);
        else {
            turn(granite,vec3(x,0,0),{{0.681f,-0.63f},{0.657f,-0.019f},{0.652f,0.046f},
                {0.633f,0.059f},{0.512f,0.077f},{0.493f,0.163f},{0.466f,0.183f},
                {0.402f,0.199f},{0.32f,0.209f}},plinth,16);
        }
    }
    world.add(rope,world.standard,base);
    world.add(granite,world.granite,base);
}
} // namespace valley::craft

