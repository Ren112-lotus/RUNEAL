#include "shared.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <fstream>
#include <stdexcept>
#if RUNEAL_OIDN
#include <OpenImageDenoise/oidn.hpp>
#endif

namespace runeal {
namespace {
constexpr std::array<char,8> magic{'R','U','N','F','I','L','M','2'};
static_assert(sizeof(vec3)==3*sizeof(float));
static_assert(std::endian::native==std::endian::little);

void check(const Film& f) {
    size_t n=size_t(f.size.width)*f.size.height;
    if(!n || f.size.width>16384 || f.size.height>16384 || !f.samples ||
       f.radiance.size()!=n || f.albedo.size()!=n || f.normal.size()!=n || f.depth.size()!=n)
        throw std::invalid_argument("Invalid film dimensions");
    auto full=f.fullSize();
    if(full.width>16384 || full.height>16384 || full.width<f.size.width || full.height<f.size.height ||
       f.origin.x>full.width-f.size.width || f.origin.y>full.height-f.size.height ||
       f.samples>UINT32_MAX-f.firstSample)
        throw std::invalid_argument("Invalid film crop or sample range");
    auto finite=[](vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);};
    for(size_t i=0;i<n;i++)
        if(!finite(f.radiance[i]) || !finite(f.albedo[i]) || !finite(f.normal[i]) ||
           !(f.depth[i]>=0 && std::isfinite(f.depth[i])))
            throw std::invalid_argument("Non-finite film data");
}
float square(float x) {return x*x;}
float dist2(vec3 p) {return glm::dot(p,p);}
std::vector<vec3> wavelet(const Film& film) {
    // Undecimated à-trous transform, weighted by colour, path guides and
    // relative depth. All taps come from the previous scale, never in place.
    auto src=film.radiance;
    std::vector<vec3> dst(src.size());
    auto [w,h]=film.size;
    constexpr float kernel[5]={1,4,6,4,1};
    auto luma=[](vec3 c){return glm::dot(c,vec3(0.2126f,0.7152f,0.0722f));};
    for(int stride:{1,2,4,8}) {
        float variance=(1.0f+5.f/std::sqrt(float(film.samples)))/std::sqrt(float(stride));
        for(int y=0;y<int(h);y++) for(int x=0;x<int(w);x++) {
            size_t i=size_t(y)*w+x;
            float l=luma(src[i]);
            vec3 sum(0);
            float total=0;
            for(int dy=-2;dy<=2;dy++) for(int dx=-2;dx<=2;dx++) {
                int yy=y+stride*dy,xx=x+stride*dx;
                if(yy<0 || xx<0 || yy>=int(h) || xx>=int(w)) continue;
                size_t j=size_t(yy)*w+xx;
                float z=(film.depth[j]-film.depth[i])/(0.01f+0.035f*film.depth[i]*stride);
                float geom=dist2(film.normal[j]-film.normal[i])*5.5f+
                        dist2(film.albedo[j]-film.albedo[i])*15.f+z*z;
                if(geom>12.f) continue;
                float brightness=(luma(src[j])-l)/(variance*(0.055f+l));
                float weight=kernel[dx+2]*kernel[dy+2]*std::exp(-geom-square(brightness));
                sum+=src[j]*weight;
                total+=weight;
            }
            dst[i]=sum/total;
        }
        std::swap(src,dst);
    }
    return src;
}
#if RUNEAL_OIDN
std::vector<vec3> denoise(const Film& film,bool prefilter) {
    std::vector<vec3> dst(film.radiance.size());
    auto device=oidn::newDevice(oidn::DeviceType::CPU);
    if(!device) throw std::runtime_error("Cannot create OIDN device");
    auto verify=[&](){
        const char* msg=nullptr;
        if(device.getError(msg)!=oidn::Error::None)
            throw std::runtime_error(std::string("Open Image Denoise: ")+(msg?msg:"unknown error"));
    };
    device.commit();
    verify();
    auto bind=[&](oidn::FilterRef& target,const char* name,const std::vector<vec3>& src) {
        // The C API has no const overload. Only the distinct 'output' binding is writable.
        target.setImage(name,const_cast<vec3*>(src.data()),oidn::Format::Float3,
                        film.size.width,film.size.height);
    };
    // A sample of the albedo or normal is also a sample of visibility
    // through the lens. Clean those estimates separately before using
    // them as high-confidence edges for the radiance reconstruction.
    auto guide=[&](const char* channel,const std::vector<vec3>& src) {
        std::vector<vec3> out(src.size());
        auto aux=device.newFilter("RT");
        verify();
        bind(aux,channel,src);
        bind(aux,"output",out);
        aux.set("quality",oidn::Quality::High);
        aux.commit();
        verify();
        aux.execute();
        verify();
        return out;
    };
    std::vector<vec3> albedo,normal;
    if(prefilter) {
        albedo=guide("albedo",film.albedo);
        normal=guide("normal",film.normal);
    }
    auto filter=device.newFilter("RT");
    verify();
    bind(filter,"color",film.radiance);
    bind(filter,"albedo",prefilter?albedo:film.albedo);
    bind(filter,"normal",prefilter?normal:film.normal);
    bind(filter,"output",dst);
    filter.set("hdr",true);
    filter.set("cleanAux",prefilter);
    filter.set("quality",oidn::Quality::High);
    filter.commit();
    verify();
    filter.execute();
    verify();
    return dst;
}
#endif
} // namespace

