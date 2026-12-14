#include "groundcover.hpp"
#include "shore.hpp"

namespace valley::flora::garden {

void Blade::grow(Geometry& g,int steps,float ribbonWidth) const {
    vec3 side=glm::cross(direction,up(1));
    unsigned columns=ribbonWidth>0?2:3;
    for(int j=0;j<=steps;j++) {
        float t=float(j)/steps;
        float angleAt=angle+bend*t;
        vec3 front=up(std::sin(angleAt))-direction*std::cos(angleAt);
        vec3 edge=side*std::cos(t*twist)+front*std::sin(t*twist);
        vec3 n=front*std::cos(t*twist)-side*std::sin(t*twist);
        float w=0.5f*width*(0.014f+0.979f*(1-t*t)*(0.68f+0.398f*std::sin(2.8f*t)));
        if(ribbonWidth>0) w*=ribbonWidth;
        vec3 center=point(t);
        float maturity=glm::smoothstep(0.03f,0.67f,t);
        vec3 base=glm::mix(vec3(0.236f,0.314f,0.199f),vec3(1),maturity);
        base=glm::mix(base,vec3(1.67f,1.39f,0.93f),sq(t)*t);
        float wind=length*0.195f*sq(t);
        for(unsigned i=0;i<columns;i++) {
            float x=(2.f*i)/(columns-1)-1.f;
            vec3 p=center+edge*(x*w)+n*(w*(0.22f*x*x-0.133f));
            vec3 lighting=glm::normalize(n-edge*(0.46f*x)+up(0.119f));
            vec3 tone=base*tint*(ribbonWidth==1.f?1.015f:x==0?0.885f:(x>0?1.1f:1.18f));
            auto idx=g.vertex({p,lighting,{x*0.5f+0.5f,t},vec4(tone,1),{0.41f+0.59f*maturity,wind}});
            if(i && j) g.quad(idx-columns-1,idx-columns,idx,idx-1);
        }
    }
}

void Specimen::add(World& w,Geometry& g,MaterialId material,float maxDistance) {
    if(g.mesh.indices.empty()) return;
    auto model=w.model(g,material);
    model.minPixelRadius=0.62f;
    model.maxDistance=maxDistance;
    parts.push_back(model);
}
void Specimen::plant(World& w,const mat4& t,vec3 dye) const {
    for(auto part:parts) {
        part.tint*=vec4(dye,1);
        w.scene.add(part,t);
    }
}

namespace {
enum class Habit { Fine, Long, Sedge, LilyTurf, Straw };

Specimen tuft(World& w,MaterialId mat,uint32_t seed,Habit habit) {
    Geometry g,proxy,ribbons;
    Random r(seed);
    bool tall=habit==Habit::Sedge;
    bool fine=habit==Habit::Fine;
    bool dry=habit==Habit::Straw;
    bool fountain=habit==Habit::LilyTurf;
    float thickness=tall?0.016f:fountain?0.019f:fine?0.0046f:0.0075f;
    float length=tall?0.724f:fountain?0.39f:fine?0.195f:0.344f;
    float spread=fountain?0.077f:tall?0.15f:0.176f;
    int stems=fountain?54:tall?79:fine?111:94;
    vec3 A=mixColor(0x22401f,0x42642d,r.unit());
    vec3 B=mixColor(0x618529,0x9baf4c,r.unit());
    if(tall || fountain) {
        A=mixColor(0x122e22,0x184427,r.unit());
        B=mixColor(0x457033,0x769d4b,r.unit());
    }
    float mainYaw=r.range(0,tau);
    for(int i=0;i<stems;i++) {
        auto disk=r.disk();
        float fraction=glm::length(disk);
        vec3 root=xyz(disk*spread,-0.024f);
        vec3 group=ray(i*goldenAngle+mainYaw);
        vec3 out=glm::normalize(group*0.61f+xyz(disk,0)*(fountain?1.5f:0.81f)+ray(mainYaw)*0.29f);
        float pigment=r.unit();
        auto c=glm::mix(A,B,pigment);
        float height=length*r.range(0.71f,1.34f)*(1-0.31f*sq(fraction));
        float angle=r.range(-0.28f,0.34f)+0.35f*fraction;
        float bend=r.range(0.2f,1.36f)+sq(fraction)*0.93f;
        float width=thickness*r.range(0.68f,1.43f);
        float twist=r.range(-1.51f,1.52f);
        if(tall) {
            angle*=0.43f;
            bend*=r.range(0.27f,0.97f);
            twist*=0.69f;
        }
        if(fountain) {
            angle*=0.79f;
            bend=0.43f+sq(fraction)*2.1f;
        }
        if(dry || (i%14==0 && !tall)) {
            c=mixColor(0x76532b,0xe1bd6e,pigment);
            angle+=0.36f;
            bend*=1.14f;
        }
        Blade b{root,out,c,height,width,angle,bend,twist};
        b.grow(g,tall?11:fountain?12:7);
        // In the middle distance the bend is still visible but the
        // ridge down the centre is subpixel. Retain every stem and root.
        if(w.interactive) b.grow(ribbons,tall || fountain?6:5,1.f);
        if(i%3==0) b.grow(proxy,3,1.73f);
    }
    Specimen group;
    group.add(w,g,mat,tall?97:75);
    auto& m=group.parts.back();
    m.farMesh=w.scene.mesh(proxy.finish());
    m.lodDistance=tall?29.f:15.f;
    if(w.interactive) w.scene.setRasterLods(m.mesh,{{202,w.scene.mesh(ribbons.finish())}});
    w.detail(m,Detail::Grass);
    return group;
}

Specimen panicles(World& w,uint32_t seed) {
    Random r(seed);
    Geometry g;
    for(int stem=0;stem<12;stem++) {
        vec3 root=xyz(r.disk()*0.205f,-0.029f);
        vec3 out=ray(stem*goldenAngle);
        float h=r.range(0.291f,0.592f);
        vec3 straw=mixColor(0x6e7e32,0xc69c52,r.unit());
        Blade culm{root,out,straw,h,0.0029f,r.range(-0.26f,0.38f),r.range(0.22f,0.66f),0};
        std::vector<vec4> stalk;
        for(int i=0;i<=7;i++) stalk.emplace_back(culm.point(i/7.f),glm::mix(0.00127f,0.00051f,i/7.f));
        size_t start=g.mesh.vertices.size();
        g.tube(stalk,straw,5);
        for(int i=0;i<24;i++) {
            float t=float(i)/24;
            float f=0.76f+0.23f*t;
            auto p=culm.point(f),stemDir=glm::normalize(culm.point(f+0.04f)-p);
            vec3 a=axis(stemDir);
            float turn=i*goldenAngle+stem;
            vec3 d=std::cos(turn)*a+std::sin(turn)*glm::cross(stemDir,a);
            vec3 s=glm::cross(d,stemDir);
            vec3 bud=p+stemDir*0.0094f+d*((1-t*0.76f)*0.0097f);
            vec3 tip=bud+stemDir*0.0136f+d*0.004f;
            vec3 glume=mixColor(0xb78e42,0xffecaf,r.unit());
            auto k=g.vertex({p,d,{},vec4(straw,1)});
            g.vertex({bud+s*0.0019f,d,{},vec4(glume,1)});
            g.vertex({tip,d,{},vec4(glume,1)});
            g.vertex({bud-s*0.0019f,d,{},vec4(glume,1)});
            g.vertex({bud+d*0.0013f,d,{},vec4(glume*0.8f,1)});
            for(int j=0;j<4;j++) g.triangle(k+j,k+(j+1)%4,k+4);
            g.vertex({tip-s*0.0003f,d,{},vec4(glume,1)});
            g.vertex({tip+stemDir*0.018f+d*0.0021f,d,{},vec4(glume,1)});
            g.triangle(k+2,k+5,k+6);
        }
        for(size_t i=start;i<g.mesh.vertices.size();i++) {
            auto& v=g.mesh.vertices[i];
            v.detail.y=0.211f*h*sq(saturate(v.position.y/h));
        }
    }
    Specimen spike;
    spike.add(w,g,w.grass,47.f);
    w.detail(spike.parts.back(),Detail::Herb);
    return spike;
}


Specimen fern(World& w,MaterialId wax,uint32_t seed) {
    Random r(seed);
    Geometry g,proxy;
    int sprays=r.integer(9,16);
    for(int i=0;i<sprays;i++) {
        auto s=g.mesh.vertices.size(),low=proxy.mesh.vertices.size();
        float fraction=float(i)/sprays;
        vec3 dir=ray(i*goldenAngle+r.range(-0.29f,0.29f));
        vec3 side=glm::cross(dir,up(1));
        vec3 base=dir*r.range(0.013f,0.063f)-up(0.037f);
        vec3 color=mixColor(0x28511a,0x8baa3e,0.78f-0.49f*fraction+r.range(-0.21f,0.21f));
        float length=r.range(0.49f,0.74f)*(0.86f+0.24f*fraction);
        Blade arch{base,dir,color,length,0.006f,0.044f+0.52f*fraction,
                   r.range(1.23f,1.94f)+0.42f*fraction,r.range(-0.32f,0.32f)};
        std::vector<vec4> spine;
        for(int k=0;k<=24;k++) spine.emplace_back(arch.point(k/24.f),0.00319f-0.0027f*k/24.f);
        g.tube(spine,color*vec3(1.61f,1.21f,0.92f),6);
        if(w.interactive) {
            std::vector<vec4> reduced;
            for(size_t k=0;k<spine.size();k+=2) reduced.push_back(spine[k]);
            proxy.tube(reduced,color*vec3(1.61f,1.21f,0.92f),3);
        }
        int pairs=r.integer(15,21);
        for(int j=0;j<pairs;j++) for(float sign:{-1.f,1.f}) {
            float order=(j+(sign>0?0.23f:0.03f))/pairs;
            float t=0.214f+0.78f*order;
            vec3 p=arch.point(t);
            vec3 d=glm::normalize(arch.point(t+0.005f)-p);
            vec3 n=glm::cross(side,d);
            float twist=arch.twist*t+0.095f*std::sin(19*t);
            vec3 rotated=std::cos(twist)*side+std::sin(twist)*n;
            n=glm::cross(rotated,d);
            vec3 a=glm::normalize(rotated*sign+d*(0.34f+order*order)+n*r.range(0.07f,0.32f));
            vec3 across=glm::cross(a,n);
            float span=length*(0.114f+0.034f*std::sin(pi*order)-0.098f*sq(order))*r.range(0.76f,1.21f);
            float width=std::min(0.226f*span,length*0.506f/pairs);
            vec3 tone=color*r.range(0.77f,1.32f);
            // Pinnae have shallow marginal lobes that tighten at the tip.
            constexpr int steps=14;
            for(int j=0;j<=steps;j++) {
                float u=float(j)/steps;
                float half=width*(1-u*u)*(0.53f+0.46f*std::sin(pi*std::pow(u,0.61f)))+0.00011f;
                vec3 q=p+a*(span*u)+d*(0.182f*span*u*u)-n*(0.291f*span*sq(u));
                for(int k=-1;k<=1;k++) {
                    float offset=k*half*(j%2?1.f:0.61f);
                    vec3 point=q+across*offset-n*(std::abs(offset)*0.261f);
                    vec3 lit=glm::normalize(n+a*(0.59f*u)+across*(0.36f*k));
                    vec3 dye=tone*(k==0?1.24f:1.f)*(0.69f+0.59f*u);
                    auto id=g.vertex({point,lit,{k*0.5f+0.5f,u},vec4(dye,1)});
                    if(j && k>-1) g.quad(id-4,id-3,id,id-1);
                    if(w.interactive && k && (j==0 || j==3 || j==7 || j==11 || j==steps)) {
                        auto leaf=g.mesh.vertices[id];
                        leaf.position=glm::mix(q,leaf.position,0.875f);
                        auto n=proxy.vertex(leaf);
                        if(j && k==1) proxy.quad(n-3,n-2,n,n-1);
                    }
                }
            }
        }
        auto animate=[&](Geometry& mesh,size_t start) {
            for(auto& v:std::span(mesh.mesh.vertices).subspan(start)) {
                float reach=glm::length(v.position-base)/length;
                v.detail={0.42f+0.58f*saturate(reach*1.63f),sq(reach)*0.097f};
            }
        };
        animate(g,s);
        animate(proxy,low);
    }
    for(int j=0;j<3;j++) {
        vec3 d=ray(j*goldenAngle);
        float height=r.range(0.26f,0.51f);
        float radius=r.range(0.017f,0.031f);
        auto start=d*0.016f-up(0.036f);
        vec3 tip=start+up(height)+d*(radius+0.017f);
        std::vector<vec4> shoot{{start,0.0047f},{glm::mix(start,tip,0.53f)-d*radius,0.0036f}};
        for(int i=0;i<=28;i++) {
            float t=float(i)/28;
            shoot.emplace_back(tip+(up(std::sin(t*tau*1.44f))-d*std::cos(t*tau*1.44f))*radius*(1-t*0.88f),
                               0.0034f+t*0.0009f);
        }
        auto dye=mixColor(0x7a6331,0xaab64c,r.unit());
        g.tube(shoot,dye,8);
        if(w.interactive) proxy.tube(shoot,dye,3);
    }
    Specimen plant;
    plant.add(w,g,wax,66.f);
    if(w.interactive) plant.parts.back().farMesh=w.scene.mesh(proxy.finish());
    w.detail(plant.parts.back(),Detail::Herb);
    return plant;
}

Specimen clover(World& w,MaterialId wax,uint32_t seed) {
    Geometry g,proxy;
    Random r(seed);
    for(int k=0;k<33;k++) {
        auto base=xyz(r.disk()*0.194f,-0.027f);
        auto height=r.range(0.063f,0.159f);
        auto top=base+up(height)+xyz(r.disk()*0.037f,0);
        auto n=glm::normalize(up(1)+xyz(r.disk()*1.21f,0));
        auto a=axis(n),b=glm::cross(n,a);
        vec3 hue=mixColor(0x215427,0x70a642,r.unit());
        g.cylinder(base,top,0.00089f,0.00053f,hue,4);
        if(w.interactive) proxy.cylinder(base,top,0.00089f,0.00053f,hue,3,false);
        float size=r.range(0.016f,0.039f);
        float tilt=r.range(0,tau);
        for(int leaf=0;leaf<3;leaf++) {
            float angle=tilt+leaf*tau/3;
            auto d=a*std::cos(angle)+b*std::sin(angle);
            auto s=glm::cross(d,n);
            float pitch=r.range(-0.31f,0.39f);
            for(int j=0;j<=8;j++) for(int i=0;i<=6;i++) {
                float u=i/6.f,t=j/8.f;
                float x=u*2-1;
                float half=0.49f*std::sqrt(std::max(0.0001f,std::sin(pi*t*0.81f)));
                float y=t*(1-0.126f*sq(t)*std::abs(2*x*x-0.66f));
                float flap=0.133f*std::abs(x)*t;
                float arch=flap+pitch*t+0.146f*std::sin(pi*t);
                vec3 p=top+size*(d*y+s*(x*half)+n*arch);
                float chevron=1-glm::smoothstep(0.016f,0.168f,std::abs(t+0.24f*std::abs(x)-0.65f));
                vec3 dye=glm::mix(hue,vec3(0.41f,0.58f,0.17f),chevron*0.423f);
                auto normal=glm::normalize(n-s*(x*0.51f)-d*(pitch+0.43f*std::cos(pi*t)));
                auto id=g.vertex({p,normal,{u,t},vec4(dye,1),{0.89f,0.007f}});
                if(i && j) g.quad(id-8,id-7,id,id-1);
                if(w.interactive && i%3==0 && j%2==0) {
                    auto n=proxy.vertex(g.mesh.vertices[id]);
                    if(i && j) proxy.quad(n-4,n-3,n,n-1);
                }
            }
        }
    }
    Specimen cluster;
    cluster.add(w,g,wax,37.f);
    if(w.interactive) cluster.parts.back().farMesh=w.scene.mesh(proxy.finish());
    w.detail(cluster.parts.back(),Detail::Herb);
    return cluster;
}


class Garden {
    World& w;
    Random random;
    Noise climate;
    std::array<std::vector<Specimen>,5> tufts;
    std::vector<Specimen> seeds,ferns,carpet;
    Flowers flower;
    MaterialId wax;
public:
    explicit Garden(World& world):w(world),random(w.seed+392),climate(w.seed+14966),flower(w) {
        Material leaf;
        leaf.surface=Surface::Foliage;
        leaf.roughness=0.548f;
        wax=w.scene.material(leaf);
        for(unsigned i=0;i<tufts.size();i++) {
            for(unsigned j=0;j<(i<2?9u:5u);j++)
                tufts[i].push_back(tuft(w,wax,random.next(),Habit(i)));
        }
        for(int i=0;i<6;i++) {
            ferns.push_back(fern(w,wax,random.next()));
            seeds.push_back(panicles(w,random.next()));
            carpet.push_back(clover(w,wax,random.next()));
        }
    }
    const Specimen& pick(const std::vector<Specimen>& specimens) {
        return specimens[random.integer(0,int(specimens.size())-1)];
    }

