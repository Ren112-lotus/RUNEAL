#include "botany.hpp"
#include <glm/gtc/constants.hpp>

#include <cmath>

namespace valley::flora {
namespace {
constexpr float tau=glm::two_pi<float>();
vec3 up(float y) {return {0,y,0};}
vec3 azimuth(float a) {return {std::cos(a),0,std::sin(a)};}
vec3 tangent(vec3 d) {return glm::normalize(glm::cross(std::abs(d.y)>0.97f?vec3(1,0,0):up(1),d));}
mat4 alignTo(vec3 origin,vec3 axis,float width) {
    vec3 d=glm::normalize(axis);
    vec3 x=tangent(d);
    return mat4(vec4(x*width,0),vec4(axis,0),vec4(glm::cross(x,d)*width,0),vec4(origin,1));
}
struct SprayBuilder {
    Geometry twigs,blossoms,proxy;
    Random random;
    vec3 branchColor;
    explicit SprayBuilder(uint32_t seed):random(seed),branchColor(color(0x664333)) {}

    void bud(vec3 p,vec3 axis,float radius,vec3 pink) {
        auto x=tangent(axis);
        auto y=glm::cross(axis,x);
        uint32_t base=uint32_t(blossoms.mesh.vertices.size());
        for(int i=0;i<5;i++) {
            float a=i*tau/5;
            vec3 normal=std::cos(a)*x+std::sin(a)*y;
            blossoms.vertex({p+radius*normal,normal,{i/5.f,0.5f},vec4(pink,1)});
        }
        blossoms.vertex({p+axis*radius*1.51f,axis,{0.5f,1},vec4(pink*1.3f,1)});
        blossoms.vertex({p-axis*radius*1.17f,-axis,{0.5f,0},vec4(branchColor,1)});
        for(int i=0;i<5;i++) {
            auto a=base+i,b=base+(i+1)%5;
            blossoms.triangle(a,b,base+5);
            blossoms.triangle(b,a,base+6);
        }
    }
    // Five cup-shaped petals. Two lobes and a notch distinguish cherry
    // flowers from circular discs even when viewed directly into the calyx.
    void flower(vec3 center,vec3 axis,float radius,vec3 pink,float openness) {
        vec3 right=tangent(axis),front=glm::cross(axis,right);
        float start=random.range(0,tau);
        vec3 throat=glm::mix(pink,color(0xd94266),0.73f);
        float curl=random.range(0.04f,0.22f);
        uint32_t far=proxy.vertex({center,axis,{0.5f,0},vec4(throat,1)});
        for(int k=0;k<5;k++) {
            float angle=start+k*tau/5+random.range(-0.085f,0.085f);
            vec3 x=right*std::cos(angle)+front*std::sin(angle);
            vec3 y=glm::cross(axis,x);
            float length=radius*random.range(0.89f,1.08f);
            float width=length*random.range(0.41f,0.55f);
            float lift=(1.0f-openness)*random.range(0.84f,1.16f);
            auto point=[&](float s,float t) {
                return center+x*(s*length*openness)+y*(width*t)+axis*length*
                        (s*lift+0.16f*t*t+curl*s*s+0.046f*std::sin(angle)*t);
            };
            auto petal=[&](float s,float t,vec3 c) {
                vec3 n=glm::normalize(axis-x*(lift+2*curl*s)-y*(0.51f*t));
                return blossoms.vertex({point(s,t),n,{0.5f+0.5f*t,s},vec4(c,1)});
            };
            vec3 powder=pink*random.range(0.96f,1.04f);
            vec3 core=glm::mix(throat,powder,0.72f);
            uint32_t c=petal(0.57f,0,core);
            petal(0,0,throat);
            petal(0.39f,-0.66f,core);
            petal(0.71f,-0.96f,powder);
            petal(0.94f,-0.71f,powder);
            petal(1.0f,-0.29f,powder);
            petal(0.895f,0,powder);
            petal(1.0f,0.29f,powder);
            petal(0.916f,0.78f,powder);
            petal(0.65f,0.96f,powder);
            petal(0.36f,0.61f,core);
            for(uint32_t j=0;j<10;j++) blossoms.triangle(c,c+j+1,c+(j+1)%10+1);
            proxy.vertex({point(0.97f,0),glm::normalize(axis-x*lift),{0.5f,1},vec4(powder,1)});
            proxy.vertex({point(0.49f,0.83f),axis,{0.5f,0.49f},vec4(powder,1)});
        }
        for(uint32_t i=0;i<10;i++) proxy.triangle(far,far+i+1,far+(i+1)%10+1);
        // Radiating filaments terminate in tiny warm yellow anthers.
        int count=8;
        vec3 filament=color(0xffddaf),pollen=color(0xffbf56);
        for(int j=0;j<count;j++) {
            float a=j*2.399963f+start;
            vec3 d=right*std::cos(a)+front*std::sin(a);
            vec3 w=glm::cross(axis,d);
            vec3 head=center+radius*(d*random.range(0.12f,0.32f)+axis*random.range(0.22f,0.48f));
            vec3 side=w*(radius*0.021f);
            uint32_t c=blossoms.vertex({center+side,axis,{0,0},vec4(filament,1)});
            blossoms.vertex({center-side,axis,{1,0},vec4(filament,1)});
            blossoms.vertex({head+side,axis,{1,1},vec4(filament,1)});
            blossoms.triangle(c,c+1,c+2);
            vec3 r=side*2.5f;
            c=blossoms.vertex({head-r,axis,{0,0},vec4(pollen,1)});
            blossoms.vertex({head+r,axis,{1,0},vec4(pollen,1)});
            blossoms.vertex({head+axis*radius*0.066f,d,{0.5f,1},vec4(pollen,1)});
            blossoms.triangle(c,c+1,c+2);
        }
    }
    void whorl(vec3 p,vec3 direction,float size) {
        int count=random.integer(3,5);
        vec3 x=tangent(direction),y=glm::cross(direction,x);
        float roll=random.range(0,tau);
        vec3 paint=mixColor(0xff9ebe,0xfff6f2,random.range(0.39f,1.f));
        for(int i=0;i<count;i++) {
            float a=roll+i*2.4f;
            vec3 d=glm::normalize(direction*random.range(0.42f,1.31f)+x*std::cos(a)+y*std::sin(a));
            vec3 axis=glm::normalize(d+random.direction()*0.55f+up(random.range(-0.45f,0.59f)));
            vec3 tip=p+d*(size*random.range(0.028f,0.062f));
            float r=size*random.range(0.016f,0.028f);
            twigs.cylinder(p,tip,0.00083f,0.00057f,color(0x875037),3,false);
            if(random.unit()<0.11f) bud(tip,axis,r*0.38f,color(0xff7099));
            else flower(tip,axis,r,paint,random.range(0.57f,1.0f));
        }
    }
    Shoot make(World& w,MaterialId material) {
        vec3 spine=random.direction()*0.058f;
        auto center=[&](float s) {return up(0.69f*s)+spine*std::sin(4.f*s);};
        std::array<vec4,8> stem;
        for(int i=0;i<8;i++) stem[i]=vec4(center(float(i)/7.f),0.008f-0.0009f*i);
        twigs.tube(stem,branchColor,6);
        float offset=random.range(0,tau);
        int branches=random.integer(6,9);
        for(int j=0;j<branches;j++) {
            float u=float(j)/(branches-1);
            vec3 start=center(0.09f+u*0.824f);
            vec3 out=azimuth(offset+j*2.4f+random.range(-0.49f,0.49f));
            float reach=random.range(0.16f,0.34f)*(1.f-u*0.56f);
            vec3 tip=start+up(random.range(0.086f,0.258f))+out*reach;
            vec3 bend=random.direction()*0.038f;
            auto path=[&](float t){return glm::mix(start,tip,t)+bend*(4*t*(1-t));};
            std::array<vec4,4> twig;
            for(int i=0;i<4;i++) twig[i]=vec4(path(float(i)/3.f),0.0039f-i*0.00098f);
            twigs.tube(twig,branchColor*random.range(0.68f,1.1f),4);
            int bunches=random.integer(4,8);
            for(int i=0;i<bunches;i++) {
                auto stalk=glm::normalize(out*0.72f+up(0.23f)+random.direction());
                whorl(path(0.19f+0.81f*i/(bunches-1)),stalk,random.range(0.81f,1.17f));
            }
        }
        whorl(center(1),up(1),0.93f);
        auto finish=[&](Geometry& g) {
            for(auto& v:g.mesh.vertices) v.detail.y=std::min(1.f,glm::length(v.position))*0.051f;
        };
        finish(twigs); finish(proxy); finish(blossoms);
        auto petals=w.model(blossoms,material);
        petals.farMesh=w.scene.mesh(proxy.finish());
        petals.lodDistance=28.f;
        return {w.detail(w.model(twigs,w.wood),Detail::Twigs),w.detail(petals,Detail::Flowers)};
    }
};
} // namespace

BlossomKit::BlossomKit(World& world) {
    Material petals;
    petals.surface=Surface::Blossom;
    petals.roughness=0.63f;
    auto material=world.scene.material(petals);
    for(int i=0;i<12;i++) {
        SprayBuilder builder(world.seed+0x2345af+337*i);
        sprays.push_back(builder.make(world,material));
    }
}
void BlossomKit::cluster(std::vector<Instance>& out,vec3 joint,Random& random,bool large) const {
    int count=large?random.integer(9,14):random.integer(6,11);
    float start=random.range(0,tau);
    for(int j=0;j<count;j++) {
        float a=start+j*2.399963f+random.range(-0.26f,0.26f);
        float h=random.range(-0.56f,0.99f);
        vec3 d=glm::normalize(azimuth(a)*std::sqrt(1-h*h)+up(h*0.73f));
        float size=random.range(0.79f,1.39f);
        float width=random.range(0.85f,1.26f);
        auto shoot=sprays[random.integer(0,int(sprays.size())-1)];
        mat4 pose=alignTo(joint,d*size,width);
        shoot.crown.tint=vec4(glm::mix(vec3(1,0.64f,0.79f),vec3(1.0f,1.02f,0.96f),random.unit()),1);
        out.push_back({pose,shoot.stem});
        out.push_back({pose,shoot.crown});
    }
}
} // namespace valley::flora