bool Film::supportsOIDN() {
#if RUNEAL_OIDN
    return true;
#else
    return false;
#endif
}
std::vector<vec3> Film::filter(Denoiser method) const {
    check(*this);
    if(method==Denoiser::Automatic) method=supportsOIDN()?Denoiser::OpenImageDenoise:Denoiser::Wavelet;
    if(method==Denoiser::None) return radiance;
    if(method==Denoiser::Wavelet) return wavelet(*this);
#if RUNEAL_OIDN
    return denoise(*this,method!=Denoiser::OpenImageDenoiseFast);
#else
    throw std::runtime_error("OIDN disabled. Configure with -DRUNEAL_OIDN=ON and Open Image Denoise 2.");
#endif
}
void Film::accumulate(const Film& extra) {
    check(*this);
    check(extra);
    if(size!=extra.size || fullSize()!=extra.fullSize() || origin!=extra.origin ||
       uint64_t(samples)+extra.samples+std::min(firstSample,extra.firstSample)>UINT32_MAX)
        throw std::invalid_argument("Incompatible films");
    if(sequence && extra.sequence) {
        if(sequence!=extra.sequence) throw std::invalid_argument("Different scenes or camera settings");
        if(firstSample+samples!=extra.firstSample && extra.firstSample+extra.samples!=firstSample)
            throw std::invalid_argument("Expected adjoining, non-overlapping sample ranges");
    }
    float weight=float(extra.samples)/float(samples+extra.samples);
    for(size_t i=0;i<radiance.size();++i) {
        radiance[i]=glm::mix(radiance[i],extra.radiance[i],weight);
        albedo[i]=glm::mix(albedo[i],extra.albedo[i],weight);
        normal[i]=glm::mix(normal[i],extra.normal[i],weight);
        depth[i]=glm::mix(depth[i],extra.depth[i],weight);
    }
    samples+=extra.samples;
    firstSample=std::min(firstSample,extra.firstSample);
    if(!extra.sequence) sequence=0;
}
void Film::save(const std::filesystem::path& path) const {
    check(*this);
    if(path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path,std::ios::binary);
    auto write=[&](const auto& v) {
        out.write(reinterpret_cast<const char*>(v.data()),std::streamsize(v.size()*sizeof(v[0])));
    };
    write(magic);
    write(std::array{size.width,size.height,samples});
    write(std::array{origin.x,origin.y,gate.width,gate.height,firstSample});
    write(std::array{sequence});
    write(radiance);
    write(albedo);
    write(normal);
    write(depth);
    out.close();
    if(!out) throw std::runtime_error("Cannot write film: "+path.string());
}
Film Film::load(const std::filesystem::path& path) {
    std::ifstream in(path,std::ios::binary|std::ios::ate);
    auto bytes=in.tellg();
    in.seekg(0);
    auto read=[&](auto& v) {
        in.read(reinterpret_cast<char*>(v.data()),std::streamsize(v.size()*sizeof(v[0])));
        if(!in) throw std::runtime_error("Cannot read film: "+path.string());
    };
    std::array<char,8> header{};
    std::array<uint32_t,3> info{};
    read(header);
    read(info);
    auto [w,h,n]=info;
    auto legacy=magic;
    legacy.back()='1';
    if((header!=magic && header!=legacy) || !n || !w || !h || w>16384 || h>16384 ||
       bytes!=std::streamoff((header==magic?48:20)+uint64_t(w)*h*40))
        throw std::runtime_error("Invalid film header or length");
    auto film=tracing::allocateFilm({w,h});
    film.samples=n;
    if(header==magic) {
        std::array<uint32_t,5> data{};
        std::array<uint64_t,1> signature{};
        read(data);
        read(signature);
        film.origin={data[0],data[1]};
        film.gate={data[2],data[3]};
        film.firstSample=data[4];
        film.sequence=signature[0];
    }
    read(film.radiance);
    read(film.albedo);
    read(film.normal);
    read(film.depth);
    check(film);
    return film;
}
} // namespace runeal

