#include "groundcover.hpp"

namespace valley::flora::garden {
namespace {
enum class Species { Anemone, Buttercup, Viola, Geranium };

struct FlowerBed {
    Geometry leaves,silk,pollen;
    Random r;
    explicit FlowerBed(uint32_t seed):r(seed) {}

    Specimen finish(World& w,MaterialId petals,MaterialId foliage) {
        Specimen part;
        for(auto* g:{&leaves,&silk,&pollen}) {
            for(auto& v:g->mesh.vertices) v.detail.y=0.214f*sq(std::max(v.position.y,0.f));
        }
        part.add(w,leaves,foliage);
        silk.mesh.computeNormals();
        part.add(w,silk,petals);
        part.add(w,pollen,w.grass);
        for(auto m:part.parts) w.detail(m,Detail::Herb);
        return part;
    }

    void blade(vec3 p,vec3 d,float h,float width,vec3 dye) {
        Blade leaf{p,d,dye,h,width,r.range(0.036f,0.171f),
                   r.range(0.23f,1.37f),r.range(-1.03f,1.03f)};
        leaf.grow(leaves,11);
    }

    // Broad, scalloped leaves, heart shaped at the petiole. Several species
    // share the basal rosette, with different lobing and colour.
    void rosette(vec3 root,float height,vec3 c,bool round) {
        for(int i=0;i<8;i++) {
            auto d=ray(goldenAngle*i+r.range(-0.37f,0.37f));
            auto s=glm::cross(d,up(1));
            float length=height*r.range(0.13f,0.32f);
            auto mid=root+up(height*r.range(0.19f,0.38f))+d*(0.29f*length);
            auto normal=glm::normalize(up(1)-d*0.71f);
            leaves.cylinder(root,mid,0.00131f,0.00081f,c,5);
            float y=r.range(0.29f,0.88f);
            float tilt=r.range(-0.275f,0.275f);
            vec3 hue=c*r.range(0.68f,1.41f);
            constexpr int cols=8,rows=14;
            for(int j=0;j<=rows;j++) for(int k=0;k<=cols;k++) {
                float t=float(j)/rows,x=float(k)*2/cols-1;
                float rib=std::pow(std::max(0.f,std::sin(t*pi)),round?0.51f:0.79f);
                float edge=0.023f+rib;
                float aspect=round?0.42f:0.34f;
                float width=edge*aspect*(j%2?1.f:(round?0.91f:0.59f));
                float lobe=round?0.21f*x*x*(1-t)*rib:0.03f*std::sin(3*pi*x);
                float arch=t*y-0.751f*t*t+0.062f*x*x+tilt*x*width;
                vec3 p=mid+length*(d*(t-lobe)+s*(x*width)+up(arch));
                vec3 n=glm::normalize(normal+d*(1.43f*t-y+0.51f)-s*(x*0.31f+tilt));
                float branches=0.81f+0.39f*t+(j%2==0?-0.084f:0.079f);
                auto id=leaves.vertex({p,n,{x,t},vec4(hue*branches*(x==0?1.36f:1.f),1)});
                if(k && j) leaves.quad(id-cols-2,id-cols-1,id,id-1);
            }
        }
    }

