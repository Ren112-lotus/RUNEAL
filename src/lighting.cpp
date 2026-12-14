#include <runeal/lighting.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/packing.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace runeal {
namespace {
constexpr float pi=glm::pi<float>();
vec3 toDirection(float longitude,float colatitude) {
    float r=std::sin(colatitude);
    return {std::sin(longitude)*r,std::cos(colatitude),-std::cos(longitude)*r};
}
template<class Read>
auto lookup(const Panorama& p,vec3 d,Read read) {
    float x=(std::atan2(d.x,-d.z)/(2*pi)+0.5f)*p.width-0.5f;
    float y=(std::acos(std::clamp(d.y,-1.f,1.f))/pi)*p.height-0.5f;
    int ix=int(std::floor(x)),iy=int(std::floor(y));
    auto at=[&](int x,int y) {
        unsigned u=unsigned((x+int(p.width))%int(p.width));
        unsigned v=unsigned(std::clamp(y,0,int(p.height)-1));
        return read(v*p.width+u);
    };
    return glm::mix(glm::mix(at(ix,iy),at(ix+1,iy),x-ix),
                    glm::mix(at(ix,iy+1),at(ix+1,iy+1),x-ix),y-iy);
}
vec3 bilinear(const Panorama& p,vec3 d) {
    return lookup(p,d,[&](size_t i){return p.pixels[i];});
}
std::array<float,9> basis(vec3 d) {
    return {1,d.x,d.y,d.z,d.x*d.y,d.y*d.z,d.z*d.x,3*d.y*d.y-1,d.x*d.x-d.z*d.z};
}
std::array<vec3,9> project(const Panorama& p) {
    // Combine both SH normalization factors with each band's cosine kernel.
    constexpr double k[]={1./4,1./2,1./2,1./2,15./16,15./16,15./16,5./64,15./64};
    std::array<glm::dvec3,9> sum{};
    for(unsigned y=0;y<p.height;++y) {
        double angle=glm::pi<double>()/p.height;
        double solidAngle=(std::cos(y*angle)-std::cos((y+1)*angle))*2*glm::pi<double>()/p.width;
        for(unsigned x=0;x<p.width;++x) {
            auto b=basis(toDirection(((x+0.5f)/p.width-0.5f)*2*pi,(y+0.5f)*pi/p.height));
            auto weighted=glm::dvec3(p.pixels[y*p.width+x])*solidAngle;
            for(unsigned i=0;i<9;i++) sum[i]+=weighted*double(b[i]);
        }
    }
    std::array<vec3,9> result{};
    for(unsigned i=0;i<9;i++) result[i]=vec3(sum[i]*(k[i]/glm::pi<double>()));
    return result;
}
Panorama downsample(const Panorama& p) {
    Panorama next{std::max(1u,p.width/2),std::max(1u,p.height/2),{}};
    next.pixels.reserve(size_t(next.width)*next.height);
    for(unsigned y=0;y<next.height;y++) {
        for(unsigned x=0;x<next.width;x++) {
            vec3 sum(0);
            float weight=0;
            for(unsigned j=y*p.height/next.height;j<(y+1)*p.height/next.height;j++) {
                float w=std::sin(pi*(j+0.5f)/p.height);
                for(unsigned i=x*p.width/next.width;i<(x+1)*p.width/next.width;i++) {
                    sum+=p.pixels[j*p.width+i]*w;
                    weight+=w;
                }
            }
            next.pixels.push_back(sum/weight);
        }
    }
    return next;
}
float radicalInverse(unsigned x) {
    float value=0;
    for(float f=0.5f;x;x>>=1,f*=0.5f) if(x&1) value+=f;
    return value;
}
struct Sample {vec3 direction; unsigned level;};
std::vector<Sample> kernel(float roughness,unsigned count,const std::vector<Panorama>& pyramid) {
    std::vector<Sample> taps;
    float a=roughness*roughness, a2=a*a;
    float pixelArea=2*pi*pi/(pyramid[0].width*pyramid[0].height);
    for(unsigned i=0;i<count;++i) {
        float phi=2*pi*(i+0.5f)/count;
        float u=radicalInverse(i);
        float m=std::sqrt((1-u)/(1+(a2-1)*u));
        float r=std::sqrt(std::max(0.f,1-m*m));
        vec3 halfway{r*std::cos(phi),r*std::sin(phi),m};
        vec3 light=2*m*halfway-vec3(0,0,1);
        if(light.z<=0) continue;
        // Importance sample GGX at V=N. Match the source footprint to each sample's PDF.
        float denom=m*m*(a2-1)+1;
        float pdf=a2/(4*pi*denom*denom);
        float lod=0.5f*std::log2(1/(count*pdf*pixelArea));
        taps.push_back({light,unsigned(std::clamp(lod+0.5f,0.f,float(pyramid.size()-1)))});
    }
    return taps;
}
} // namespace

