#include "botany.hpp"
#include "shore.hpp"
#include "workers.hpp"

#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>

namespace valley {
namespace {
constexpr float tau=glm::two_pi<float>();
vec3 up(float y) {return {0,y,0};}
vec3 direction(float angle) {return {std::cos(angle),0,std::sin(angle)};}

// Mirror the intersection of half spaces about the origin. The supporting
// plane with the greatest reciprocal distance wins, with a small fillet
// from the neighbouring plane where their distances are nearly equal.
float roundMax(float a,float b,float w) {
    float h=std::max(w-std::abs(a-b),0.f);
    return std::max(a,b)+(0.25f/w)*h*h;
}

struct Outcrop {
    std::vector<vec3> planes;
    Noise noise;
    vec3 bedding,seam,shear,tint;
    float bevel,scale,lichen,offset;

    explicit Outcrop(uint32_t seed):noise(seed) {
        Random r(seed);
        int cuts=r.integer(4,9);
        float yaw=r.range(0,tau);
        float slant=r.range(-0.37f,0.37f);
        bedding=glm::normalize(up(1)+direction(yaw)*slant);
        shear=direction(yaw+0.82f)*r.range(-0.21f,0.21f);
        seam=glm::normalize(direction(yaw+1.81f)+up(r.range(-0.53f,0.38f)));
        bevel=r.range(0.036f,0.17f);
        scale=r.range(0.066f,0.115f);
        lichen=r.range(-0.18f,0.23f);
        offset=r.range(-0.45f,0.45f);
        tint=mixColor(0x555457,0x817465,r.unit());
        planes.push_back(bedding/r.range(0.51f,0.91f));
        planes.push_back(-bedding*1.45f);
        for(int i=0;i<cuts;i++) {
            float a=yaw+(i+r.range(-0.23f,0.23f))*tau/cuts;
            auto d=direction(a);
            auto n=glm::normalize(d+up(r.range(-0.47f,0.29f)));
            planes.push_back(n/r.range(0.68f,1.06f));
            auto secondary=glm::normalize(direction(a+0.39f)+bedding*r.range(0.38f,1.73f));
            planes.push_back(secondary/r.range(0.69f,1.13f));
        }
    }

    void shape(Vertex& v,int detail) const {
        vec3 d=v.position;
        float denom=0.84f;
        for(vec3 plane:planes) denom=roundMax(denom,glm::dot(plane,d),bevel);
        vec3 p=d/denom;
        float flood=noise.fbm(p*1.746f,detail,0.54f);
        float stratification=glm::dot(p,bedding)+0.057f*noise.volume(p*2.1f);
        vec3 fissurePoint=p+0.11f*flood;
        float crossJoint=glm::dot(fissurePoint,seam)+offset;
        float cleft=1-glm::smoothstep(0.0f,0.051f,std::abs(crossJoint));
        float split=0.33f+0.67f*glm::smoothstep(0.21f,0.64f,p.y-0.71f*flood);
        float beddingGap=1-glm::smoothstep(0.009f,0.052f,std::abs(stratification-0.13f));
        float plate=noise.volume(p*1.3f+bedding*(stratification*9.1f));
        float groove=cleft*split+0.51f*beddingGap*glm::smoothstep(-0.57f,0.42f,plate+flood);
        float quartz=1-glm::smoothstep(0.0f,0.013f,std::abs(stratification+0.19f+0.049f*plate));
        float dips=noise.fbm(p*9.3f,detail/2);
        p*=1+scale*(flood*1.86f+plate*0.43f-0.78f*groove+0.233f*dips);
        p+=p.y*shear;
        vec3 c=tint*std::max(0.16f,0.95f+0.69f*flood+0.53f*plate+0.51f*dips-0.62f*groove);
        c=glm::mix(c,vec3(0.385f,0.342f,0.297f),quartz*0.6f);
        v.position=p;
        v.detail.x=std::clamp((0.86f+p.y*0.58f)*(1-0.44f*groove),0.37f,1.f);
        v.color=vec4(c,1);
    }

