#include "botany.hpp"
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>

namespace valley::flora {
namespace {
constexpr float tau=glm::two_pi<float>();
vec3 up(float y) {return {0,y,0};}
vec3 azimuth(float a) {return {std::cos(a),0,std::sin(a)};}

// A cedar on a distant slope. Each swept bough bears overlapping, asymmetric
// sprays. Their folded centres catch light independently of the trunk.
struct Sugi {
    Geometry wood,needles,low;
    bool intermediate=false;
    Random rng;
    explicit Sugi(uint32_t seed):rng(seed) {}
    void spray(vec3 p,vec3 d,vec3 w,float lift,vec3 tint,float phase) {
        vec3 side=glm::normalize(w);
        vec3 along=glm::normalize(d);
        vec3 normal=glm::normalize(glm::cross(d,w));
        float width=glm::length(w);
        if(normal.y<0) normal=-normal;
        auto axis=[&](float t){return p+t*d+up(lift*t*(1.52f*t-0.52f));};
        auto tuft=[&](vec3 a,vec3 b,vec3 side,float size,vec3 colour,vec3 n) {
            vec3 mid=glm::mix(a,b,0.56f);
            auto create=[&](vec3 q,float u,float v,float light) {
                vec3 smooth=glm::normalize(n+side*(v*0.51f)+up(0.15f+0.17f*u));
                return needles.vertex({q,smooth,{u,v*0.5f+0.5f},vec4(colour*light,1),
                                       {0.76f+u*0.24f,phase*(0.92f+0.08f*u)}});
            };
            auto idx=create(a,0,0,0.63f);
            create(mid-side*size-up(size*0.45f),0.46f,-1,0.81f);
            create(mid+up(size*0.63f),0.55f,0,1.08f);
            create(mid+side*size*0.86f-up(size*0.59f),0.61f,1,0.94f);
            create(b,1,0,1.37f);
            needles.triangle(idx,idx+1,idx+2);
            needles.triangle(idx,idx+2,idx+3);
            needles.triangle(idx+1,idx+4,idx+2);
            needles.triangle(idx+2,idx+4,idx+3);
            if(intermediate) {
                // Keep each lobe and its lighting normal, replacing only
                // the folded centre and the sub-pixel terminal spike.
                auto start=uint32_t(low.mesh.vertices.size());
                for(unsigned i:{0u,1u,4u,3u}) low.vertex(needles.mesh.vertices[idx+i]);
                low.quad(start,start+1,start+2,start+3);
            }
        };
        // Feathered compound shoots, with long, downward-hanging lateral
        // lobes and lighter upward-pointing tips. All lobes are real meshes.
        tuft(p,axis(1),side,0.18f*width,tint,normal);
        int pairs=rng.integer(7,10);
        for(int j=0;j<pairs*2;j++) {
            float t=(j+rng.range(0.f,0.81f))/(pairs*2.f);
            float sign=j%2==0?1.f:-1.f;
            float reach=width*(1.f-0.73f*t*t)*rng.range(0.67f,1.24f);
            float angle=rng.range(-0.22f,0.14f);
            vec3 b=(side*sign+along*(0.35f+t*0.67f)+up(angle))*reach;
            vec3 origin=axis(t*0.928f);
            vec3 tip=origin+b-up(lift*(0.205f+0.58f*(1-t))*rng.range(0.42f,1.45f));
            vec3 branch=glm::normalize(tip-origin);
            vec3 edge=glm::normalize(glm::cross(branch,normal));
            float spike=rng.range(0.016f,0.029f);
            vec3 col=tint*rng.range(0.68f,1.24f);
            vec3 face=glm::normalize(normal+side*(0.37f*sign)+along*t);
            float spread=glm::min(0.26f*reach,glm::length(d)*0.114f);
            tuft(origin,tip,edge,spread,col,face);
            // Narrow extensions on alternate leaflets give the crown a
            // fine porous silhouette instead of a stack of planar fans.
            auto mid=glm::mix(origin,tip,rng.range(0.54f,0.82f));
            vec3 dir=branch+edge*(0.64f*sign)+up(rng.range(-0.41f,0.62f));
            auto index=needles.vertex({mid-edge*spread*0.53f,face,{0,0},vec4(col,1),{0.82f,phase}});
            needles.vertex({mid+edge*spread*0.71f,face,{1,0},vec4(col,1),{0.86f,phase}});
            needles.vertex({mid+dir*spike,face,{0.5f,1},vec4(col*1.36f,1),{1,phase}});
            needles.triangle(index,index+1,index+2);
        }
    }
    Shoot make(World& w,int kind) {
        intermediate=w.interactive;
        float silhouette=kind%3==0?0.122f:kind%3==1?0.171f:0.217f;
        float angle=rng.range(0,tau);
        vec3 twist=azimuth(rng.range(0,tau))*rng.range(0.007f,0.028f);
        vec3 lean=azimuth(rng.range(0,tau))*rng.range(0.01f,0.067f);
        auto stem=[&](float t) {return up(t)+twist*std::sin(t*4.8f)+lean*t*t;};
        std::array<vec4,10> trunk;
        for(int i=0;i<10;i++) {
            float t=i/9.f;
            trunk[i]=vec4(stem(t),0.022f-0.020f*t);
        }
        wood.tube(trunk,color(0x472b1b),6);
        float base=rng.range(0.063f,0.305f);
        int boughs=rng.integer(91,122);
        for(int j=0;j<boughs;j++) {
            float t=(j+rng.range(0.01f,0.9f))/boughs;
            float height=base+t*(1-base);
            float a=angle+j*2.399963f+rng.range(-0.38f,0.38f);
            vec3 d=azimuth(a),side=azimuth(a+tau/4);
            float skirt=std::pow(1.f-t,0.61f)*(0.76f+0.24f*std::sin(t*tau*0.59f));
            float r=silhouette*skirt*rng.range(0.64f,1.21f)+0.014f;
            float droop=rng.range(-0.11f,-0.028f)*(1.f-t)+0.07f*t;
            vec3 p=stem(height);
            vec3 end=p+d*r+up(droop);
            vec3 mid=glm::mix(p,end,0.52f)-up(r*0.17f);
            float size=0.235f+0.88f*(1-t);
            std::array<vec4,3> branch{{vec4(p,0.0055f*size),vec4(mid,0.0032f*size),vec4(end,0.00085f)}};
            wood.tube(branch,color(0x543f32),4);
            vec3 c=glm::mix(vec3(0.42f,0.51f,0.64f),vec3(1.12f,1.13f,0.94f),t)*rng.range(0.76f,1.21f);
            float sway=rng.range(0.008f,0.025f);
            spray(p,mid-p,side*0.051f*size,0.023f*size,c*0.76f,sway*0.7f);
            spray(mid,end-mid+up(0.029f*size),side*0.063f*size,0.026f*size,c,sway);
            for(int i=0;i<5;i++) {
                float u=i*0.165f;
                vec3 h=glm::mix(p,end,u)-up(r*0.19f*std::sin(u*3.14f));
                float direction=i%2?1.f:-1.f;
                vec3 tip=h+d*size*(0.041f+0.026f*u)+side*(direction*size*(0.073f-0.027f*u))+
                         up(size*rng.range(-0.04f,0.04f));
                vec3 edge=glm::normalize(glm::cross(tip-h,up(1)));
                spray(h,tip-h,edge*0.032f*size,0.022f*size,c*rng.range(0.71f,1.26f),sway);
            }
            if(intermediate) continue;
            // Alternate proxy for smaller screen footprints in raster passes.
            uint32_t k=low.vertex({p,up(1),{0,0},vec4(c,1)});
            low.vertex({mid+side*0.077f*size,glm::normalize(side+up(1)),{0,1},vec4(c,1)});
            low.vertex({end+up(0.042f),glm::normalize(d+up(1)),{1,1},vec4(c,1)});
            low.vertex({mid-side*0.077f*size,glm::normalize(-side+up(1)),{1,0},vec4(c,1)});
            low.quad(k,k+1,k+2,k+3);
        }
        auto crown=w.model(needles,w.grass);
        crown.farMesh=w.scene.mesh(low.finish());
        crown.lodDistance=186.f;
        return {w.detail(w.model(wood,w.wood),Detail::Limb),w.detail(crown,Detail::Forest)};
    }
};

// Mixed hardwood on the lower slopes. The branches fork in a vase shape.
// Not all leaders reach the same height: the intervals between upper shoots
// admit light and leave the interior structure visible against the sky.
struct Zelkova {
    Geometry wood,leaves,coarse;
    bool intermediate=false;
    Random rng;
    vec3 bark;
    float width;
    explicit Zelkova(uint32_t seed):rng(seed),bark(mixColor(0x3d302b,0x785842,rng.unit())),
        width(rng.range(0.72f,1.31f)) {}
    void leaf(vec3 p,vec3 vector,vec3 colour) {
        vec3 axis=glm::normalize(vector);
        vec3 tangent=glm::normalize(glm::cross(axis,up(1)));
        vec3 normal=glm::normalize(glm::cross(tangent,axis)+tangent*rng.range(-0.81f,0.98f));
        tangent=glm::cross(axis,normal);
        float bend=rng.range(-0.23f,0.36f);
        float span=rng.range(0.21f,0.33f);
        float size=glm::length(vector);
        auto point=[&](float u,float v,float shade) {
            vec3 n=glm::normalize(normal+axis*(2*bend*u)+tangent*(v*0.53f));
            vec3 folded=span*v*tangent-normal*(bend*u*u+0.091f*std::abs(v));
            vec3 q=p+vector*u+size*folded;
            return leaves.vertex({q,n,{u,0.5f+0.5f*v},vec4(colour*shade,1),
                                  {0.87f+0.13f*u,0.023f+0.012f*u}});
        };
        unsigned i=point(0,0,0.76f);
        point(0.29f,-1.f,0.89f);
        point(0.64f,-0.84f,1.01f);
        point(1.f,0.f,1.22f);
        point(0.67f,0.71f,1.09f);
        point(0.35f,0.91f,0.95f);
        point(0.49f,0,1.18f);
        for(unsigned j=0;j<6;j++) leaves.triangle(i+6,i+j,i+(j+1)%6);
        if(intermediate) {
            // Fold the two side pairs into a wider diamond to preserve
            // projected leaf area and the moving outer silhouette.
            auto start=uint32_t(coarse.mesh.vertices.size());
            for(unsigned j:{0u,1u,3u,5u}) {
                auto v=leaves.mesh.vertices[i+j];
                if(j==1 || j==5) {
                    auto& neighbour=leaves.mesh.vertices[i+(j==1?2:4)];
                    vec3 mid=(v.position+neighbour.position)*0.5f;
                    v.position=mid+(mid-p-vector*0.5f)*0.32f;
                    v.normal=glm::normalize(v.normal+neighbour.normal);
                    v.color=glm::mix(v.color,neighbour.color,0.5f);
                }
                coarse.vertex(v);
            }
            coarse.quad(start,start+1,start+2,start+3);
        }
    }
    void twig(vec3 p,vec3 end,vec3 tint) {
        vec3 dir=glm::normalize(end-p);
        vec3 left=glm::normalize(glm::cross(dir,up(1)));
        vec3 n=glm::normalize(glm::cross(left,dir)+up(0.24f));
        wood.cylinder(p,end,0.0017f,0.00043f,bark,3,false);
        int count=rng.integer(8,12);
        for(int j=0;j<count;j++) {
            float t=(j+rng.range(0.15f,0.95f))/count;
            float sign=j%2 ? 1.f:-1.f;
            auto start=glm::mix(p,end,t);
            auto off=dir*(0.35f+0.64f*t)+left*(sign*(1-0.38f*t))+n*rng.range(-0.62f,0.83f);
            float size=rng.range(0.016f,0.037f)*(1.f-0.26f*t);
            vec3 dye=tint*glm::mix(vec3(0.84f,0.92f,1.04f),vec3(1.32f,1.26f,0.93f),t);
            leaf(start,glm::normalize(off)*size,dye*rng.range(0.65f,1.26f));
        }
        if(intermediate) return;
        vec3 mid=glm::mix(p,end,0.56f);
        uint32_t k=coarse.vertex({p,n,{0,0},vec4(tint*0.75f,1)});
        coarse.vertex({mid-left*0.039f,n,{0,1},vec4(tint,1)});
        coarse.vertex({end+dir*0.023f,n,{1,1},vec4(tint*1.18f,1)});
        coarse.vertex({mid+left*0.036f,n,{1,0},vec4(tint,1)});
        coarse.quad(k,k+1,k+2,k+3);
    }
    void branch(vec3 p,vec3 vector,float thickness,int depth) {
        auto end=p+vector;
        auto mid=glm::mix(p,end,0.51f)+rng.direction()*glm::length(vector)*0.089f;
        std::array<vec4,3> nodes{{{p,thickness},{mid,0.786f*thickness},{end,thickness*0.37f}}};
        wood.tube(nodes,bark,depth+4);
        int count=rng.integer(5,depth==0?10:7);
        float twist=rng.range(0,tau);
        auto direction=glm::normalize(vector);
        vec3 tint=glm::mix(vec3(0.46f,0.62f,0.68f),vec3(1.33f,1.27f,0.89f),
                           saturate((end.y-0.34f)*1.61f))*rng.range(0.78f,1.26f);
        for(int i=0;i<count;i++) {
            float t=i==0 ? 1.f : rng.range(0.18f,0.97f);
            auto root=t<0.5f?glm::mix(p,mid,2*t):glm::mix(mid,end,2*t-1);
            float a=twist+i*2.39996f+rng.range(-0.29f,0.29f);
            vec3 off=azimuth(a)*width;
            float leader=i==0?1.58f:0.64f;
            float rise=depth>0?rng.range(0.03f,0.81f):rng.range(-0.95f,0.39f);
            vec3 d=glm::normalize(direction*leader+off+up(rise));
            float reach=glm::length(vector)*rng.range(0.49f,0.732f);
            if(depth>0) branch(root,d*reach,thickness*rng.range(0.37f,0.55f),depth-1);
            else twig(root,root+d*rng.range(0.053f,0.109f),tint);
        }
    }
    Shoot make(World& w) {
        intermediate=w.interactive;
        float length=rng.range(0.238f,0.389f);
        vec3 lean=azimuth(rng.range(0,tau))*rng.range(0.003f,0.068f);
        vec3 top=up(length)+lean;
        vec3 mid=top*0.51f-lean*0.29f;
        std::array<vec4,3> stem{{{up(-0.05f),0.038f},{mid,0.023f},{top,0.012f}}};
        wood.tube(stem,bark,9);
        float a=rng.range(0,tau);
        int count=rng.integer(5,7);
        for(int j=0;j<count;j++) {
            vec3 p=j==0?top:glm::mix(mid,top,rng.range(0.021f,0.932f));
            vec3 offset=azimuth(a+j*2.39996f);
            vec3 d=glm::normalize(up(rng.range(0.59f,1.1f))+offset*(j==0?0.21f:width*0.85f));
            branch(p,d*rng.range(0.239f,0.369f),rng.range(0.0108f,0.016f),2);
        }
        auto crown=w.model(leaves,w.grass);
        crown.farMesh=w.scene.mesh(coarse.finish());
        crown.lodDistance=174.f;
        return {w.detail(w.model(wood,w.wood),Detail::Limb),w.detail(crown,Detail::Forest)};
    }
};
} // namespace

void forest(World& w) {
    std::array<Shoot,14> cedar;
    std::array<Shoot,9> hardwood;
    for(size_t i=0;i<cedar.size();i++) cedar[i]=Sugi(w.seed+4376+51*uint32_t(i)).make(w,int(i));
    for(size_t i=0;i<hardwood.size();i++) hardwood[i]=Zelkova(w.seed+7936+159*uint32_t(i)).make(w);
    Random r(w.seed+69991);
    auto plant=[&](vec3 p,float size,float broadleaf) {
        vec2 q=xz(p);
        float habitat=w.noise.fbm(q*0.061f+vec2(8.74f,-4.4f),4);
        float moisture=saturate(0.46f+w.noise.fbm(q*0.132f,3)*0.65f+r.range(-0.25f,0.25f));
        float slope=saturate((p.y-12.f)/25.f);
        bool deciduous=r.unit()<broadleaf+habitat*0.68f-slope*0.27f;
        float width=size*r.range(0.68f,1.32f);
        auto instance=deciduous ? hardwood[r.integer(0,int(hardwood.size()-1))] :
                                  cedar[r.integer(0,int(cedar.size()-1))];
        vec3 tint;
        if(deciduous) {
            float autumn=w.noise.fbm(q*0.056f+19.47f,3);
            tint=mixColor(0x375128,0x97a746,moisture);
            if(autumn>0.423f) tint=glm::mix(tint,color(0xbe7332),saturate((autumn-0.41f)*2.53f));
            if(r.unit()<0.026f) tint=mixColor(0xb06261,0xe499aa,r.unit());
            size*=r.range(0.81f,1.22f);
        } else {
            tint=mixColor(0x183433,0x587333,moisture);
            if(r.unit()<0.053f) tint=glm::mix(tint,color(0x884640),0.41f);
            if(r.unit()<0.089f) size*=1.41f;
        }
        instance.crown.tint=vec4(tint*r.range(0.64f,1.28f),1);
        auto pose=place(p-up(size*0.048f),{width,size,width},r.range(0,tau));
        // Lean into clearings. The lower stem stays embedded in the hill.
        float lean=r.range(-0.124f,0.128f);
        pose[1].x+=size*(0.048f*habitat+lean);
        pose[1].z+=size*r.range(-0.076f,0.078f);
        w.scene.add(instance.stem,pose);
        w.scene.add(instance.crown,pose);
    };
    for(auto t:w.forest) {
        float shelter=w.noise.fbm(xz(vec3(t))*0.045f+7.145f,4);
        float age=glm::smoothstep(-0.48f,0.54f,shelter+r.range(-0.43f,0.36f));
        float variation=glm::mix(0.56f,1.48f,age);
        plant(vec3(t),t.w*variation,0.416f);
    }
    // Humid, sheltered slopes carry taller mixed stands. Lower growth
    // under the canopy and occasional open banks interrupt the skyline.
    for(int i=0;i<4400;i++) {
        auto q=r.rectangle({-69,-86},{74,34});
        auto p=w.shore->surface(q);
        if(p.y<0.84f || w.shore->normal(q).y<0.51f) continue;
        if(q.x>-20 && q.x<31 && q.y>-42 && q.y<23) continue;
        if(glm::length(q-towerCenter)<13.f || w.trail(q)<4.1f) continue;
        float pocket=w.noise.fbm(q*0.064f,4);
        if(pocket<-0.38f || r.unit()>0.69f+0.81f*pocket) continue;
        float height=r.range(2.35f,7.86f)*(0.93f+0.47f*pocket)*std::min(1.f,p.y*0.51f);
        plant(p,height,0.68f);
    }
}
} // namespace valley::flora