    void head(Species kind,vec3 center,vec3 n,float radius,float hue) {
        bool anemone=kind==Species::Anemone;
        bool buttercup=kind==Species::Buttercup;
        bool viola=kind==Species::Viola;
        bool geranium=kind==Species::Geranium;
        vec3 a=axis(n),b=glm::cross(n,a);
        if(viola) {
            a=glm::normalize(up(1)-n*n.y);
            b=glm::cross(n,a);
        }
        vec3 core,base,tip;
        if(anemone) {
            core=color(0xcdc332);base=color(0xe7d9b3);
            tip=mixColor(0xffdfde,0xfffefa,hue);
        } else if(buttercup) {
            core=color(0xeb6104);base=color(0xfb7b06);
            tip=mixColor(0xffbc14,0xffed42,hue);
        } else if(viola) {
            core=color(0xf6c229);base=color(0xe8d4ff);
            tip=mixColor(0x4423ae,0xaa75fc,hue);
        } else {
            core=color(0xd58536);base=color(0xffb9cd);
            tip=mixColor(0xd93678,0xf092b8,hue);
        }
        float yaw=viola?pi/5.f:r.range(0,tau);
        int count=anemone?r.integer(5,8):5;
        float openness=buttercup?r.range(0.39f,0.84f):r.range(0.085f,0.44f);
        for(int j=0;j<count;j++) {
            float az=yaw+(j+r.range(-0.041f,0.043f))*tau/count;
            vec3 d=a*std::cos(az)+b*std::sin(az);
            vec3 side=glm::cross(d,n);
            float width=(anemone?2.28f/count:0.515f)*r.range(0.88f,1.117f);
            float reach=radius*r.range(0.87f,1.109f);
            float tilt=openness+r.range(-0.123f,0.13f);
            float twist=r.range(-0.16f,0.22f);
            vec3 dye=tip*r.range(0.79f,1.f);
            bool face=viola && j==2;
            if(face) {width=0.631f;reach*=1.12f;}
            constexpr int cols=8,rows=9;
            for(int k=0;k<=rows;k++) for(int i=0;i<=cols;i++) {
                float t=float(k)/rows,u=float(i)/cols;
                float x=2*u-1;
                float span=0.036f+std::sin(t*pi*0.79f);
                float groove=geranium?0.128f*std::exp(-31*x*x):0.0f;
                float fall=(0.189f*x*x+groove)*sq(t);
                float curl=0.136f*std::sin(t*pi);
                float lift=tilt*t-curl+twist*x*t+0.117f*x*x*span;
                vec3 p=center+reach*(d*(t-fall)+side*(x*width*span)+n*lift);
                float flow=0.79f*t+0.21f*t*x*x;
                auto c=glm::mix(base,dye,glm::smoothstep(face?0.31f:0.03f,0.671f,flow));
                float ribs=0.5f+0.5f*std::cos(21.91f*x+3.8f*t);
                if(face || geranium || (viola && j!=0 && j!=4)) {
                    float veins=sq(sq(ribs))*(1-glm::smoothstep(0.34f,0.87f,t));
                    c=glm::mix(c,tip*0.26f,veins*0.84f);
                }
                c=glm::mix(c,core,1-glm::smoothstep(0.03f,0.28f,t));
                auto id=silk.vertex({p,n,{u,t},vec4(c*(1-0.069f*ribs),1)});
                if(i && k) silk.quad(id-cols-2,id-cols-1,id,id-1);
            }
        }

        auto hub=center+n*(radius*0.069f);
        pollen.icosphere(place(hub,vec3(radius*(viola?0.107f:0.181f))),core,1);
        if(viola) return;
        int stamens=anemone?29:geranium?10:19;
        for(int k=0;k<stamens;k++) {
            float angle=k*goldenAngle;
            auto dir=a*std::sin(angle)+b*std::cos(angle);
            float weight=k/float(stamens);
            auto apex=hub+radius*(dir*(0.249f-weight*0.109f)+n*r.range(0.136f,0.287f));
            auto baseP=center+dir*(radius*0.116f);
            auto filament=anemone?color(0xffebaf):color(0xf3ab12);
            auto anther=geranium?color(0xcb8930):mixColor(0xeb8705,0xffec35,r.unit());
            pollen.cylinder(baseP,apex,radius*0.013f,radius*0.009f,filament,4,false);
            pollen.icosphere(place(apex,vec3(radius*0.038f)),anther,0);
        }
    }
    void clump(Species kind) {
        bool viola=kind==Species::Viola;
        int blooms=r.integer(4,8);
        float height=viola?0.231f:(kind==Species::Anemone?0.322f:0.398f);
        float radius=viola?0.027f:(kind==Species::Buttercup?0.031f:0.038f);
        for(int j=0;j<blooms;j++) {
            auto root=xyz(r.disk()*0.216f,-0.032f);
            auto d=ray(j*goldenAngle);
            auto c=mixColor(0x284a1c,0x669232,r.unit());
            float h=height*r.range(0.78f,1.31f);
            auto tip=root+up(h)+d*r.range(0.029f,0.125f);
            auto n=glm::normalize(up(1)+d*(viola?r.range(1.51f,3.3f):r.range(0.26f,1.12f)));
            auto middle=glm::mix(root,tip,0.44f)+xyz(r.disk()*0.032f,0);
            std::array<vec4,5> path{{{root,0.00198f},{middle,0.00151f},
                {glm::mix(middle,tip,0.81f),0.00127f},{tip-n*0.019f,0.00116f},{tip,0.00149f}}};
            leaves.tube(path,c,6);
            if(j%2==0) rosette(root,h,c,viola);
            for(int k=0;k<3;k++) blade(middle,ray(j+tau*k/3),h*0.287f,0.021f,c);
            for(int k=0;k<6;k++) {
                vec3 a=axis(n),b=glm::cross(n,a);
                auto edge=a*std::cos(k*tau/6)+b*std::sin(k*tau/6);
                leaves.cylinder(tip-n*0.006f,tip+edge*0.014f-n*0.0043f,0.0027f,0.0001f,c,5);
            }
            float sz=radius*r.range(0.85f,1.28f);
            head(kind,tip,n,sz,r.unit());
        }
    }