    // The moss mask and the cushions share the same 3D growth field. This
    // anchors the fine geometry even when the rock is scaled or rotated.
    float growth(const Vertex& v) const {
        vec3 p=v.position;
        auto& n=v.normal;
        float wet=noise.fbm(p*3.17f+vec3(3.1f,1.3f,4.7f),4,0.59f);
        float shade=noise.fbm(p*1.19f+39.1f,3);
        float cover=0.55f*n.y+0.39f*p.y+wet*1.01f+shade+lichen;
        return glm::smoothstep(0.473f,0.84f,cover);
    }
    Mesh build(const Mesh& geode,int detail,Geometry* cushion=nullptr) const {
        auto rock=geode;
        for(auto& v:rock.vertices) shape(v,detail);
        rock.computeNormals();
        Random random(9863);
        for(auto& v:rock.vertices) {
            float coverage=growth(v);
            vec3 p=v.position;
            vec3 green=mixColor(0x273719,0x71803d,saturate(0.44f+noise.volume(p*4.6f)+0.16f*v.normal.y));
            float bulge=0.013f*coverage;
            vec3 normal=v.normal;
            v.position+=normal*bulge;
            v.color=glm::mix(v.color,vec4(green,1),coverage*0.94f);
            if(!cushion || coverage<0.63f || random.unit()>0.245f*coverage) continue;
            vec3 tangent=glm::normalize(glm::cross(normal,std::abs(normal.y)>0.8f?vec3(0,0,1):up(1)));
            vec3 bitangent=glm::cross(normal,tangent);
            float h=random.range(0.009f,0.033f);
            float yaw=random.range(0,tau);
            for(int stem=0;stem<9;stem++) {
                float t=yaw+2.39996f*stem;
                vec3 d=std::cos(t)*tangent+std::sin(t)*bitangent;
                vec3 s=glm::cross(normal,d)*random.range(0.0017f,0.0042f);
                float spread=std::sqrt(float(stem)/9.f);
                vec3 start=v.position+d*(0.017f*spread)-normal*0.0054f;
                vec3 tip=start+normal*h*(1.41f-0.71f*spread)+d*(0.012f*spread);
                vec3 n=glm::normalize(normal+0.42f*d);
                auto id=cushion->vertex({start-s,n,{},vec4(green*0.23f,1)});
                cushion->vertex({start+s,n,{},vec4(green*0.54f,1)});
                cushion->vertex({tip,n,{},vec4(green*vec3(1.55f,1.41f,0.87f),1)});
                cushion->triangle(id,id+1,id+2);
            }
        }
        rock.computeNormals();
        rock.validate();
        return rock;
    }
};

struct Boulder {
    Model outcrop,lichen,chip;
    void add(World& w,Random& random,vec2 q,float radius,vec2 proportions,float yaw,bool tufted=false) const {
        auto p=w.shore->surface(q)-up(0.115f*radius);
        auto t=place(p,vec3(1,proportions.x,proportions.y)*radius,yaw);
        auto m=radius<0.327f?chip:outcrop;
        m.lodDistance=std::max(8.f,radius*37.f);
        if(radius<0.12f) m.maxDistance=42;
        if(radius<0.04f) m.maxDistance=24;
        m.tint=vec4(vec3(random.range(0.57f,1.37f)),1);
        w.scene.add(m,t);
        if(tufted && radius>=0.327f && lichen.mesh) w.scene.add(lichen,t);
    }
};

} // namespace

void screeBanks(World& w,const Mesh& bank) {
    // Jointed basalt exposed by the lake. Flatter chips have settled at
    // the waterline, the larger blocks follow the strike of the outcrop.
    Random r(w.seed+18755);
    Geometry g;
    g.icosphere(mat4(1),vec3(1),4);
    auto sphere=g.finish();
    std::array<Model,15> group;
    for(auto& block:group) {
        Outcrop rock(r.next());
        block={w.scene.mesh(rock.build(sphere,4)),w.stone};
        block.minPixelRadius=0.79f;
        w.detail(block,Detail::Cliff);
    }
    Noise cracks(w.seed+4410);
    scatterSurface(bank,mat4(1),1.734f,w.seed+29,[&](const SurfaceSample& hit) {
        auto p=hit.point;
        if(p.y<-2.32f || p.y>9.f || glm::length(xz(p))>107.f) return;
        vec2 q=xz(p);
        float block=cracks.fbm(q*0.112f,4);
        float wave=1-glm::smoothstep(0.61f,2.47f,std::abs(p.y));
        float steep=1-glm::smoothstep(0.48f,0.918f,hit.normal.y);
        if(r.unit()>0.478f*wave+0.394f*steep+block*0.436f) return;
        float orientation=cracks.fbm(q*0.037f,4)*2.34f;
        float scale=0.247f+2.25f*sq(r.unit())*(0.49f+saturate(block)+0.64f*steep);
        if(p.y<0 && p.y<-1.524f*scale) return;
        auto model=group[r.integer(0,int(group.size()-1))];
        model.tint=vec4(glm::mix(vec3(0.41f,0.419f,0.43f),vec3(1.04f,1.013f,1.01f),r.unit()),1);
        auto size=vec3(scale,scale*r.range(0.459f,1.421f),scale*r.range(0.51f,1.24f));
        auto pose=place(p-up(0.193f*scale),size,orientation+r.range(-0.46f,0.47f));
        w.scene.add(model,pose);
    });
}

void World::riverStones() {
    std::array<Boulder,17> variants;
    Geometry g;
    auto geode=[&](int n) {
        g.icosphere(mat4(1),vec3(1),n);
        return g.finish();
    };
    auto coarse=geode(2),medium=geode(3),fine=geode(5),high=geode(6);
    struct Shapes {Mesh full,medium,coarse;Geometry lichen;};
    std::array<Shapes,17> shapes;
    runeal::detail::Workers(interactive?8:1).run(variants.size(),[&](size_t i) {
        Outcrop rock(seed+13+unsigned(i)*317);
        bool large=i<9;
        shapes[i].full=rock.build(large?high:fine,large?6:5,&shapes[i].lichen);
        shapes[i].medium=rock.build(medium,3);
        shapes[i].coarse=rock.build(coarse,3);
    });
    for(unsigned i=0;i<variants.size();i++) {
        auto& s=shapes[i];
        auto& b=variants[i];
        b.outcrop={scene.mesh(std::move(s.full)),stone};
        b.outcrop.farMesh=scene.mesh(std::move(s.medium));
        b.outcrop.minPixelRadius=1.1f;
        b.chip={b.outcrop.farMesh,stone};
        b.chip.farMesh=scene.mesh(std::move(s.coarse));
        b.chip.minPixelRadius=0.9f;
        detail(b.outcrop,Detail::Rock);
        detail(b.chip,Detail::Pebble);
        if(!s.lichen.mesh.indices.empty()) {
            b.lichen=model(s.lichen,moss);
            b.lichen.maxDistance=25;
            detail(b.lichen,Detail::Moss);
        }
    }
    Random r(seed+83);
    auto add=[&](vec2 q,float size) {
        float yaw=r.range(0,tau);
        auto& b=variants[r.integer(0,int(variants.size()-1))];
        vec2 ratios{r.range(0.48f,1.14f),r.range(0.61f,1.29f)};
        bool near=q.y>-8 && q.x>-20 && q.x<13;
        b.add(*this,r,q,size,ratios,yaw,near);
    };
    for(int i=0;i<10700;i++) {
        vec2 q=r.rectangle({-40,-54},{44,24});
        float h=shore->at(q);
        if(trail(q)<1.62f || glm::length(q-towerCenter)<7.16f || h< -1.47f) continue;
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
    for(auto p:std::array<vec3,7>{{{-2.6f,9.3f,0.78f},{1.5f,10.1f,0.68f},{-3.7f,5.14f,1.25f},
            {18.3f,-22.87f,1.82f},{22.72f,-24.3f,2.07f},{7.45f,-22.7f,1.06f},{-2.7f,-26.8f,1.05f}}})
        add(vec2(p),p.z);
    // Shingle collects near the wave limit. Keep the bed visible through
    // the shallows in gaps between rocks, including behind the bridge.
    Random scatter(seed+576);
    for(int i=0;i<12700;i++) {
        auto q=scatter.rectangle({-13.8f,-8},{9,15});
        float level=shore->at(q);
        if(level< -2.1f || level>0.39f || noise(q*0.48f)<-0.27f) continue;
        for(int j=0;j<6;j++) {
            vec2 at=q+scatter.disk()*0.385f;
            float size=0.019f+0.121f*sq(scatter.unit());
            float yaw=scatter.range(0,tau);
            vec2 ratios{scatter.range(0.31f,0.81f),scatter.range(0.55f,1.37f)};
            auto& b=variants[scatter.integer(0,int(variants.size()-1))];
            b.add(*this,scatter,at,size,ratios,yaw);
        }
    }
    std::vector<Instance> stones;
    std::vector<PointLight> lights;
    scene.gather(stones,lights);
    std::erase_if(stones,[&](const auto& item) {
        return item.model.material!=stone || glm::length(vec3(item.world[0]))<0.077f;
    });
    shoreRocks=std::make_unique<TriangleIndex>(scene,stones);
}

bool World::obstructed(vec2 center,float height,float spread) const {
    if(!shoreRocks) return false;
    auto blocked=[&](vec2 q) {
        return shoreRocks->blocked(xyz(q,height+3.47f),{0,-1,0},3.46f);
    };
    if(blocked(center)) return true;
    if(spread<=0) return false;
    return blocked(center+vec2(spread,0)) || blocked(center-vec2(spread,0)) ||
           blocked(center+vec2(0,spread)) || blocked(center-vec2(0,spread));
}


namespace {
struct Paving {
    World& w;
    Geometry slabs,litter;
    Random r;
    std::vector<vec2> sites;

    explicit Paving(World& world):w(world),r(world.seed+901) {}

    void distribute(vec2 lo,vec2 hi,int attempts) {
        // Poisson disk centres include a fringe of phantom stones so the
        // outer contour is irregular without leaving long quarry splinters.
        for(int i=0;i<attempts;i++) {
            vec2 p=r.rectangle(lo,hi);
            if(w.trail(p)>2.14f) continue;
            float radius=r.range(0.409f,0.73f);
            if(std::any_of(sites.begin(),sites.end(),[&](auto c) {
                return glm::dot(c-p,c-p)<radius*radius;
            })) continue;
            sites.push_back(p);
        }
    }

    std::vector<vec2> outline(vec2 p,float gap) const {
        std::vector<vec2> polygon{{-1,-1},{1,-1},{1,1},{-1,1}},clipped;
        for(vec2 other:sites) {
            vec2 d=other-p;
            float distance=glm::length(d);
            if(distance>2.2f || distance<0.001f) continue;
            d/=distance;
            float bound=distance*0.5f-gap;
            clipped.clear();
            for(unsigned i=0;i<polygon.size();i++) {
                auto a=polygon[i],b=polygon[(i+1)%polygon.size()];
                float t=glm::dot(a,d)-bound,s=glm::dot(b,d)-bound;
                if(t<=0) clipped.push_back(a);
                if((s>0)!=(t>0)) clipped.push_back(glm::mix(a,b,t/(t-s)));
            }
            polygon.swap(clipped);
        }
        std::vector<vec2> knots;
        for(unsigned i=0;i<polygon.size();i++) {
            auto j=(i+polygon.size()-1)%polygon.size(),k=(i+1)%polygon.size();
            vec2 a=polygon[j],b=polygon[i],c=polygon[k];
            float distance=std::min(glm::length(b-a),glm::length(b-c));
            if(distance<0.0001f) continue;
            float fillet=std::min(0.049f,distance*0.365f);
            auto before=b+fillet*glm::normalize(a-b),after=b+fillet*glm::normalize(c-b);
            knots.push_back(before);
            knots.push_back((before+2.f*b+after)*0.25f);
            knots.push_back(after);
            int steps=int(glm::length(c-b)/0.068f)+1;
            float margin=std::min(0.049f,glm::length(c-b)*0.365f);
            for(int j=1;j<steps;j++) {
                vec2 v=glm::mix(b+margin*glm::normalize(c-b),c+margin*glm::normalize(b-c),float(j)/steps);
                knots.push_back(v);
            }
        }
        return knots;
    }

    void build(vec2 p) {
        float path=w.trail(p);
        if(path>1.07f+w.noise(p*0.71f)*0.245f || (p.y<bridgeStart.y && p.y>bridgeEnd.y)
           || glm::length(p-towerCenter)<5.52f) return;
        float gap=r.range(0.0038f,0.0138f);
        auto knots=outline(p,gap);
        if(knots.size()<3) return;
        float rise=r.range(0.025f,0.06f);
        float height=w.shore->at(p)+rise;
        auto n=w.shore->normal(p);
        vec2 slope=-xz(n)/std::max(n.y,0.62f)+r.disk()*0.027f;
        vec3 c=mixColor(0x514e4d,0x998777,r.unit());
        c*=glm::mix(vec3(0.91f,0.97f,1.12f),vec3(1.09f,1.01f,0.92f),r.unit());
        auto point=[&](vec2 q,float y,float edge) {
            float mottle=w.noise.fbm(q*7.93f,3);
            float wear=w.noise(q*17.6f);
            float baseHeight=height+glm::dot(q-p,slope);
            float support=w.shore->at(q)+rise;
            float top=glm::mix(baseHeight,support,glm::smoothstep(0.022f,0.135f,std::abs(baseHeight-support)));
            float level=top+y+mottle*0.006f+0.004f*edge*wear;
            vec3 colour=c*(1+0.41f*mottle+0.17f*wear-0.41f*edge);
            float lichen=glm::smoothstep(0.157f,0.61f,mottle+0.39f*edge+0.21f*(path-1));
            colour=glm::mix(colour,color(0x505827),lichen*0.62f);
            return slabs.vertex({xyz(q,level),n,q,vec4(colour,1),{1-0.48f*edge,0}});
        };
        auto middle=point(p,0,0);
        unsigned ring=unsigned(knots.size());
        // The rolled arris meets the irregular earth slightly below grade.
        for(auto profile:std::array<vec3,8>{{{0.32f,0,0},{0.61f,0,0},{0.822f,0,0.041f},
                    {0.923f,-0.001f,0.079f},{0.963f,-0.004f,0.115f},
                    {0.991f,-0.012f,0.24f},{1.f,-0.029f,0.63f},{0.956f,-0.172f,1}}}) {
            auto start=uint32_t(slabs.mesh.vertices.size());
            for(auto local:knots) {
                float chisel=glm::smoothstep(0.12f,0.89f,w.noise((p+local)*21.5f)+0.28f);
                point(p+local*(profile.x*(1-0.04f*chisel)),profile.y,profile.z);
            }
            for(unsigned i=0;i<ring;i++) {
                auto a=start+i,b=start+((i+1)%ring);
                if(start==middle+1) slabs.triangle(middle,b,a);
                else slabs.quad(a-ring,b-ring,b,a);
            }
        }
        // Land on actual triangles, using their winding for the petal frame.
        size_t triangleCount=ring*(1+2*4);
        float cover=w.noise.fbm(p*0.519f+4.31f,4);
        float density=std::max(0.0f,0.31f+cover)*glm::smoothstep(-0.91f,0.25f,w.noise(p*1.41f));
        int count=int(r.range(4,35)*density);
        size_t base=slabs.mesh.indices.size()-size_t(ring)*15*3;
        for(int i=0;i<count;i++) {
            size_t k=base+3*r.integer(0,int(triangleCount)-1);
            auto coord=[&](int j) {return slabs.mesh.vertices[slabs.mesh.indices[k+j]].position;};
            vec3 a=coord(0),b=coord(1),d=coord(2);
            auto normal=glm::cross(b-a,d-a);
            if(normal.y<1.e-7f) continue;
            normal=glm::normalize(normal);
            float u=r.unit(),v=r.unit();
            if(u+v>1) {u=1-u;v=1-v;}
            vec3 center=a+(b-a)*u+(d-a)*v;
            float length=r.range(0.014f,0.032f);
            float tilt=r.range(0,tau);
            flora::fallen(litter,center,normal,tilt,length,mixColor(0xe18899,0xffdfe3,r.unit()));
        }
    }
};
} // namespace

void World::gardenPath() {
    Paving cobbles(*this);
    cobbles.distribute({-13,-6},{5,21},12400);
    cobbles.distribute({1,-36},{14,-22},4400);
    for(auto p:cobbles.sites) cobbles.build(p);
    cobbles.slabs.mesh.computeNormals();
    add(cobbles.slabs,granite);
    Material sakura;
    sakura.surface=Surface::Blossom;
    sakura.roughness=0.73f;
    add(cobbles.litter,scene.material(sakura));
}
} // namespace valley

