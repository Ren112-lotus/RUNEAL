#include "botany.hpp"
#include "workers.hpp"

#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>

namespace valley {
namespace {
constexpr float pi=glm::pi<float>();
constexpr float tau=2*pi;
vec3 up(float y) {return {0,y,0};}
vec3 direction(float angle) {return {std::cos(angle),0,std::sin(angle)};}

// Draw a small cutout atlas entirely from twigs, leaves and flower strokes.
// Coordinates are in pixels so antialiased edges survive mip generation.
struct LeafStamp {
    static constexpr int side=384;
    Image image{side,side,std::vector<uint8_t>(side*side*4,0)};
    LeafStamp() {
        for(int i=0;i<side*side;i++) {
            image.rgba[4*i]=image.rgba[4*i+1]=image.rgba[4*i+2]=207;
        }
    }
    void stroke(vec2 from,vec2 to,float width,vec3 rgb,bool point=false) {
        vec2 d=to-from;
        float len=glm::length(d);
        if(len<0.0001f) return;
        vec2 axis=d/len, n(-axis.y,axis.x);
        glm::ivec2 lo(glm::clamp(glm::min(from,to)-width-1.f,vec2(0),vec2(side-1)));
        glm::ivec2 hi(glm::clamp(glm::max(from,to)+width+1.f,vec2(0),vec2(side-1)));
        for(int y=lo.y;y<=hi.y;y++) for(int x=lo.x;x<=hi.x;x++) {
            vec2 q=vec2(x,y)-from;
            float t=glm::dot(q,axis)/len;
            float s=glm::dot(q,n);
            float w=point?width*std::sqrt(std::max(0.f,4*t*(1-t))):width;
            if(t<0 || t>1 || std::abs(s)>w+0.4f) continue;
            float opacity=saturate(w+0.4f-std::abs(s));
            int i=(y*side+x)*4;
            for(int k=0;k<3;k++) {
                float v=rgb[k]*(point && s>0?0.93f:1.f);
                image.rgba[i+k]=uint8_t(255.f*saturate(v));
            }
            image.rgba[i+3]=uint8_t(std::max(float(image.rgba[i+3]),255.f*opacity));
        }
    }
    void flower(vec2 center,float r,float angle,vec3 tint) {
        for(int k=0;k<5;k++) {
            float a=angle+tau*k/5.f;
            stroke(center,center+vec2(std::cos(a),std::sin(a))*r,r*0.41f,tint,true);
        }
        stroke(center-vec2(1,0),center+vec2(1,0),1.07f,{1,0.78f,0.48f});
    }
};

MaterialId cutouts(World& w,Image image,float cutoff) {
    Material m;
    m.albedo=w.scene.texture(std::move(image));
    m.surface=Surface::Foliage;
    m.alphaCutoff=cutoff;
    m.roughness=0.86f;
    return w.scene.material(m);
}
MaterialId leaves(World& w,bool blossom) {
    LeafStamp c;
    Random r(blossom?6573:457);
    auto grey=[&] {return r.range(0.77f,1.f);};
    for(int j=0;j<36;j++) {
        vec2 offset=r.disk()*126.f;
        vec2 center=vec2(192)+offset;
        float size=r.range(28,64);
        for(int i=0;i<37;i++) {
            vec2 p=center+r.disk()*size;
            float a=r.range(0,tau);
            float shade=grey();
            if(blossom) c.flower(p,r.range(4.1f,10.4f),a,vec3(shade)*vec3(1,0.968f,0.982f));
            else {
                float width=r.range(3.9f,8.3f);
                c.stroke(p,p+vec2(std::cos(a),std::sin(a))*r.range(10,32),width,
                         vec3(shade)*vec3(0.96f,1,0.94f),true);
            }
        }
    }
    return cutouts(w,std::move(c.image),0.41f);
}
MaterialId conifer(World& w) {
    LeafStamp c;
    Random r(850);
    c.stroke({191,379},{192,4},3.5f,{0.45f,0.36f,0.23f});
    for(int j=0;j<230;j++) {
        float t=r.range(0.02f,0.92f);
        float side=j%2?1.f:-1.f;
        vec2 trunk(192+r.range(-3,3),t*365);
        float length=(14.f+168.f*t)*r.range(0.3f,1.05f);
        float bend=r.range(0.08f,0.38f);
        vec2 tip=trunk+vec2(side*length,bend*length);
        c.stroke(trunk,tip,2.6f,vec3(0.59f));
        float light=r.range(0.56f,0.94f);
        for(int n=0;n<27;n++) {
            float v=r.unit();
            vec2 a=glm::mix(trunk,tip,v);
            float size=r.range(5.f,18.f)*(1.f-0.55f*v);
            vec2 spread=r.rectangle({0.52f,-1.15f},{1.8f,1.75f});
            vec2 b=a+vec2(side*spread.x,spread.y)*size;
            float shade=light+r.range(-0.08f,0.09f);
            c.stroke(a,b,r.range(1.6f,5.1f),vec3(shade),true);
        }
    }
    return cutouts(w,std::move(c.image),0.285f);
}

void card(Geometry& g,vec3 center,vec3 x,vec3 y,vec3 normal,vec3 c,float ao,float wind) {
    // Curved lighting normals avoid flat highlights when cutout planes intersect.
    uint32_t start=uint32_t(g.mesh.vertices.size());
    for(auto v:std::array<vec2,4>{{{-1,-1},{1,-1},{1,1},{-1,1}}}) {
        vec3 delta=x*v.x+y*v.y;
        vec3 N=glm::normalize(normal+glm::normalize(delta)*0.39f);
        g.vertex({center+delta,N,{0.5f+0.5f*v.x,0.5f-0.5f*v.y},vec4(c,1),
                    {ao*(0.91f+0.09f*v.y),wind*(0.78f+0.22f*v.y)}});
    }
    g.quad(start,start+1,start+2,start+3);
}

void distantForest(World& w) {
    auto mat=conifer(w);
    Geometry g;
    for(int side=0;side<3;side++) {
        vec3 x=direction(side*pi/3.f)*0.316f;
        card(g,up(0.5f),x,up(0.5f),up(1),vec3(1),0.9f,0.067f);
    }
    auto fir=w.model(g,mat,false);
    Random r(w.seed+8717);
    for(auto p:w.forest) {
        float angle=r.range(0,tau);
        float size=r.range(0.82f,1.19f);
        fir.tint=vec4(mixColor(0x102c27,0x46763d,r.unit()),1);
        w.scene.add(fir,place(vec3(p),vec3(p.w*size,p.w,p.w*size),angle));
    }
}

struct Tree {
    Model trunk,foliage;
    std::vector<Instance> sprays;
    void add(World& w,vec3 p,float scale,float angle,vec3 tint) const {
        auto transform=place(p,vec3(scale),angle);
        w.scene.add(trunk,transform);
        if(!sprays.empty()) {
            vec4 dye(glm::mix(vec3(1),tint,0.42f),1);
            for(auto& s:sprays) {
                auto model=s.model;
                auto kind=w.scene.get(model.material).surface;
                if(kind==Surface::Blossom) model.tint*=dye;
                if(kind==Surface::Foliage) model.tint*=vec4(tint,1);
                w.scene.add(model,transform*s.world);
            }
            return;
        }
        auto leaves=foliage;
        leaves.tint=vec4(tint,1);
        w.scene.add(leaves,transform);
    }
};
// The same centre line positions the geometry and the children of a branch.
// Sampling the chord at a fork can leave free ends on the inside of a bend.
struct Limb {
    vec3 a,b,bend,jitter;
    vec3 operator()(float t) const {
        return glm::mix(a,b,t)+bend*(4*t*(1-t))+jitter*std::sin(t*tau)
             +jitter*0.13f*std::sin(t*5.f*pi);
    }
};

MaterialId barkSurface(World& w) {
    Material m;
    m.surface=Surface::Bark;
    m.roughness=0.89f;
    return w.scene.material(m);
}

struct Arbor {
    Random random;
    Geometry bark,leaves;
    Sculpture trunk;
    vec3 barkColor;
    bool pink;
    const flora::BlossomKit* flowers=nullptr;
    const flora::FoliageKit* greens=nullptr;
    std::vector<Instance> sprays;
    Random sprayRandom;
    explicit Arbor(uint32_t seed,bool blossoms):random(seed),
        barkColor(color(blossoms?0x593a30:0x5e3c29)),pink(blossoms),sprayRandom(seed+28931) {}
    Limb branch(vec3 a,vec3 b,float r0,float r1,vec3 bend,int sides=7) {
        Limb axis{a,b,bend,random.direction()*(r0*(r0>0.28f?0.086f:0.23f))};
        vec3 tint=barkColor*random.range(0.82f,1.04f);
        bool fuse=(flowers || greens) && r0>=0.05f;
        int count=fuse?(r0>0.19f?19:10):5;
        std::vector<vec4> path;
        for(int i=0;i<=count;i++) {
            float t=float(i)/count;
            float r=glm::mix(r0,r1,t);
            if(fuse) {
                float foot=std::pow(1-t,6.f);
                r=std::max(0.023f,r*(1.f+0.057f*foot+0.038f*std::sin(8.f*t+b.x)));
            }
            path.emplace_back(axis(t),r);
        }
        if(fuse) trunk.stroke(path,tint,0.46f);
        else bark.tube(path,tint,(flowers || greens)?9:sides);
        return axis;
    }