    void irisHead(vec3 center,float yaw,float size,vec3 c) {
        for(int j=0;j<9;j++) {
            bool fall=j<3,style=j>=6;
            float angle=yaw+tau*j/3+(!fall && !style?pi/3.f:0.f);
            vec3 d=ray(angle),s=glm::cross(d,up(1));
            float tilt=r.range(-0.291f,0.297f);
            float scale=r.range(0.88f,1.13f)*size;
            constexpr int cols=14,rows=17;
            for(int k=0;k<=rows;k++) for(int i=0;i<=cols;i++) {
                float u=float(i)/cols,x=u*2-1,t=float(k)/rows;
                float shape=std::pow(std::max(0.f,std::sin(t*pi*0.88f)),0.826f);
                float width=0.011f+(0.57f+0.75f*t)*shape;
                float margin=0.97f+0.041f*std::sin(17.3f*t+tilt+7.15f*x);
                float ripple=std::sin(x*8.35f+2.4f*t+angle)*std::abs(x)*t;
                float forward,height;
                if(fall) {
                    forward=0.87f*std::sin(t*1.91f)-0.142f*sq(x*t);
                    width*=0.368f;
                    height=0.171f*std::sin(4.73f*t)-0.43f*sq(t)+0.13f*x*x*shape+0.051f*ripple;
                } else if(style) {
                    forward=t*0.504f;
                    width*=0.106f;
                    height=0.422f*t+0.126f*std::sin(pi*t);
                } else {
                    forward=0.246f*t+0.186f*sq(t);
                    width*=0.197f;
                    height=(0.94f-0.123f*sq(x))*t+0.031f*ripple;
                }
                vec3 p=center+scale*(d*forward+s*(x*width*margin+t*t*tilt*0.47f)+up(height));
                float mark=std::abs(x)*(0.87f-0.64f*std::sin(5.33f*t));
                float flag=1-glm::smoothstep(0.129f,0.274f,mark+t*0.48f);
                float yellow=1-glm::smoothstep(0.012f,0.084f,std::abs(x)-0.059f+t*0.38f);
                float veins=0.74f+0.19f*std::cos(35.6f*x+3.72f*t)+0.069f*std::cos(19.3f*x);
                vec3 pigment=glm::mix(c*vec3(2.7f,1.64f,1.f),c,t);
                pigment*=veins;
                if(fall) {
                    pigment=glm::mix(pigment,color(0xfffbe1),flag);
                    pigment=glm::mix(pigment,color(0xffd627),yellow);
                }
                if(style) pigment=glm::mix(c,color(0xffecff),0.38f+0.26f*std::abs(x));
                auto id=silk.vertex({p,up(1),{u,t},vec4(glm::min(pigment,vec3(1)),1)});
                if(i && k) silk.quad(id-cols-2,id-cols-1,id,id-1);
            }
        }
    }

    void wetland() {
        float yaw=r.range(0,tau);
        vec3 flower=mixColor(0x46188b,0x8850d9,r.unit());
        for(int shoot=0;shoot<6;shoot++) {
            vec3 base=xyz(r.disk()*0.179f,-0.068f);
            float a=yaw+shoot*goldenAngle;
            float size=r.range(0.56f,0.861f);
            auto c=mixColor(0x1f502a,0x527f39,r.unit());
            for(int i=0;i<10;i++) {
                auto dir=ray(a+pi*(i%2)+r.range(-0.31f,0.31f));
                float v=float(i)/9;
                Blade fan{base+dir*(v*0.021f),dir,c,size*(1-v*0.349f)*r.range(0.84f,1.f),
                          r.range(0.019f,0.047f),0.026f+v*0.31f,0.136f+v*1.28f,r.range(-0.67f,0.52f)};
                fan.grow(leaves,12);
            }
            if(shoot>3) continue;
            auto head=base+up(size*1.097f)+ray(a)*r.range(0.046f,0.216f);
            auto joint=glm::mix(base,head,0.71f);
            std::array<vec4,3> stem{{{base,0.0061f},{joint,0.0047f},{head,0.003f}}};
            leaves.tube(stem,c,8);
            auto below=glm::mix(joint,head,0.72f);
            auto bud=below+up(0.09f)+ray(a+0.71f)*0.042f;
            leaves.cylinder(below,bud,0.0054f,0.0016f,c,9);
            pollen.icosphere(place(bud,{0.007f,0.022f,0.007f}),flower,1);
            for(int i=0;i<4;i++) blade(below,ray(a+i*pi*0.5f),0.086f,0.019f,c);
            pollen.icosphere(place(head-up(0.014f),{0.008f,0.018f,0.008f}),c,1);
            irisHead(head,a,r.range(0.069f,0.092f),flower);
        }
    }
};
} // namespace

Flowers::Flowers(World& w) {
    Material petal;
    petal.surface=Surface::Blossom;
    petal.roughness=0.466f;
    auto silk=w.scene.material(petal);
    Material leaf;
    leaf.surface=Surface::Foliage;
    leaf.roughness=0.538f;
    auto wax=w.scene.material(leaf);
    for(unsigned j=0;j<4;j++) for(unsigned i=0;i<4;i++) {
        FlowerBed bed(w.seed+1214+17*i+388*j);
        bed.clump(Species(j));
        species[j].push_back(bed.finish(w,silk,wax));
    }
    for(unsigned i=0;i<5;i++) {
        FlowerBed bed(w.seed+9713+i*142);
        bed.wetland();
        iris.push_back(bed.finish(w,silk,wax));
    }
}
} // namespace valley::flora::garden