void Panorama::validate() const {
    if(!height || width!=uint64_t(height)*2 || uint64_t(width)*height!=pixels.size() ||
       pixels.size()>UINT32_MAX)
        throw std::invalid_argument("Expected a 2:1 latitude-longitude panorama");
    if(!transmittance.empty() && transmittance.size()!=pixels.size())
        throw std::invalid_argument("Mismatched transmittance channel");
    for(float x:transmittance) if(!(x>=0 && x<=1))
        throw std::invalid_argument("Cloud transmittance outside 0..1");
    for(auto p:pixels) for(int i=0;i<3;i++)
        if(!(p[i]>=0 && p[i]<=65504.f))
            throw std::invalid_argument("Radiance outside the positive half-float range");
}
Panorama Panorama::generate(uint32_t height,const std::function<vec3(vec3)>& radiance) {
    if(!height || uint64_t(height)*height>UINT32_MAX/2)
        throw std::invalid_argument("Invalid panorama resolution");
    Panorama p{height*2,height,{}};
    p.pixels.reserve(size_t(p.width)*height);
    for(unsigned y=0;y<height;y++) for(unsigned x=0;x<p.width;x++) {
        vec3 d=toDirection(((x+0.5f)/p.width-0.5f)*2*pi,(y+0.5f)*pi/height);
        p.pixels.push_back(radiance(d));
    }
    p.validate();
    return p;
}
vec3 Panorama::sample(vec3 d) const {
    if(!height || !width || pixels.size()!=size_t(width)*height || !(glm::dot(d,d)>0))
        throw std::invalid_argument("Cannot sample this panorama");
    return bilinear(*this,glm::normalize(d));
}
vec4 Panorama::sampleSky(vec3 d) const {
    if(transmittance.empty()) return vec4(sample(d),1);
    if(!height || !width || pixels.size()!=size_t(width)*height ||
        transmittance.size()!=pixels.size() || !(glm::dot(d,d)>0))
        throw std::invalid_argument("Cannot sample this sky");
    return lookup(*this,glm::normalize(d),[&](size_t i) {
        return vec4(pixels[i],transmittance[i]);
    });
}
std::shared_ptr<const EnvironmentMap> EnvironmentMap::radiance(Panorama source) {
    source.validate();
    std::shared_ptr<EnvironmentMap> result(new EnvironmentMap);
    result->w=source.width;
    result->h=source.height;
    result->mips=1;
    result->sh=project(source);
    result->data.reserve(source.pixels.size()*4);
    result->weather=!source.transmittance.empty();
    for(size_t k=0;k<source.pixels.size();k++) {
        auto c=source.pixels[k];
        for(int i=0;i<3;i++) result->data.push_back(glm::packHalf1x16(c[i]));
        result->data.push_back(glm::packHalf1x16(result->weather?source.transmittance[k]:1.f));
    }
    return result;
}
EnvironmentMap::EnvironmentMap(Panorama source,unsigned samples):w(source.width),h(source.height) {
    source.validate();
    if(!samples) throw std::invalid_argument("GGX filter needs at least one sample");
    sh=project(source);
    std::vector<Panorama> pyramid;
    pyramid.push_back(std::move(source));
    while(pyramid.back().height>1) pyramid.push_back(downsample(pyramid.back()));
    // Very coarse levels of a latitude-longitude image would lose the horizon.
    mips=1;
    while(mips<pyramid.size() && mips<8 && pyramid[mips].height>=8) ++mips;
    weather=!pyramid[0].transmittance.empty();
    auto append=[&](vec3 c,float transmission=1.f) {
        for(int i=0;i<3;i++) data.push_back(glm::packHalf1x16(std::clamp(c[i],0.f,65504.f)));
        data.push_back(glm::packHalf1x16(transmission));
    };
    data.reserve(size_t(w)*h*4*4/3);
    for(size_t i=0;i<pyramid[0].pixels.size();i++)
        append(pyramid[0].pixels[i],weather?pyramid[0].transmittance[i]:1.f);
    for(unsigned level=1;level<mips;level++) {
        auto& p=pyramid[level];
        auto taps=kernel(float(level)/float(mips-1),samples,pyramid);
        for(unsigned y=0;y<p.height;++y) for(unsigned x=0;x<p.width;++x) {
            vec3 n=toDirection(((x+0.5f)/p.width-0.5f)*2*pi,(y+0.5f)*pi/p.height);
            vec3 tangent=glm::normalize(glm::cross(vec3(0,1,0),n));
            vec3 bitangent=glm::cross(n,tangent);
            vec3 color(0);
            float weight=0;
            for(auto [l,lod]:taps) {
                vec3 d=l.x*tangent+l.y*bitangent+l.z*n;
                color+=bilinear(pyramid[lod],d)*l.z;
                weight+=l.z;
            }
            append(color/weight);
        }
    }
}
vec3 EnvironmentMap::diffuse(vec3 normal) const {
    if(!(glm::dot(normal,normal)>0)) throw std::invalid_argument("Zero diffuse direction");
    auto b=basis(glm::normalize(normal));
    vec3 value(0);
    for(unsigned i=0;i<9;i++) value+=sh[i]*b[i];
    return glm::max(value,vec3(0));
}
} // namespace runeal
