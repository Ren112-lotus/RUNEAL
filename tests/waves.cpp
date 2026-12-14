#include <runeal/tracing.hpp>
#include "trace/wave_field.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace runeal;
using namespace runeal::tracing;
namespace {
void check(bool ok,const char* what) {
    if(!ok) throw std::runtime_error(what);
}
}

int main(int argc,char** argv) try {
    WaveField maps;
    Scene world;
    world.sky.sunDirection={0.35f,0.89f,-0.18f};
    world.sky.sunRadius=0.008f;
    world.water.enabled=true;
    world.water.waves=0.64f;
    world.time=2.718;
    std::array<Instance,69> rafts{};
    for(size_t i=0;i<rafts.size();i++) {
        rafts[i].world=place({float(i)*0.59f,0,0.62f},vec3(2,3,4),0.74f);
        rafts[i].model.waterlineRadius=i==0?0:0.22f;
    }
    auto initial=rafts;
    maps.bake(world,true,rafts);
    check(rafts[0].world==initial[0].world,"Anchored object moved");
    float variation=0;
    for(size_t i=1;i<rafts.size();i++) {
        auto& m=rafts[i].world;
        check(std::abs(glm::determinant(glm::mat3(m))-24)<0.0001f &&
              std::abs(glm::dot(m[0],m[1]))<0.0001f,"Floating object changed shape");
        check(std::abs(m[3].y)<0.29f && m[3].x==initial[i].world[3].x,"Invalid floating pose");
        variation+=std::abs(m[3].y);
    }
    check(variation>0.002f,"No pose responds to water displacement");
    check(!maps.slopes.empty(),"Missing spectral maps");
    constexpr unsigned n=waveResolution;
    constexpr float period[]={47.04f,6.72f,0.96f};
    for(unsigned i=0;i<waveBands;i++) {
        double variance=0,mean=0,xy=0,xx=0,yy=0;
        for(unsigned y=0;y<n;y++) for(unsigned x=0;x<n;x++) {
            vec2 uv=(vec2(x,y)+0.5f)/float(n);
            vec4 v=maps.sample(uv,i,0);
            check(std::isfinite(glm::length(v)),"Non-finite wave field");
            mean+=v.z;
            variance+=v.x*v.x+v.y*v.y;
            vec2 offset(1.f/n,0);
            float dx=(maps.sample(uv+offset,i,0).z-maps.sample(uv-offset,i,0).z)*n/(2*period[i]);
            xy+=dx*v.x;
            xx+=dx*dx;
            yy+=v.x*v.x;
        }
        mean/=n*n;
        variance/=n*n;
        double correlation=xy/std::sqrt(xx*yy);
        std::cout<<"Wave band "<<i<<" RMS slope "<<std::sqrt(variance)
                 <<" mean height "<<mean<<" slope correlation "<<correlation<<"\n";
        check(std::abs(mean)<1.e-5,"Nonzero DC component");
        check(variance>1.e-5 && variance<0.1,"Unexpected RMS slope");
        check(correlation>0.98,"FFT gradient disagrees with height field");
        vec4 s=maps.sample({-0.25f,1.25f},i,2.75f);
        check(glm::length(s-maps.sample({0.75f,0.25f},i,2.75f))<0.0002f,"Visible texture seam");
    }
    for(unsigned layer=0;layer<focusPlanes;layer++) {
        double mean=0,variance=0;
        for(size_t j=0;j<n*n;j++) {
            float amount=maps.irradiance[layer*n*n+j];
            check(std::isfinite(amount) && amount>=0,"Bad photon count");
            mean+=amount;
            variance+=(amount-1)*(amount-1);
        }
        mean/=n*n;
        variance/=n*n;
        if(layer%4==0) std::cout<<"Depth "<<(layer+1)*0.225f<<" mean flux "<<mean
                                 <<" standard deviation "<<std::sqrt(variance)<<"\n";
        check(std::abs(mean-1)<0.009,"Caustic transport lost energy");
        check(variance>0.0001,"No focusing");
    }
    if(argc==2) {
        Image debug{n*2,n,std::vector<uint8_t>(8*n*n,255)};
        for(unsigned y=0;y<n;y++) for(unsigned x=0;x<n;x++) {
            vec2 uv=(vec2(x,y)+0.5f)/float(n);
            vec4 slope=maps.sample(uv,0,0);
            vec3 normal=glm::normalize(vec3(-slope.x*8.f,1,-slope.y*8.f));
            vec3 c=normal*0.5f+0.5f;
            float focus=std::clamp(maps.flux(uv,4)*0.5f,0.f,1.f);
            auto j=(2*n*y+x)*4;
            for(int k=0;k<3;k++) {
                debug.rgba[j+k]=uint8_t(255*c[k]);
                debug.rgba[j+n*4+k]=uint8_t(255*focus);
            }
        }
        debug.write(argv[1]);
    }
    world.water.windVelocity={0,0};
    rafts=initial;
    maps.bake(world,true,rafts);
    check(rafts[68].world==initial[68].world,"Object moved on flat water");
    check(maps.sample({0.35f,0.77f},0,0)==vec4(0) && maps.flux({0,0},4)==1,
          "Calm water should be flat with uniform flux");
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<"\n";
    return 1;
}
