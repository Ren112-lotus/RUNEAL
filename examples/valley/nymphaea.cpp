#include "botany.hpp"
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>

namespace valley::flora {
namespace {
constexpr float pi=glm::pi<float>();
constexpr float tau=2*pi;
vec3 up(float y) {return {0,y,0};}
vec3 direction(float a) {return {std::cos(a),0,std::sin(a)};}
constexpr float padRadius=0.153f;

struct Plant {
    std::vector<Model> organs;
    void collect(World& w,Geometry& g,MaterialId material) {
        if(g.mesh.vertices.empty()) return;
        g.mesh.computeNormals();
        auto part=w.model(g,material);
        part.maxDistance=86;
        w.detail(part,Detail::Lily);
        organs.push_back(part);
    }
    void set(World& w,vec2 root,float yaw,float scale,float contact,vec3 tint) const {
        auto pose=place(xyz(root,w.scene.water.level),vec3(scale),yaw);
        for(auto organ:organs) {
            organ.tint=vec4(tint,1);
            organ.waterlineRadius=contact*scale;
            w.scene.add(organ,pose);
        }
    }
};

// A polar atlas shared across a bed. Vessels fork away from the main ribs
// and disappear towards the outer margin. The surface texture has no alpha
// holes: the sinus, scallops, folds and scars are modelled in the mesh.
float line(float u,float width) {
    return 1-glm::smoothstep(width,2.3f*width,std::abs(u));
}
float nearest(float u) {return u-std::round(u);}
float vein(vec2 uv) {
    float angle=uv.x*23;
    float t=uv.y;
    float delta=nearest(angle);
    float a=std::abs(delta);
    float major=line(a*(t+0.17f),0.014f);
    float branch=t*12.9f-3.06f*a+0.38f*std::cos(15.f*t+angle)+delta*0.68f;
    float secondary=line(nearest(branch),0.036f)*(1.f-1.52f*a);
    float net=line(nearest(a*16.3f+branch*.47f),0.079f)*(1.f-1.94f*std::abs(nearest(branch)));
    return saturate((major+0.534f*secondary+0.27f*net)*glm::smoothstep(0.0f,0.29f,1-t));
}
void channel(Image& map,int i,vec3 rgb) {
    for(int c=0;c<3;c++) map.rgba[i*4+c]=uint8_t(255.f*saturate(rgb[c])+0.5f);
}
MaterialId leaves(World& w) {
    constexpr unsigned width=1536,height=416;
    Image map{width,height,std::vector<uint8_t>(width*height*4,255)};
    auto normal=map,roughness=map;
    Noise n(w.seed+65198);
    for(unsigned y=0;y<height;y++) for(unsigned x=0;x<width;x++) {
        vec2 uv((x+0.5f)/width,(y+0.5f)/height);
        vec2 point=vec2(std::cos(tau*uv.x),std::sin(tau*uv.x))*uv.y;
        float freckle=n(point*83.f),tissue=n.fbm(point*23.f,3);
        float a=vein(uv);
        float marks=glm::smoothstep(0.51f,0.67f,freckle+tissue*0.53f+0.26f*sq(uv.y));
        vec3 pigment=vec3(0.803f+tissue*0.11f+freckle*0.054f);
        pigment=glm::mix(pigment,vec3(1.f,0.962f,0.752f),a*0.78f);
        pigment=glm::mix(pigment,vec3(0.92f,0.52f,0.38f),marks);
        float xg=vein(uv+vec2(1.f/width,0))-a;
        float yg=vein(uv+vec2(0,1.f/height))-a;
        vec3 micro=glm::normalize(vec3(0.31f*xg+0.093f*freckle,0.25f*yg+0.072f*tissue,1));
        unsigned i=x+y*width;
        channel(map,i,pigment);
        channel(normal,i,micro*0.5f+0.5f);
        channel(roughness,i,vec3(1.f,0.378f+0.19f*tissue+0.177f*marks+0.129f*a,0.f));
    }
    Material material;
    material.surface=Surface::Foliage;
    material.roughness=1.f;
    material.albedo=w.scene.texture(std::move(map));
    material.normal=w.scene.texture(std::move(normal));
    material.metalRough=w.scene.texture(std::move(roughness));
    return w.scene.material(material);
}

// Caps with a finite contact angle on waxy tissue. Keep the closed base
// just below the attachment point. Analytic surface normals let millimetre
// beads focus the reflected sky without polygonal discontinuities.
void bead(Geometry& drops,vec3 origin,vec3 axis,float radius,float yaw,float contact) {
    constexpr unsigned rings=10,sides=20;
    vec3 x=glm::normalize(glm::cross(axis,direction(yaw)));
    vec3 z=glm::cross(x,axis);
    float flatten=1.0f-0.319f*glm::smoothstep(0.00093f,0.0041f,radius);
    float squash=1.025f+0.108f*std::sin(4.f*yaw);
    vec3 centre=origin-axis*(radius*flatten*std::cos(contact)+0.000094f);
    auto top=drops.vertex({centre+axis*(radius*flatten),axis});
    for(unsigned j=1;j<=rings;j++) {
        float a=contact*j/rings;
        for(unsigned i=0;i<sides;i++) {
            float b=tau*i/sides;
            float u=std::sin(a)*std::cos(b),v=std::sin(a)*std::sin(b),h=std::cos(a);
            vec3 p=centre+radius*(x*u*squash+z*v+axis*h*flatten);
            vec3 n=glm::normalize(x*u/squash+z*v+axis*h/flatten);
            auto k=drops.vertex({p,n});
            auto next=i+1==sides?k+1-sides:k+1;
            if(j==1) drops.triangle(top,next,k);
            else drops.quad(k-sides,next-sides,next,k);
        }
    }
    auto bottom=drops.vertex({origin-axis*0.00016f,-axis});
    for(unsigned i=0;i<sides;i++)
        drops.triangle(bottom,bottom-sides+i,bottom-sides+(i+1)%sides);
}

void dew(World& w,Plant& plant,const Geometry& tissue,MaterialId rain,uint32_t seed,bool leaf) {
    Geometry g;
    std::vector<vec4> used;
    Random random(seed+37841);
    scatterSurface(tissue.mesh,mat4(1),leaf?427.f:389.f,seed+13,[&](const SurfaceSample& spot) {
        if(spot.normal.y<(leaf?0.88f:0.51f) || spot.uv.y<0.27f || spot.uv.y>0.942f) return;
        if(!leaf && (spot.uv.x<0.183f || spot.uv.x>0.817f)) return;
        float radius=0.00049f+sq(random.unit())*(leaf?0.00329f:0.00191f);
        for(auto other:used)
            if(glm::length(spot.point-vec3(other))<1.07f*(other.w+radius)) return;
        used.emplace_back(spot.point,radius);
        float yaw=random.range(0,tau);
        bead(g,spot.point,spot.normal,radius,yaw,random.range(1.57f,2.184f));
    });
    if(g.mesh.indices.empty()) return;
    auto model=w.model(g,rain);
    model.maxDistance=24;
    w.detail(model,Detail::Lily);
    plant.organs.push_back(model);
}

Plant pad(World& w,MaterialId wax,MaterialId rain,uint32_t seed) {
    Plant result;
    Random random(seed);
    Noise pattern(seed);
    Geometry g;
    vec3 green=mixColor(0x345a31,0x91ac3e,random.unit());
    vec3 young=mixColor(0x823731,0x687d2b,random.unit());
    float gap=random.range(0.096f,0.412f);
    float ripple=random.range(-0.0074f,0.0081f);
    float length=random.range(0.91f,1.08f);
    float wrinkle=random.range(0.027f,0.081f);
    float cut=random.range(0.04f,0.95f);
    float depth=random.range(0.031f,0.133f);
    float scar=random.range(0,0.1f);
    constexpr unsigned sectors=184,rows=24;
    for(unsigned j=0;j<=rows;j++) for(unsigned i=0;i<=sectors;i++) {
        float u=float(i)/sectors,t=float(j)/rows;
        float angle=u*(tau-gap)+0.5f*gap;
        float spoke=std::cos(23.f*tau*u);
        float margin=std::max(sq(sq(t)),0.f);
        float bite=1-glm::smoothstep(0.0f,0.013f,std::abs(u-cut));
        float lobe=std::cos(angle);
        auto d=direction(angle);
        float span=padRadius*(1+0.114f*lobe-0.058f*std::cos(angle*2)+0.02f*spoke+wrinkle*std::sin(4*angle));
        float dist=span*(0.003f+0.997f*t)*(1-0.37f*scar*spoke*margin-depth*bite*margin);
        auto p=d*dist;
        p.x*=length;
        float macro=pattern.fbm(xz(p)*12.4f,3);
        float lift=0.0027f+0.004f*t+ripple*std::sin(2*angle)*margin;
        lift+=0.004f*margin*(0.67f+0.38f*spoke+macro);
        lift+=0.0038f*macro-0.001f*spoke*t*(1-t);
        lift+=glm::smoothstep(0.91f,1.f,t)*0.0037f*(1+macro);
        p.y=lift;
        float stain=glm::smoothstep(0.61f,0.95f,macro+0.48f*margin+0.13f*spoke+bite*0.4f*margin);
        auto c=glm::mix(green*(0.87f+0.43f*macro),young,stain);
        c=glm::mix(c,c*vec3(1.67f,1.1f,0.59f),glm::smoothstep(0.93f,1.f,t));
        auto id=g.vertex({p,up(1),{u,t*0.996f+0.002f},vec4(c,1)});
        if(i && j) g.quad(id-sectors-2,id-sectors-1,id,id-1);
    }
    // Turn down the rim so a camera at water level sees a flesh edge.
    for(unsigned i=0;i<=sectors;i++) {
        Vertex edge=g.mesh.vertices[rows*(sectors+1)+i];
        edge.position.y-=0.00161f;
        edge.position+=xyz(glm::normalize(xz(edge.position))*0.00051f,0);
        edge.color*=vec4(0.65f,0.61f,0.49f,1);
        auto id=g.vertex(edge);
        if(i) g.quad(id-sectors-2,id-sectors-1,id,id-1);
    }
    g.mesh.computeNormals();
    dew(w,result,g,rain,seed,true);
    result.collect(w,g,wax);
    g.cylinder({0.003f,-0.096f,0},up(0.0038f),0.0042f,0.0067f,color(0x574b27),11);
    result.collect(w,g,w.grass);
    return result;
}


// A folded petal spreads from a narrow throat. The veins follow this
// fan in UV, so the same relief bends with the petal as the flower opens.
MaterialId satin(World& w) {
    constexpr unsigned width=512,height=768;
    Image pigment{width,height,std::vector<uint8_t>(width*height*4,255)};
    auto normal=pigment,roughness=pigment;
    Noise noise(w.seed+1239);
    auto veins=[&](vec2 uv) {
        float s=uv.x*2-1,t=uv.y;
        float u=s*(1.f-0.28f*t*t)+0.021f*noise(uv*vec2(6,3))+0.015f*std::sin(14*s+7*t);
        float v=noise(vec2(44*u,4.3f*t));
        float ribs=line(nearest(u*7.4f+0.29f*noise(vec2(9*u,3*t))),0.036f);
        float centre=line(s+0.008f*std::sin(21*t),0.014f);
        return 0.26f*v+0.25f*ribs+0.38f*centre+0.12f*noise(vec2(97*u,12*t));
    };
    for(unsigned j=0;j<height;j++) for(unsigned i=0;i<width;i++) {
        unsigned id=j*width+i;
        vec2 uv((i+0.5f)/width,(j+0.5f)/height);
        float vein=veins(uv);
        float cells=noise(uv*vec2(161,349));
        float streaks=noise.fbm(uv*vec2(23,3.1f),4);
        float pink=glm::clamp((0.14f+0.515f*uv.y)*(1.f+0.75f*streaks-1.8f*vein),0.f,1.f);
        auto c=glm::mix(vec3(1,0.995f,0.95f),vec3(1,0.581f,0.746f),pink);
        c*=0.978f+0.056f*cells+0.101f*vein;
        float dx=veins(uv+vec2(1.f/width,0))-vein;
        float dy=veins(uv+vec2(0,1.f/height))-vein;
        vec3 n=glm::normalize(vec3(0.63f*dx+0.051f*cells,0.37f*dy+0.031f*cells,1));
        channel(pigment,id,c);
        channel(normal,id,0.5f+0.5f*n);
        channel(roughness,id,vec3(1,0.423f+0.127f*streaks+0.077f*cells+0.141f*vein,0));
    }
    Material petal;
    petal.surface=Surface::Blossom;
    petal.roughness=1;
    petal.albedo=w.scene.texture(std::move(pigment));
    petal.normal=w.scene.texture(std::move(normal));
    petal.metalRough=w.scene.texture(std::move(roughness));
    return w.scene.material(petal);
}

// Construct the surface in cylindrical coordinates around the receptacle.
// The width is limited by the arc available in each whorl. A common torsion
// at the two margins lets each petal lap over just one of its neighbours.
void tepal(Geometry& g,vec3 base,float radius,int petals,float angle,float spread,
           float length,float width,vec3 throat,vec3 middle,vec3 edge,float twist,float curl) {
    constexpr int rows=36,cols=26;
    float pitch=tau/petals;
    for(int j=0;j<=rows;j++) {
        float t=float(j)/rows;
        float v=std::max(0.f,std::sin(pi*std::pow(t,0.928f)));
        float lobe=0.009f+std::pow(v,0.776f)*(0.939f+0.082f*t);
        float tip=glm::smoothstep(0.68f,1.f,t);
        float arch=0.064f*v-curl*tip;
        float r=radius+length*(std::sin(spread)*t+std::cos(spread)*arch);
        float y=length*(std::cos(spread)*t-std::sin(spread)*arch);
        float limit=pitch*r*(0.69f-0.175f*t);
        // Smooth saturation avoids a kink at the shoulder.
        float ratio=(width*lobe)/limit;
        float breadth=width*lobe/std::pow(1.f+std::pow(ratio,6.f),1.f/6.f);
        float mid=angle+twist*0.31f*sq(t)+0.055f*v;
        for(int i=0;i<=cols;i++) {
            float u=float(i)/cols,s=2*u-1;
            float a=mid+s*breadth/r;
            auto d=direction(a);
            vec3 n=up(std::sin(spread))-d*std::cos(spread);
            float fluting=0.017f*std::sin(s*16.f+6.f*t+twist*11.f);
            float groove=-0.031f*std::exp(-s*s*47.f);
            float roll=breadth*(0.17f*sq(s)+s*(0.21f+t*twist*0.52f)+fluting+groove);
            float scallop=0.00148f*std::sin(19.f*t+angle)*(s*s*s)*v;
            vec3 p=base+d*r+up(y)+n*(roll+scallop);
            auto tone=glm::mix(throat,middle,glm::smoothstep(0.f,0.46f,t));
            float gradient=glm::smoothstep(0.27f,1.f,t+0.14f*s*s+0.036f*std::sin(12.f*s+2.f*t));
            tone=glm::mix(tone,edge,gradient);
            float border=glm::smoothstep(0.82f,1.f,std::abs(s));
            tone=glm::mix(tone,vec3(1.f,0.866f,0.786f),border*0.32f);
            auto id=g.vertex({p,n,{0.001f+0.998f*u,0.001f+0.998f*t},vec4(tone,1),{0.62f+0.38f*t,0}});
            if(i && j) g.quad(id-cols-2,id-cols-1,id,id-1);
        }
    }
}

Plant blossom(World& w,MaterialId petals,MaterialId rain,uint32_t seed,float opening,float blush) {
    Plant result;
    Random r(seed);
    Geometry g;
    float yaw=r.range(0,tau);
    auto lean=direction(yaw)*r.range(0.002f,0.013f);
    vec3 neck=up(r.range(0.007f,0.025f)+(1-opening)*0.026f)+lean;
    std::array<vec4,5> stem{{{0,-0.088f,0,0.004f},{0,-0.034f,0,0.0043f},
                        {neck-up(0.02f),0.0056f},{neck,0.0114f},{neck+up(0.009f),0.014f}}};
    g.tube(stem,color(0x715128),14);
    for(int i=0;i<5;i++) {
        float angle=yaw+i*tau/5.f;
        float spread=glm::mix(0.226f,1.43f,opening)+r.range(-0.063f,0.049f);
        float size=r.range(0.071f,0.088f);
        float curve=r.range(-0.018f,0.024f);
        tepal(g,neck,0.01f,5,angle,spread,size,0.0217f,
              color(0x534721),mixColor(0x688336,0xa77859,blush),color(0x9b5566),0.044f,curve);
    }
    result.collect(w,g,w.grass);
    vec3 base=mixColor(0xf09b39,0xdb4165,blush);
    vec3 mid=mixColor(0xfff9e9,0xffb4d3,blush);
    vec3 tip=mixColor(0xfff8eb,0xe02066,blush);
    for(int k=0;k<3;k++) {
        int count=9-k;
        float order=k*0.5f;
        for(int j=0;j<count;j++) {
            float angle=yaw+float(j)*tau/count+0.348f*k+r.range(-0.029f,0.029f);
            float spread=glm::mix(0.097f,1.261f-0.698f*order,opening)+r.range(-0.043f,0.046f);
            float length=(0.087f-0.026f*order)*r.range(0.91f,1.069f);
            float width=length*r.range(0.226f,0.269f);
            vec3 root=neck+up(0.0058f+0.0116f*order);
            float twist=r.range(-0.164f,0.154f);
            float curve=r.range(-0.032f,0.057f);
            float fade=glm::smoothstep(0.41f,1.f,order);
            float shade=r.range(0.86f,1.f);
            tepal(g,root,0.0114f-0.0017f*order,count,angle,spread,length,width,base,
                  glm::mix(mid,color(0xfff1cb),fade*0.76f)*shade,
                  glm::mix(tip,mid,order*0.748f)*shade,twist,curve);
        }
    }
    g.mesh.computeNormals();
    dew(w,result,g,rain,seed,false);
    result.collect(w,g,petals);
    auto receptacle=neck+up(0.0218f);
    g.icosphere(place(receptacle,{0.016f,0.0091f,0.016f}),color(0xd57319),2);
    for(int i=0;i<13;i++) {
        vec3 d=direction(i*tau/13.f);
        g.cylinder(receptacle+up(0.0097f),receptacle+up(0.0073f)+d*0.010f,
                  0.0007f,0.0017f,color(0xf8bb26),7);
    }
    for(int j=0;j<4;j++) {
        float t=float(j)/3;
        int ring=16+j*3;
        for(int i=0;i<ring;i++) {
            float a=i*tau/ring+yaw+j*0.8753f;
            auto d=direction(a);
            auto side=glm::cross(d,up(1));
            auto start=receptacle+d*(0.0089f+0.0046f*t);
            auto end=start+d*(0.0056f+t*0.0114f)*opening+up(r.range(0.0097f,0.0217f)+0.0061f*t);
            vec3 between=glm::mix(start,end,0.72f)+d*0.0019f+side*0.0013f;
            std::array<vec4,3> filament{{{start,0.0015f},{between,0.0011f},{end,0.00068f}}};
            auto dye=mixColor(0xffd72d,0xff8c12,r.unit());
            g.tube(filament,dye,6);
            auto top=end+(end-between)*0.82f;
            g.cylinder(end,top,0.00104f,0.00036f,mixColor(0xe7910b,0xffe948,r.unit()),7);
        }
    }
    result.collect(w,g,w.grass);
    return result;
}


struct WaterGarden {
    World& w;
    Random r;
    std::vector<Plant> leaves,flowers;
    std::vector<vec3> used;
    Geometry roots;
    explicit WaterGarden(World& world):w(world),r(world.seed+7721) {
        auto wax=flora::leaves(w);
        Material liquid;
        liquid.ior=1.333f;
        liquid.transmission=1;
        liquid.thickness=0.0023f;
        liquid.roughness=0.021f;
        auto rain=w.scene.material(liquid);
        for(unsigned i=0;i<12;i++) leaves.push_back(pad(w,wax,rain,r.next()));
        auto silk=satin(w);
        for(int i=0;i<11;i++) {
            float opening=i>=9?r.range(0.05f,0.15f):r.range(0.68f,1.0f);
            float blush=i<2?0.082f:r.range(0.53f,1.f);
            flowers.push_back(blossom(w,silk,rain,r.next(),opening,blush));
        }
    }