    void sculpt(uint32_t seed,bool detailed) {
        // The coarse cambium flutes are part of the silhouette. Preserve
        // the microstructure and lenticels for the shared material shader.
        Noise growth(seed+17);
        float cell=detailed?0.017f:0.023f;
        auto shell=trunk.build(cell,[&](Vertex& v,const Sculpture::Brush& brush) {
            vec3 p=v.position;
            auto q=xz(p)+vec2(0.135f,-0.054f)*p.y;
            q+=vec2(growth(vec2(p.x,p.y)*1.71f),growth(vec2(p.z,p.y)*1.47f))*0.071f;
            float roughness=growth.fbm(q*5.15f,4,0.52f);
            float cleft=1.f-glm::smoothstep(0.005f,0.14f,std::abs(roughness));
            float groove=growth.fbm(q*2.74f,3);
            float amplitude=std::min(0.054f,brush.radius*0.18f);
            float ridges=roughness*0.43f+groove*0.86f-cleft*0.18f;
            v.position+=v.normal*(amplitude*ridges);
            v.color*=vec4(vec3(1.f+0.36f*roughness+0.22f*groove-0.29f*cleft),1);
        });
        shell.computeNormals();
        bark.append(shell);
    }
    Tree install(World& w,MaterialId mat) {
        auto wood=w.model(bark,barkSurface(w));
        if(flowers || greens) return {w.detail(wood,Detail::Bark),{},std::move(sprays)};
        return {wood,w.model(leaves,mat)};
    }
    void tuft(vec3 center,vec3 scale,int count,bool detailed,float light) {
        if(greens) {
            greens->cluster(sprays,center,sprayRandom);
            return;
        }
        if(flowers) {
            flowers->cluster(sprays,center,sprayRandom,detailed);
            return;
        }
        float hue=random.range(0.81f,1.13f);
        for(int i=0;i<count;i++) {
            auto outward=random.direction();
            vec3 offset=outward*scale*random.range(0.43f,1.1f);
            vec3 q=center+offset;
            float az=random.range(0,tau);
            float roll=random.range(-0.82f,0.82f);
            vec3 x=direction(az), y=glm::normalize(up(1)+direction(az+pi/2)*roll*1.71f);
            if(i%3==0) y=glm::normalize(direction(az+pi/2)+up(0.56f+roll*0.4f));
            float size=random.range(0.36f,0.72f)*(detailed?0.83f:1.23f);
            float ao=std::clamp(0.82f+0.164f*outward.y+light,0.37f,1.f);
            float shade=random.range(0.84f,1.16f)*hue;
            vec3 c=pink?glm::mix(vec3(0.92f,0.72f,0.83f),vec3(1.15f,1,0.99f),
                saturate(random.unit()+outward.y*0.33f)):vec3(1,1,random.range(0.76f,1.14f));
            vec3 normal=glm::normalize(outward+up(0.83f)+random.direction()*0.32f);
            float sway=random.range(0.045f,0.114f);
            card(leaves,q,x*size,y*(size*random.range(0.72f,1.03f)),normal,c*shade,ao,sway);
        }
    }
    void grow(uint32_t seed,bool detailed,const flora::BlossomKit* kit=nullptr,const flora::FoliageKit* foliage=nullptr) {
        flowers=kit;
        greens=foliage;
        vec3 root=up(-0.34f),split={0.18f,2.519f,0.09f};
        // One uninterrupted trunk before the crown divides. Keep the
        // original random sequence for the placement of lateral shoots.
        auto trunkLine=branch(root,split,0.61f,0.306f,{0.203f,0.f,-0.127f},12);
        random.direction();
        random.unit();
        for(int i=0;i<9;i++) {
            vec3 dir=direction(i*2.399963f);
            branch(vec3(0.23f,0.49f,0.028f)+dir*0.11f,dir*random.range(0.87f,1.73f)-up(0.26f),0.233f,0.06f,
                   up(-0.13f)+dir*0.13f,7);
        }
        for(int i=0;i<8;i++) {
            float angle=i*2.399963f+random.range(-0.26f,0.26f);
            vec3 dir=direction(angle);
            float v=float(i)/7;
            vec3 start=trunkLine(saturate(v*0.452f+0.571f));
            vec3 joint=start+dir*random.range(1.07f,1.87f)*(1.24f-v*0.75f)+up(0.61f+2.65f*v);
            vec3 end=joint+dir*(1.47f-0.91f*v)+up(random.range(0.35f,1.2f));
            branch(start,joint,0.245f,0.135f,random.direction()*0.24f,9);
            auto crown=branch(joint,end,0.151f,0.073f,random.direction()*0.22f,8);
            for(int j=0;j<4;j++) {
                vec3 fork=crown(0.33f*j);
                vec3 d=direction(angle+random.range(-1.38f,1.38f));
                float lift=random.range(0.4f,1.8f);
                vec3 tip=fork+d*random.range(0.42f,1.23f)+up(lift);
                branch(fork,tip,0.081f,0.027f,random.direction()*0.14f,6);
                for(int k=0;k<3;k++) {
                    float height=random.range(-0.31f,0.66f);
                    vec3 twig=tip+direction(angle+tau*k/3.f)*random.range(0.38f,0.95f)+up(height);
                    if(flowers || greens || detailed || k==0) branch(tip,twig,0.032f,0.005f,random.direction()*0.11f,4);
                    tuft(twig,{0.82f,0.44f,0.81f},detailed?26:10,detailed,v*0.118f-0.033f);
                }
            }
        }
        if(flowers || greens) sculpt(seed,detailed);
    }
};
void pine(Arbor& a,uint32_t seed,const flora::FoliageKit* kit=nullptr) {
    a.greens=kit;
    auto& r=a.random;
    vec3 top={0.6f,7.8f,0.16f};
    auto lower=a.branch(up(-0.44f),{0.4f,3.6f,0},0.43f,0.241f,{-0.34f,0,0.2f},11);
    auto upper=a.branch({0.4f,3.6f,0},top,0.245f,0.066f,{0.31f,0,-0.17f},9);
    for(int j=0;j<14;j++) {
        float v=float(j)/14;
        float height=glm::mix(1.9f,top.y,v);
        vec3 origin=height<3.6f?lower((height+0.44f)/4.04f):upper((height-3.6f)/4.2f);
        vec3 dir=direction(j*2.39996f);
        vec3 knot=origin+dir*((1.0f-v)*r.range(1.65f,2.68f)+0.44f)+up(0.76f);
        a.branch(origin,knot,0.156f-v*0.09f,0.048f,up(-0.27f),7);
        for(int k=0;k<4;k++) {
            float lift=r.range(0.03f,0.53f);
            vec3 tip=knot+glm::normalize(dir+direction(k*1.67f)*0.86f)*r.range(0.36f,1.28f)+up(lift);
            a.branch(knot,tip,0.052f,0.014f,up(-0.14f),5);
            a.tuft(tip,{1.03f,0.34f,0.86f},14,false,-0.11f);
        }
    }
    a.tuft(top,{1.12f,0.53f,1.17f},33,false,0.05f);
    if(kit) a.sculpt(seed,false);
}

void trees(World& w) {
    auto flowers=leaves(w,true), needles=leaves(w,false);
    std::unique_ptr<flora::BlossomKit> sakura;
    if(w.quality==Quality::Ultra) sakura=std::make_unique<flora::BlossomKit>(w);
    // Each sculpture owns its growth random streams and geometry. Register
    // the results in seed order to keep material and mesh IDs stable.
    runeal::detail::Workers workers(w.interactive?4:1);
    std::array<Arbor,3> pink{Arbor(w.seed+507,true),Arbor(w.seed+708,true),Arbor(w.seed+813,true)};
    workers.run(pink.size(),[&](size_t i) {
        pink[i].grow(w.seed,i==0,i<2?sakura.get():nullptr);
    });
    auto cherry=pink[0].install(w,flowers);
    auto small=pink[1].install(w,flowers);
    auto remote=pink[2].install(w,flowers);
    std::unique_ptr<flora::FoliageKit> broadleaf,evergreen;
    if(w.quality==Quality::Ultra) {
        broadleaf=std::make_unique<flora::FoliageKit>(w,false);
        evergreen=std::make_unique<flora::FoliageKit>(w,true);
    }
    std::array<Arbor,4> green{Arbor(w.seed+17,false),Arbor(w.seed+394,false),
                              Arbor(w.seed+917,false),Arbor(w.seed+931,false)};
    workers.run(green.size(),[&](size_t i) {
        if(i%2) pine(green[i],w.seed,i==1?evergreen.get():nullptr);
        else green[i].grow(w.seed,false,nullptr,i==0?broadleaf.get():nullptr);
    });
    auto maple=green[0].install(w,needles);
    auto cedar=green[1].install(w,needles);
    auto farMaple=green[2].install(w,needles);
    auto farPine=green[3].install(w,needles);
    auto plant=[&](const Tree& tree,vec2 q,float size,float angle,uint32_t rgb) {
        tree.add(w,w.shore->surface(q),size,angle,color(rgb));
    };
    plant(cherry,{-11.41f,3.74f},1.32f,2.32f,0xffc6d3);
    plant(cherry,{21.6f,-29.2f},1.04f,3.7f,0xffafcc);
    plant(cherry,{0.05f,-32.1f},0.84f,0.36f,0xffc6d9);
    plant(cherry,{-16.5f,-8.6f},0.87f,1.84f,0xf18cbd);
    plant(small,{17.0f,-41.6f},1.13f,4.21f,0xff95b9);
    plant(small,{-20.7f,6.f},1.38f,0.52f,0xf490b0);
    plant(small,{7.5f,-41.4f},0.88f,-0.88f,0xffccd3);
    plant(small,{24.5f,-35.2f},0.84f,-0.18f,0xff829e);
    plant(cedar,{25.54f,-32.5f},1.46f,1.92f,0x4b723e);
    plant(cedar,{2.2f,-35.4f},1.13f,2.11f,0x345f38);
    plant(cedar,{-2.2f,-30.3f},0.59f,-0.53f,0x486e3b);
    plant(cedar,{-15.75f,-3.5f},1.35f,0.35f,0x547139);
    plant(cedar,{27.f,-29.6f},0.69f,2.44f,0x3a6542);
    plant(cedar,{18.4f,-26.9f},0.59f,2.32f,0x466634);
    plant(maple,{27.4f,-37.7f},1.1f,0.58f,0x89a638);
    plant(maple,{-15.7f,1.76f},0.58f,3.33f,0x9fa537);
    plant(maple,{10.65f,19.17f},1.42f,2.08f,0x93b43b);

    Random r(w.seed+329);
    for(int i=0;i<156;i++) {
        vec2 q=r.rectangle({-68,-75},{68,33});
        vec3 p=w.shore->surface(q);
        if(p.y<0.56f || (q.x>-18 && q.x<31 && q.y>-46 && q.y<22)) continue;
        float size=r.range(0.49f,1.38f);
        float yaw=r.range(0,tau);
        if(i%9==0) remote.add(w,p,size,yaw,mixColor(0xcc5891,0xffc2d7,r.unit()));
        else if(i%4==0) farMaple.add(w,p,size,yaw,mixColor(0x648c2c,0x9cb238,r.unit()));
        else farPine.add(w,p,size,yaw,mixColor(0x284e32,0x527538,r.unit()));
    }
}

void rocks(World& w) {
    Random r(w.seed+83);
    std::array<Model,9> variants;
    for(auto& m:variants) {
        Geometry g;
        auto shape=[&](int slices,int rows,vec2 offset,float slant,float cap) {
        g.sphere(mat4(1),vec3(1),slices,rows);
        for(auto& v:g.mesh.vertices) {
            vec3 p=v.position;
            float u=w.noise.fbm(xz(p)*1.45f+p.y+offset,4);
            p*=1+u*0.36f;
            p.y=std::min(p.y,cap+0.09f*u)+p.x*slant;
            p.x+=p.y*slant*0.35f;
            v.position=p;
            float green=glm::smoothstep(0.32f,0.89f,p.y+0.66f*u);
            v.color=vec4(glm::mix(mixColor(0x383a42,0x737171,0.39f+u*0.5f),
                                 mixColor(0x394624,0x657734,0.68f+u),green),1);
            v.detail.x=glm::clamp(0.8f+p.y*0.58f,0.28f,1.f);
        }
        g.mesh.computeNormals();
        return w.scene.mesh(g.finish());
        };
        float slant=r.range(-0.45f,0.45f);
        float cap=r.range(0.52f,0.92f);
        vec2 offset=r.disk()*13.f;
        m={shape(11,7,offset,slant,cap),w.stone};
        m.farMesh=shape(6,4,offset,slant,cap);
        m.minPixelRadius=1.45f;
    }
    auto add=[&](vec2 q,float size) {
        vec3 p=w.shore->surface(q);
        float yaw=r.range(0,tau);
        auto m=variants[r.integer(0,int(variants.size()-1))];
        m.lodDistance=std::max(6.f,size*38.f);
        if(size<0.49f) {m.reflected=false;m.castsShadow=false;m.maxDistance=64;}
        if(size<0.23f) m.maxDistance=29;
        if(w.quality==Quality::Draft && size<0.44f) m.maxDistance=12.f;
        auto h=r.range(0.45f,1.13f);
        float b=r.range(0.57f,1.24f);
        m.tint=vec4(vec3(r.range(0.66f,1.47f)),1);
        w.scene.add(m,place(p-up(size*0.10f),vec3(1,h,b)*size,yaw));
    };
    for(int i=0;i<10700;i++) {
        vec2 q=r.rectangle({-40,-54},{44,24});
        float h=w.shore->at(q);
        if(w.trail(q)<1.62f || glm::length(q-towerCenter)<7.16f || h< -1.4f) continue;
        if(h>0.81f && (h<2.62f || i%7)) continue;
        float scale=r.range(0.17f,1.02f);
        if(h>2.62f) scale*=1.45f;
        add(q,scale);
        for(int j=0;j<3;j++) {
            auto offset=r.disk();
            float radius=r.range(0.08f,0.47f);
            add(q+offset*scale*1.64f,radius);
        }
    }
    for(auto p:std::vector<vec3>{{-2.6f,9.3f,0.78f},{1.5f,10.1f,0.68f},{-3.7f,5.14f,1.25f},
            {18.3f,-22.87f,1.82f},{22.72f,-24.3f,2.07f},{7.45f,-22.7f,1.06f},{-2.7f,-26.8f,1.05f}})
        add(vec2(p),p.z);
}
} // namespace
void World::vegetation() {
    if(quality==Quality::Ultra) flora::forest(*this);
    else distantForest(*this);
    if(quality==Quality::Ultra) riverStones();
    else rocks(*this);
    trees(*this);
}
} // namespace valley
