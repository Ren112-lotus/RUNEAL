#include "craft.hpp"
#include <algorithm>

namespace valley::craft {
namespace {
const vec3 lead=color(0x303b42), nickel=color(0x576368);
const vec3 gilt=color(0xefbd63),oxide=color(0x595247);
struct Slope {
    vec3 front,across;
    float base,radius,inner,rise;
    vec3 point(float u,float v) const {
        float curl=sq(sq(u))*sq(v);
        float width=glm::mix(inner,radius,v)+0.14f*curl;
        float y=base+rise*sq(1-v)+curl*radius*0.116f;
        return (front+across*u)*width+up(y);
    }
    vec3 along(float u,float v) const {
        return glm::normalize(point(u,v+0.001f)-point(u,v-0.001f));
    }
    vec3 side(float u,float v) const {
        return glm::normalize(point(u+0.001f,v)-point(u-0.001f,v));
    }
    vec3 normal(float u,float v) const {
        return glm::normalize(glm::cross(along(u,v),side(u,v)));
    }
    float width(float v) const {return glm::mix(inner/radius,1.f,v);}
};


// Each run consists of concave pans and convex cover tiles, with a proud
// edge that casts a narrow shadow on the tile one course below. Height
// offsets are measured normal to the roof rather than in world vertical.
void course(Geometry& slate,const Slope& slope,float u0,float u1,float v0,float v1,
            vec3 tint,bool eave,bool rib) {
    const int steps=rib?10:6;
    for(int row=0;row<4;row++) {
        float t=row==0?0.f:row==1?0.979f:1.f;
        float v=glm::mix(v0,v1,t);
        float scale=slope.width(v);
        float lip=0.019f*t-(row==3?(eave?0.05f:0.032f):row==2?0.003f:0.f);
        float radius=0.058f*scale*(1.0f+0.11f*t);
        vec3 ribNormal=slope.normal(u0,v);
        vec3 ribSide=glm::normalize(glm::cross(ribNormal,slope.along(u0,v)));
        for(int k=0;k<=steps;k++) {
            float s=float(k)/steps;
            vec3 p,n;
            if(rib) {
                float a=pi*(s-0.5f);
                n=std::cos(a)*ribNormal+std::sin(a)*ribSide;
                p=slope.point(u0,v)+n*radius+ribNormal*(lip+0.027f*scale);
            } else {
                float u=glm::mix(u0,u1,s),d=s*2-1;
                vec3 axis=slope.normal(u,v);
                p=slope.point(u,v)+axis*(0.032f*sq(d)*scale+lip);
                n=glm::normalize(axis-slope.side(u,v)*(0.45f*d));
            }
            if(row==2) n=glm::normalize(n+slope.along(u0,v)*0.34f);
            if(row==3) n=slope.along(u0,v);
            float brightness=(row==3?0.62f:1.f)*(rib?1.07f:1.0f);
            auto idx=slate.vertex({p,n,{s,t},vec4(tint*brightness,1)});
            if(k && row) slate.quad(idx-steps-2,idx-1,idx,idx-steps-1);
        }
    }
}

// The axial tile ends are sealed with an embossed three-comma swirl.
Mesh roundel() {
    Geometry g;
    vec3 outward(0,0,1);
    g.cylinder(outward*(-0.053f),outward*0.004f,0.061f,0.074f,lead,24);
    g.cylinder(outward*0.003f,outward*0.009f,0.074f,0.071f,lead*1.21f,24);
    for(int ring=0;ring<2;ring++) {
        std::array<vec4,33> hoop;
        for(int i=0;i<=32;i++) {
            float a=i*pi/16;
            float r=ring?0.048f:0.066f;
            hoop[i]=vec4(r*std::cos(a),r*std::sin(a),0.010f,ring?0.0027f:0.0048f);
        }
        g.tube(hoop,nickel*0.85f,5);
    }
    for(int i=0;i<3;i++) {
        float a=i*2*pi/3;
        std::array<vec4,8> line;
        for(int j=0;j<8;j++) {
            float t=j/7.f;
            float b=a+t*1.7f;
            float r=0.020f+0.019f*t;
            line[j]=vec4(vec3(std::cos(b),std::sin(b),0)*r+outward*0.01f,
                         0.014f*(1.0f-t)+0.0016f);
        }
        g.sphere(place(vec3(line[0]),vec3(0.0156f)),nickel,8,5);
        g.tube(line,nickel,6);
    }
    return g.finish();
}

void clapper(Geometry& metal,Geometry& timber,vec3 p) {
    vec3 dark=color(0x7e6b45);
    // A bronze futaku with a flared mouth, a ring and a pierced pendant.
    metal.cylinder(p-up(0.33f),p,0.009f,0.009f,oxide,8);
    for(int i=0;i<4;i++) {
        std::array<vec4,17> loop;
        for(int j=0;j<=16;j++) {
            float a=j*pi/8;
            float x=std::cos(a)*0.019f;
            loop[j]=vec4(p+up(-0.302f-0.052f*i+std::sin(a)*0.035f)
                         +(i%2?vec3(x,0,0):vec3(0,0,x)),0.006f);
        }
        metal.tube(loop,brass*0.8f,6);
    }
    auto b=p-up(0.763f);
    turn(metal,b,{{0.006f,0.25f},{0.04f,0.244f},{0.06f,0.209f},{0.071f,0.114f},
        {0.092f,0.039f},{0.137f,0.003f},{0.143f,0.008f},{0.143f,0.025f},
        {0.122f,0.037f},{0.103f,0.059f},{0.084f,0.114f},{0.079f,0.215f},
        {0.061f,0.245f},{0.027f,0.266f},{0.008f,0.276f}},dark,24);
    for(auto profile:{vec3(0.056f,0.121f,0.108f),vec3(0.208f,0.087f,0.085f)})
        metal.cylinder(b+up(profile.x-0.006f),b+up(profile.x+0.006f),profile.y,profile.z,gilt,24);
    metal.cylinder(b-up(0.108f),b+up(0.158f),0.005f,0.007f,brass,8);
    metal.sphere(place(b-up(0.024f),vec3(0.029f)),oxide,10,6);
    for(int sign:{-1,1}) {
        vec3 dir(0.049f*sign,0,0.023f*sign);
        vec3 mid=b-up(0.179f);
        metal.beam(b-up(0.051f),mid+dir,{0.007f,0.015f},brass);
        metal.beam(mid+dir,mid-up(0.139f),{0.007f,0.015f},brass);
        timber.beam(mid+0.4f*dir+up(0.036f),mid+0.36f*dir-up(0.035f),{0.002f,0.038f},red);
    }
}

void hip(Geometry& slate,Geometry& timber,Geometry& metal,const Slope& s,const Mesh& cap) {
    vec3 out=glm::normalize(s.front+s.across),across=glm::cross(up(1),out);
    std::vector<vec3> hip,trim;
    for(int j=0;j<=40;j++) {
        float t=j/40.f;
        vec3 p=s.point(1,t);
        hip.push_back(p+up(0.076f));
        trim.push_back(p+up(0.162f));
    }
    auto tip=s.point(1,1);
    for(int j=1;j<=8;j++) {
        float t=j/8.f;
        vec3 p=tip+out*(0.207f*t)+up(0.106f*t+0.206f*sq(t));
        hip.push_back(p+up(0.071f));
        trim.push_back(p+up(0.16f));
    }
    slate.sweep(hip,moulding({0.222f,0.188f},0.027f),up(1),lead*0.86f);
    slate.sweep(trim,moulding({0.199f,0.099f},0.042f),up(1),nickel*0.61f);
    for(int j=1;j<22;j++) {
        float t=j/22.f;
        vec3 axis=s.along(1,t);
        vec3 p=s.point(1,t)+up(0.153f);
        slate.cylinder(p-0.017f*axis,p+0.003f*axis,0.108f,0.107f,lead,12);
    }
    vec3 p=hip.back();
    // Terminal facing forged as an upright ridge tile.
    mat4 transform(vec4(across*1.54f,0),vec4(up(1.54f),0),vec4(out,0),vec4(p+out*0.044f,1));
    slate.append(cap,transform,vec3(0.82f));
    metal.sphere(place(p+up(0.116f),{0.038f,0.061f,0.038f}),gilt,12,8);
    clapper(metal,timber,tip-up(0.117f)-out*0.087f);
}


void rafters(Geometry& timber,Geometry& slate,Geometry& metal,const Slope& slope,int columns) {
    auto fascia=[&](Geometry& g,float v,float offset,vec2 cross,float round,vec3 col) {
        std::vector<vec3> path;
        for(int i=0;i<=2*columns;i++)
            path.push_back(slope.point(float(i)/columns-1,v)+up(offset));
        g.sweep(path,moulding(cross,round),up(1),col);
    };
    fascia(slate,0.994f,-0.062f,{0.114f,0.116f},0.012f,lead*0.82f);
    fascia(timber,0.988f,-0.158f,{0.14f,0.113f},0.014f,red);
    fascia(timber,0.989f,-0.208f,{0.151f,0.021f},0.006f,cream);
    fascia(timber,0.857f,-0.32f,{0.137f,0.141f},0.013f,cherry);
    fascia(timber,0.863f,-0.37f,{0.127f,0.053f},0.006f,cream*0.93f);
    for(int i=0;i<columns;i++) {
        float u0=2.f*i/columns-1.f,u1=2.f*(i+1)/columns-1.f;
        auto underside=[&](float u,float v) {
            vec3 p=slope.point(u,v);
            p.y-=glm::mix(0.59f,0.201f,v);
            return p;
        };
        for(int k=0;k<8;k++) {
            float v0=k/8.f,v1=(k+1)/8.f;
            // A continuous roof below the courses closes the wedge at the
            // hip and the interior undercuts between adjacent rafters.
            slate.face(slope.point(u0,v0)-up(0.016f),slope.point(u0,v1)-up(0.016f),
                       slope.point(u1,v1)-up(0.016f),slope.point(u1,v0)-up(0.016f),lead*0.58f);
            timber.face(underside(u0,v0),underside(u1,v0),underside(u1,v1),
                        underside(u0,v1),lacquer*0.81f);
        }
        float u=0.5f*(u0+u1);
        for(int level=0;level<=1;level++) {
            auto p=underside(u,level?0.862f:0.989f)-up(level?0.169f:0.059f);
            auto q=underside(u,level?0.321f:0.691f)-up(level?0.289f:0.084f);
            vec3 dir=glm::normalize(p-q);
            vec2 size=level?vec2(0.139f,0.118f):vec2(0.111f,0.096f);
            timber.beam(q,p,size,level?red:cherry*1.26f);
            timber.beam(p-dir*0.03f,p+dir*0.013f,size*1.015f,cream);
            metal.cylinder(p+dir*0.01f,p+dir*0.018f,0.017f,0.012f,oxide,8);
        }
    }
}
void spire(Geometry& slate,Geometry& metal,float base,float width) {
    const int sides=36;
    auto p=up(base);
    slate.roundedBox(place(p-up(0.1f),{width*2.3f,0.32f,width*2.3f}),lead,0.028f);
    slate.roundedBox(place(p+up(0.083f),{width*1.88f,0.11f,width*1.88f}),nickel*0.71f,0.018f);
    turn(metal,p,{{0.462f,0.11f},{0.536f,0.15f},{0.528f,0.177f},{0.435f,0.191f},
        {0.421f,0.225f},{0.436f,0.275f},{0.526f,0.289f},{0.531f,0.326f},
        {0.439f,0.358f},{0.345f,0.462f},{0.25f,0.499f},{0.16f,0.538f}},brass,sides);
    metal.cylinder(p+up(0.482f),p+up(4.151f),0.144f,0.036f,brass,24);
    for(int i=0;i<9;i++) {
        float h=base+0.622f+0.254f*i;
        float radius=0.499f-0.032f*i;
        turn(metal,up(h),{{0.114f,-0.039f},{0.15f,-0.03f},{radius-0.06f,-0.022f},
            {radius,-0.019f},{radius+0.008f,0.004f},{radius,0.029f},
            {radius-0.056f,0.042f},{0.137f,0.049f},{0.115f,0.077f}},brass,sides);
        metal.cylinder(up(h+0.052f),up(h+0.108f),0.161f-i*0.006f,0.142f-i*0.007f,gilt,24);
        if(i%2==0) for(int j=0;j<8;j++) {
            float a=j*pi/4;
            vec3 bead=up(h)+vec3(std::cos(a),0,std::sin(a))*radius;
            metal.cylinder(bead-up(0.107f),bead,0.005f,0.005f,oxide,6);
            metal.cylinder(bead-up(0.141f),bead-up(0.092f),0.022f,0.009f,brass,8);
        }
    }
    for(int i=0;i<6;i++) {
        float angle=i*pi/3;
        auto dir=vec3(std::cos(angle),0,std::sin(angle));
        for(int ring=0;ring<2;ring++) {
            std::vector<vec4> curve;
            for(int j=0;j<=22;j++) {
                float t=j/22.f;
                float radial=std::sin(t*pi)*(ring?0.241f:0.144f);
                radial+=std::sin(t*pi*4.f)*0.024f;
                curve.emplace_back(p+up(2.852f+t*0.91f)+dir*radial,ring?0.022f:0.013f);
            }
            metal.tube(curve,gilt,8);
        }
    }
    turn(metal,p,{{0.044f,3.71f},{0.121f,3.79f},{0.14f,3.822f},{0.12f,3.854f},
        {0.088f,3.877f},{0.086f,3.909f},{0.14f,3.936f},{0.173f,4.021f},{0.164f,4.094f},
        {0.084f,4.19f},{0.037f,4.314f},{0.009f,4.557f},{0.001f,4.564f}},gilt,sides);
}
} // namespace
void tiledRoof(Geometry& slate,Geometry& timber,Geometry& metal,float y,float radius,
               float inner,bool top,uint32_t seed) {
    Random rng(seed);
    int columns=2*int(std::round(radius/0.29f));
    int rows=top?14:7;
    float rise=top?2.36f:0.25f;
    static const Mesh embossed=roundel();
    for(int side=0;side<4;side++) {
        float angle=side*pi*0.5f;
        vec3 f(std::sin(angle),0,std::cos(angle));
        Slope slope{f,{f.z,0,-f.x},y,radius,inner,rise};
        rafters(timber,slate,metal,slope,columns);
        for(int i=0;i<columns;i++) {
            float u0=2.f*i/columns-1,u1=2.f*(i+1)/columns-1;
            for(int j=0;j<rows;j++) {
                float v0=float(j)/rows,v1=(j+1.f)/rows;
                bool eave=j==rows-1;
                float overlap=eave?0.014f:rng.range(0.002f,0.005f);
                vec3 tile=mixColor(0x28363f,0x495b64,0.17f+rng.unit()*0.71f);
                course(slate,slope,u0,u1,v0,v1+overlap,tile,eave,false);
                if(i) course(slate,slope,u0,u1,v0,v1+overlap+0.003f,tile,eave,true);
            }
            if(i) {
                vec3 axis=slope.along(u0,1),normal=slope.normal(u0,1);
                vec3 right=glm::normalize(glm::cross(normal,axis));
                auto p=slope.point(u0,1.02f)+normal*0.031f;
                mat4 at(vec4(right,0),vec4(normal,0),vec4(axis,0),vec4(p,1));
                slate.append(embossed,at);
            }
        }
        hip(slate,timber,metal,slope,embossed);
    }
    if(top) spire(slate,metal,y+rise,inner);
}
} // namespace valley::craft