namespace valley::flora {
void fallen(Geometry& g,vec3 center,vec3 normal,float yaw,float length,vec3 tint) {
    vec3 aux=std::abs(normal.y)>0.83f?vec3(0,0,1):vec3(0,1,0);
    vec3 t=glm::normalize(glm::cross(normal,aux));
    vec3 across=std::cos(yaw)*t+std::sin(yaw)*glm::cross(normal,t);
    vec3 along=glm::cross(normal,across);
    constexpr int rows=5,cols=6;
    for(int j=0;j<=rows;j++) {
        float v=float(j)/rows;
        float radius=0.36f*(0.05f+0.95f*std::sin(1.89f*v));
        for(int i=0;i<=cols;i++) {
            float u=float(i)/cols;
            float x=u*2.f-1;
            float notch=sq(v*v)*(0.146f*x*x+0.081f*std::exp(-x*x*45.f));
            float y=v-0.47f-notch;
            float z=0.011f+0.084f*x*x*v+0.081f*y*y+0.021f*y;
            vec3 pos=center+length*(across*(radius*x)+along*y+normal*z);
            vec3 n=glm::normalize(normal-0.41f*x*v*across-0.158f*y*along);
            vec3 c=glm::mix(tint*vec3(0.81f,0.35f,0.47f),tint,glm::smoothstep(0.f,0.66f,v));
            auto id=g.vertex({pos,n,{u,v},vec4(c,1)});
            if(i && j) g.quad(id-cols-2,id-cols-1,id,id-1);
        }
    }
}
} // namespace valley::flora