    void add(vec2 q,float radius,int variant,bool open) {
        const auto& plant=(open?flowers:leaves)[variant];
        float scale=radius/(open?0.091f:padRadius);
        float yaw=r.range(0,tau);
        vec3 tint=open?vec3(r.range(0.887f,1.f)):glm::mix(vec3(0.67f,0.86f,0.97f),vec3(1.13f,1.06f,0.72f),r.unit());
        plant.set(w,q,yaw,scale,open?0.056f:padRadius,tint);
        used.emplace_back(q,radius);
        float size=(open?0.0047f:0.0037f)*scale;
        vec3 top=xyz(q,w.scene.water.level-0.039f*scale);
        vec2 drift=r.disk()*0.16f;
        vec3 below=w.shore->surface(q+drift)-up(0.076f);
        auto mid=glm::mix(below,top,0.59f)+xyz(r.disk()*0.106f,0);
        std::array<vec4,5> sections{{{below,size*1.3f},{glm::mix(below,mid,0.68f),size},
          {mid,size},{glm::mix(mid,top,0.86f),size},{top,size}}};
        roots.tube(sections,mixColor(0x4f521e,0x694122,r.unit()),7);
    }

    void populate() {
        add({-1.015f,4.74f},0.119f,4,true);
        add({-1.391f,4.432f},0.091f,1,true);
        add({-0.91f,5.02f},0.068f,9,true);
        for(int i=0;i<5200;i++) {
            vec2 q=r.rectangle({-11,-5.8f},{10.3f,14.7f});
            float depth=w.scene.water.level-w.shore->at(q);
            if(depth>2.04f || depth<0.51f) continue;
            float growth=w.noise.fbm(q*0.71f+2.1f,4)+0.19f*w.noise(q*3.17f);
            if(growth< -0.04f && glm::length(q-vec2(-1,4.76f))>0.92f) continue;
            bool bloom=r.unit()<0.16f;
            auto count=bloom?flowers.size():leaves.size();
            int variant=r.integer(0,int(count)-1);
            float radius=bloom?r.range(0.071f,0.126f):r.range(0.083f,0.199f);
            bool crowded=std::any_of(used.begin(),used.end(),[&](vec3 other) {
                float gap=glm::length(q-vec2(other));
                return gap<(other.z+radius)*(bloom?1.01f:0.91f);
            });
            if(crowded || w.obstructed(q,-0.091f,radius*0.89f)) continue;
            add(q,radius,variant,bloom);
        }
        w.add(roots,w.grass);

        // Loose, individually floating cherry petals gather in streaks
        // downwind of the overlapping canopies.
        Geometry g;
        std::array<Model,5> petals;
        for(auto& item:petals) {
            auto tone=mixColor(0xf28aa0,0xfff4f6,r.unit());
            fallen(g,vec3(0),up(1),0,0.024f,tone);
            item=w.model(g,w.grass);
            item.waterlineRadius=0.0097f;
            item.maxDistance=39;
        }
        for(int i=0;i<15900;i++) {
            vec2 q=r.rectangle({-11.7f,-21.5f},{7.36f,11.3f});
            vec2 flow=q+vec2(w.noise(q*0.28f),w.noise(q*0.26f+2.96f))*0.61f;
            float drift=w.noise.fbm(flow*vec2(0.55f,1.07f),3);
            if(drift<0.345f || w.shore->at(q)>-0.19f) continue;
            auto model=petals[r.integer(0,int(petals.size()-1))];
            float scale=r.range(0.74f,1.29f);
            w.scene.add(model,place(xyz(q,w.scene.water.level+0.00016f),vec3(scale),r.range(0,tau)));
        }
    }
};
} // namespace
void waterGarden(World& w) {
    WaterGarden bed(w);
    bed.populate();
}
} // namespace valley::flora