    bool clear(vec2 p) const {
        if(glm::length(p-towerCenter)<6.14f) return false;
        auto axis=glm::normalize(bridgeEnd-bridgeStart);
        return glm::dot(p-bridgeStart,axis)<-0.91f || glm::dot(p-bridgeEnd,axis)>1.05f ||
               std::abs(glm::dot(p-bridgeStart,vec2(-axis.y,axis.x)))>2.13f;
    }

    // Keep the foot of a patch flush with the ground while the growing
    // axis remains vertical, even on the bank below the lanterns.
    mat4 rooting(vec3 p,vec3 n,vec3 size) {
        auto m=place(p,size,random.range(0,tau));
        for(int j:{0,2})
            m[j].y=std::clamp(-glm::dot(n,vec3(m[j]))/n.y,-0.84f,0.84f);
        return m;
    }

    void cover(vec2 lo,vec2 hi,float count) {
        int attempts=int((hi.x-lo.x)*(hi.y-lo.y)*count);
        for(int i=0;i<attempts;i++) {
            vec2 q=random.rectangle(lo,hi);
            auto p=w.shore->surface(q);
            if(p.y< -0.37f || !clear(q)) continue;
            float path=w.trail(q);
            if(path<0.90f) continue;
            auto n=w.shore->normal(q);
            if(n.y<0.51f) continue;
            float slope=glm::smoothstep(0.59f,0.98f,n.y);
            float margin=glm::smoothstep(0.973f,1.476f,path+climate(q*2.51f)*0.194f);
            float patch=climate.fbm(q*0.84f,4,0.61f);
            float grove=climate.fbm(q*0.28f+13.52f,4);
            float moisture=climate.fbm(q*0.35f+3.41f,4);
            float water=glm::smoothstep(-0.42f,0.47f,p.y);
            float spread=glm::smoothstep(-0.75f,0.11f,patch);
            float density=(0.11f+0.89f*margin)*(0.21f+0.79f*spread)*glm::mix(0.17f,1.f,water);
            if(random.unit()>density || w.obstructed(q,p.y,0.061f)) continue;
            bool wetland=p.y<0.21f || (p.y<0.48f && moisture>0.06f);
            float shade=climate.fbm(q*0.41f-8.632f,3);
            bool bracken=grove<-0.27f && shade>0.05f && slope>0.43f;
            float width=random.range(0.83f,1.27f);
            float shadeMix=saturate(0.43f+shade+0.331f*moisture+random.range(-0.15f,0.15f));
            auto dye=glm::mix(vec3(1.14f,1.04f,0.74f),vec3(0.53f,0.79f,1.12f),shadeMix);
            float height=width*(0.43f+0.54f*margin+0.47f*patch+0.11f*shade);
            Habit family=Habit::Fine;
            if(wetland) {
                family=Habit::Sedge;
                height=width*(1.21f+0.61f*moisture-0.59f*water);
                // Only narrow stems emerge through deeper water.
                if(p.y<-0.06f) width*=0.58f;
            } else {
                if(moisture+random.range(-0.469f,0.41f)>0.154f) family=Habit::Long;
                if((grove>0.31f && patch>0.06f && random.unit()<0.41f) || (bracken && i%4==0))
                    family=Habit::LilyTurf;
                if(moisture<-0.21f && i%11==0) family=Habit::Straw;
                if(bracken) height*=0.81f;
                height*=0.621f+0.38f*slope;
            }
            auto transform=rooting(p,n,{width,std::max(0.239f,height),width});
            pick(tufts[int(family)]).plant(w,transform,dye);
            if(wetland) continue;
            if((bracken && i%4==0) || (grove<-0.07f && i%99==0 && path>1.52f)) {
                auto size=vec3(random.range(0.57f,1.17f));
                auto t=place(p,size,random.range(0,tau));
                pick(ferns).plant(w,t,dye);
            } else if(grove>0.085f && shade<0.11f && i%6==0) {
                pick(seeds).plant(w,transform,glm::mix(vec3(1),dye,0.36f));
            }
            if((i%5==0 && patch<0.11f) || (path<1.52f && margin>0.059f))
                pick(carpet).plant(w,rooting(p,n,vec3(width)),dye);
        }
    }

