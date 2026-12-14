#include "craft.hpp"

namespace valley::craft {
namespace {
const vec3 ash=color(0x88857d);
const vec3 darkBronze=color(0x453527);

// A ring of overlapping stone lotus petals. Use a pair of flutes in each
// lobe, with a fine arris where the surface folds back towards its neighbour.
void lotus(Geometry& stone,float lo,float hi,float base,float end,vec3 tint,int petals) {
    constexpr int steps=12;
    const int count=petals*10;
    for(int j=0;j<=steps;j++) {
        float t=float(j)/steps;
        float height=glm::mix(lo,hi,t);
        float curve=glm::mix(base,end,0.5f-0.5f*std::cos(pi*t));
        float swell=std::sin(pi*t);
        for(int i=0;i<=count;i++) {
            float u=float(i)/count;
            float a=float(i%count)*2*pi/count;
            float v=std::abs((i%10)*0.2f-1);
            float ridge=1.0f-std::pow(v,2.6f);
            float flute=0.62f+0.38f*std::cos(v*2*pi);
            float r=curve+swell*(0.014f+0.021f*ridge+0.007f*flute);
            vec3 dir(std::cos(a),0,-std::sin(a));
            float y=height+0.027f*swell*(1-v);
            auto index=stone.vertex({up(y)+dir*r,dir,{u,t},vec4(tint*(1-0.23f*v*v),1)});
            if(i && j) stone.quad(index-count-2,index-count-1,index,index-1);
        }
    }
}
void pedestal(Geometry& stone) {
    vec3 mid(0);
    stone.roundedBox(place(up(0.111f),{0.856f,0.258f,0.856f}),ash*0.87f,0.035f,3);
    stone.cylinder(up(0.218f),up(0.279f),0.442f,0.407f,ash,8);
    turn(stone,mid,{{0.39f,0.257f},{0.396f,0.275f},{0.388f,0.297f},{0.345f,0.308f}},ash,48);
    lotus(stone,0.294f,0.46f,0.369f,0.214f,ash,12);
    turn(stone,mid,{{0.203f,0.445f},{0.224f,0.46f},{0.222f,0.481f},{0.183f,0.499f},
        {0.181f,0.51f},{0.19f,0.523f},{0.187f,0.539f},{0.167f,0.551f},
        {0.159f,0.576f},{0.144f,0.659f},{0.141f,0.793f},{0.144f,0.807f},
        {0.165f,0.816f},{0.168f,0.831f},{0.161f,0.844f},{0.149f,0.847f},
        {0.149f,0.854f},{0.166f,0.864f},{0.175f,0.887f},{0.17f,0.906f},
        {0.149f,0.914f},{0.149f,0.919f},{0.162f,0.926f},{0.164f,0.941f},
        {0.142f,0.955f},{0.14f,0.982f},{0.144f,1.084f},{0.16f,1.148f},
        {0.175f,1.164f},{0.19f,1.175f},{0.191f,1.192f},{0.185f,1.204f},
        {0.21f,1.209f},{0.212f,1.233f},{0.202f,1.243f}},ash,40);
    lotus(stone,1.234f,1.37f,0.192f,0.355f,ash,12);
    turn(stone,mid,{{0.335f,1.354f},{0.392f,1.369f},{0.397f,1.389f},{0.351f,1.413f}},ash,48);
    stone.roundedBox(place(up(1.442f),{0.855f,0.109f,0.855f}),ash,0.017f,3);
    stone.roundedBox(place(up(1.506f),{0.723f,0.048f,0.723f}),ash*0.73f,0.008f);
    stone.roundedBox(place(up(1.543f),{0.658f,0.073f,0.658f}),ash,0.018f);
}

void fireBox(Geometry& stone,Geometry& bronze,Geometry& shade) {
    const vec3 umber=color(0x26221d);
    const vec3 trim=color(0x916e42);
    stone.edgeRadius=0.014f;
    bronze.edgeRadius=0.0017f;
    bronze.edgeSegments=1;
    shade.box(up(1.795f),{0.473f,0.46f,0.473f},vec3(1));
    for(float y:{1.584f,2.002f}) {
        bronze.box(up(y),{0.613f,0.022f,0.613f},darkBronze);
        bronze.box(up(y),{0.633f,0.005f,0.633f},trim);
    }
    for(int side=0;side<4;side++) {
        float a=side*pi*0.5f;
        vec3 front(std::sin(a),0,std::cos(a)),right(front.z,0,-front.x);
        vec3 center=up(1.793f)+front*0.254f;
        auto square=[&](float x,float y,float w,float h,vec3 col) {
            bronze.box(place(center+right*x+up(y),{w,h,0.015f},a),col);
        };
        vec3 post=(front+right)*0.269f;
        stone.box(post+up(1.791f),{0.086f,0.538f,0.086f},ash);
        for(float h:{1.615f,1.974f}) {
            stone.box(post+up(h),{0.108f,0.063f,0.108f},ash*0.87f);
            bronze.box(post+up(h<1.8f?h+0.036f:h-0.036f),{0.096f,0.013f,0.096f},darkBronze);
        }
        for(float s:{-1.f,1.f}) {
            square(s*0.217f,0,0.023f,0.42f,umber);
            square(s*0.161f,0,0.011f,0.417f,umber);
            square(0,s*0.145f,0.442f,0.011f,umber);
            square(0,s*0.193f,0.46f,0.015f,umber);
            square(0,s*0.171f,0.007f,0.049f,darkBronze);
            square(s*0.186f,0,0.049f,0.007f,darkBronze);
            for(float t:{-1.f,1.f}) {
                auto end=center+front*0.01f+right*(0.162f*s)+up(t*0.145f);
                bronze.cylinder(end-front*0.006f,end+front*0.005f,0.011f,0.007f,trim,12);
            }
        }
        // A moon window within a square frame. The stylized petals are
        // formed by half-circles whose ends meet at the inner roundel.
        auto wire=[&](vec3 p,float angle,float sweep,float radius,float width,vec3 col,int slices) {
            std::vector<vec4> line;
            for(int i=0;i<=slices;i++) {
                float b=angle+sweep*float(i)/slices;
                line.emplace_back(p+radius*(right*std::cos(b)+up(std::sin(b))),width);
            }
            bronze.tube(line,col,6);
        };
        wire(center,0,2*pi,0.15f,0.007f,darkBronze,40);
        wire(center+front*0.006f,0,2*pi,0.145f,0.0022f,trim,40);
        for(int i=0;i<8;i++) {
            float b=(i+0.5f)*pi*0.25f;
            vec3 p=center+0.138f*(right*std::cos(b)+up(std::sin(b)));
            wire(p,b+pi*0.5f,pi,0.053f,0.0035f,darkBronze,12);
        }
    }
    stone.box(up(2.036f),{0.654f,0.071f,0.654f},ash);
    stone.box(up(2.078f),{0.745f,0.041f,0.745f},ash*0.77f);
}

struct Roof {
    Noise noise;
    vec3 position(float angle,float u,float v) const {
        vec3 d(std::sin(angle),0,std::cos(angle)),right(d.z,0,-d.x);
        float size=glm::mix(0.558f,0.092f,v);
        float h=2.157f+0.286f*std::pow(v,1.68f)+0.112f*sq(sq(u))*sq(1-v);
        vec3 p=(d+right*u)*size;
        float worn=noise.fbm(xz(p)*9.3f,4);
        return p+up(h+0.008f*worn);
    }
    float cover(vec2 p) const {
        float b=noise.fbm(p*5.13f,5,0.6f);
        float r=noise.fbm(p*29.6f,3);
        return glm::smoothstep(-0.2f,0.25f,b+0.39f*r+0.11f);
    }
    vec3 top(float angle,float u,float v) const {
        auto p=position(angle,u,v);
        float height=cover(xz(p));
        p.y+=0.031f*height+0.007f*height*noise.fbm(xz(p)*54.7f,4);
        return p;
    }
    void sculpt(Geometry& roof,Geometry& moss,Random& rng) const {
        constexpr int across=64, depth=28;
        for(int side=0;side<4;side++) {
            float angle=side*pi*0.5f;
            for(int j=0;j<=depth;j++) for(int i=0;i<=across;i++) {
                float u=2.f*i/across-1,v=float(j)/depth;
                auto p=top(angle,u,v);
                float amount=cover(xz(p));
                float light=noise.fbm(xz(p)*9.83f,5)*0.54f;
                vec3 green=mixColor(0x313e1a,0x89913a,0.55f+light);
                auto k=roof.vertex({p,up(1),{u,v},vec4(glm::mix(ash*0.89f,green,amount),1)});
                if(i && j) roof.quad(k-across-2,k-across-1,k,k-1);
            }
            // The weathered rim is undercut twice before it meets the soffit.
            std::vector<vec3> outer;
            for(int i=0;i<=across;i++) {
                float u=2.f*i/across-1;
                auto p=top(angle,u,0);
                vec3 foot=p-up(0.07f);
                foot.y=position(angle,u,0).y-0.071f;
                vec3 d=glm::normalize(vec3(p.x,0,p.z));
                vec3 inner=position(angle,u,0.40f)-up(0.129f);
                std::array<vec3,9> points{
                   p,foot+up(0.059f),foot+up(0.047f)+d*0.012f,foot+up(0.032f)+d*0.01f,
                   foot+up(0.02f),foot-d*0.014f,foot-d*0.046f,inner,up(2.069f)+0.5f*d*0.46f
                };
                std::vector<vec3> next;
                for(size_t j=0;j<points.size();j++) {
                    next.push_back(points[j]);
                    if(i && j) {
                        vec3 tint=ash*(j==1?0.72f:j==4?0.63f:0.92f);
                        roof.face(outer[j-1],outer[j],points[j],points[j-1],tint);
                    }
                }
                outer=std::move(next);
            }
            // Short curved shoots and cushion silhouettes catch the grazing
            // light at the eave. Individual spores break the edge of the moss.
            for(int i=0;i<950;i++) {
                float u=rng.range(-1,1),v=sq(rng.unit());
                vec3 p=top(angle,u,v);
                float density=cover(xz(p));
                if(rng.unit()>density || density<0.44f) continue;
                vec3 col=mixColor(0x394719,0x979d3c,rng.unit());
                auto r=rng.range(0.41f,1.f);
                if(i%6==0) moss.sphere(place(p-up(0.004f),vec3(0.027f,0.019f,0.023f)*r),col,7,4);
                for(int k=0;k<4;k++) {
                    vec3 a=p+0.007f*rng.direction()-up(0.003f);
                    vec3 b=a+(up(0.023f)+rng.direction()*0.011f)*r;
                    vec3 across=glm::normalize(glm::cross(b-a,rng.direction()))*rng.range(0.001f,0.004f);
                    vec3 normal=glm::normalize(glm::cross(across,b-a)+up(0.01f*glm::length(across)));
                    auto idx=moss.vertex({a-across,normal,{0,0},vec4(col*0.57f,1)});
                    moss.vertex({a+across,normal,{1,0},vec4(col*0.61f,1)});
                    moss.vertex({b,normal,{0.5f,1},vec4(col*1.32f,1)});
                    moss.triangle(idx,idx+1,idx+2);
                }
                if(i%17==0) {
                    vec3 tip=p+up(rng.range(0.034f,0.061f))+rng.direction()*0.017f;
                    moss.cylinder(p-up(0.004f),tip,0.0011f,0.00065f,color(0x955322),4,false);
                    moss.sphere(place(tip,{0.0019f,0.0041f,0.0019f}),color(0xbb7038),5,3);
                }
            }
        }
    }
};
} // namespace
void carvedLantern(World& world,const mat4& base,uint32_t seed) {
    Geometry column,stone,roof,shade,bronze,moss;
    Random rng(seed);
    pedestal(column);
    fireBox(stone,bronze,shade);
    Roof{Noise(seed+703u)}.sculpt(roof,moss,rng);
    turn(column,vec3(0),{{0.105f,2.392f},{0.155f,2.421f},{0.168f,2.455f},
        {0.158f,2.474f},{0.099f,2.485f}},ash,36);
    lotus(column,2.468f,2.542f,0.098f,0.113f,ash,8);
    turn(column,vec3(0),{{0.109f,2.531f},{0.117f,2.546f},{0.127f,2.568f},
        {0.131f,2.594f},{0.127f,2.623f},{0.117f,2.647f},{0.096f,2.676f},
        {0.053f,2.711f},{0.027f,2.739f},{0.011f,2.77f},{0.001f,2.783f}},ash,40);
    roof.mesh.computeNormals();
    column.mesh.computeNormals();
    world.add(stone,world.granite,base);
    world.add(column,world.granite,base);
    world.add(roof,world.granite,base);
    world.add(shade,world.lamps,base,false);
    world.add(bronze,world.metal,base);
    world.add(moss,world.moss,base);
}
} // namespace valley::craft