    void flowers(vec2 lo,vec2 hi,float intensity) {
        int attempts=int((hi.x-lo.x)*(hi.y-lo.y)*intensity);
        for(int i=0;i<attempts;i++) {
            vec2 q=random.rectangle(lo,hi);
            if(!clear(q)) continue;
            auto p=w.shore->surface(q);
            if(p.y<-0.17f || w.trail(q)<1.21f) continue;
            auto n=w.shore->normal(q);
            if(n.y<0.66f) continue;
            float stand=climate.fbm(q*0.59f+16.4f,4);
            if(stand<-0.099f || random.unit()>0.62f+stand) continue;
            bool wetland=p.y<0.294f;
            if(w.obstructed(q,p.y,0.162f)) continue;
            auto count=wetland?1:random.integer(1,3);
            for(int j=0;j<count;j++) {
                vec2 site=q+random.disk()*0.361f;
                auto root=w.shore->surface(site);
                vec3 surface=w.shore->normal(site);
                if(w.trail(site)<1.16f || surface.y<0.59f || root.y<-0.18f ||
                   w.obstructed(site,root.y,0.134f)) continue;
                float hue=climate.fbm(site*0.262f+31.13f,4);
                int choice=std::clamp(int(2.07f+4.73f*hue+random.range(-0.401f,0.398f)),0,3);
                auto& kind=wetland?flower.iris:flower.species[choice];
                if(!wetland && root.y<0.18f) continue;
                float scale=wetland?random.range(0.79f,1.32f):random.range(0.89f,1.58f);
                auto pose=rooting(root,surface,{scale,scale*random.range(0.883f,1.1f),scale});
                pick(kind).plant(w,pose);
            }
        }
    }
};
} // namespace

void reedBeds(World& w,const Mesh& bank) {
    Random r(w.seed+39218);
    Noise climate(w.seed+2047);
    std::array<Specimen,13> foliage;
    int kind=0;
    for(auto& patch:foliage) {
        patch=tuft(w,w.grass,r.next(),kind<6?Habit::Sedge:(kind<10?Habit::Long:Habit::Straw));
        for(auto& piece:patch.parts) piece.maxDistance=196.f;
        ++kind;
    }
    scatterSurface(bank,mat4(1),5.37f,w.seed+3278,[&](const SurfaceSample& point) {
        vec3 p=point.point;
        if(p.y<-0.501f || p.y>5.f || point.normal.y<0.54f || glm::length(xz(p))>92.f) return;
        auto q=xz(p);
        float moisture=climate.fbm(q*0.24f,3);
        float clump=climate.fbm(q*0.763f,4);
        float soil=0.537f+0.6f*moisture+0.413f*clump-0.073f*p.y;
        if(r.unit()>soil) return;
        bool reed=p.y<0.385f || (p.y<1.029f && moisture>0.16f);
        auto& plant=foliage[reed?r.integer(0,5):r.integer(6,12)];
        float size=r.range(0.78f,1.81f)*(1.f+0.453f*clump);
        auto t=place(p-up(0.03f),{1.531f*size,size,1.531f*size},r.range(0,tau));
        for(int i:{0,2})
            t[i].y=-glm::dot(point.normal,vec3(t[i]))/point.normal.y;
        plant.plant(w,t,glm::mix(vec3(0.72f,0.85f,1.16f),vec3(1.24f,1.08f,0.77f),saturate(soil)));
    });
}

void groundcover(World& w) {
    Garden earth(w);
    earth.cover({-18.3f,-8.11f},{13.32f,22.f},43.f);
    earth.cover({-6.4f,-44.6f},{29.98f,-19.f},29.f);
    earth.cover({-25.7f,-9.3f},{-18.3f,12.f},14.f);
    earth.flowers({-16,-7.3f},{12.56f,19.8f},2.439f);
    earth.flowers({-7.7f,-44.3f},{33.1f,-19.f},1.214f);
}
} // namespace valley::flora::garden

