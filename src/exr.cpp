#include "exr.hpp"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <stdexcept>

#define TINYEXR_USE_MINIZ 0
#define TINYEXR_USE_STB_ZLIB 1
#define TINYEXR_IMPLEMENTATION
#include <tinyexr.h>

namespace runeal::exr {
namespace {
struct Message {
    const char* error=nullptr;
    ~Message() {if(error) FreeEXRErrorMessage(error);}
    void check(int code) const {
        if(code!=TINYEXR_SUCCESS)
            throw std::runtime_error(error?std::string("OpenEXR: ")+error:"OpenEXR operation failed");
    }
};
struct Reader {
    EXRHeader header;
    EXRImage image;
    Reader() {InitEXRHeader(&header);InitEXRImage(&image);}
    ~Reader() {FreeEXRImage(&image);FreeEXRHeader(&header);}
};

constexpr int half=TINYEXR_PIXELTYPE_HALF;
constexpr int real=TINYEXR_PIXELTYPE_FLOAT;
struct Channel {
    std::string name;
    int format;
    std::vector<float> plane;
};

void rgb(std::vector<Channel>& channels,std::string_view layer,std::span<const vec3> pixels,
         int format,const char* suffix="RGB") {
    for(unsigned c=0;c<3;c++) {
        auto& item=channels.emplace_back(Channel{std::string(layer)+suffix[c],format,{}});
        item.plane.reserve(pixels.size());
        for(auto v:pixels) item.plane.push_back(v[c]);
    }
}

void encode(const std::filesystem::path& path,unsigned width,unsigned height,std::vector<Channel>& channels) {
    std::sort(channels.begin(),channels.end(),[](auto& a,auto& b){return a.name<b.name;});
    EXRHeader header;
    EXRImage image;
    InitEXRHeader(&header);
    InitEXRImage(&image);
    header.compression_type=TINYEXR_COMPRESSIONTYPE_ZIP;
    image.width=int(width);
    image.height=int(height);
    header.num_channels=image.num_channels=int(channels.size());
    std::vector<EXRChannelInfo> descriptions(channels.size());
    std::vector<int> input(channels.size(),real),format(channels.size());
    std::vector<unsigned char*> data(channels.size());
    for(size_t i=0;i<channels.size();i++) {
        auto& item=channels[i];
        if(item.plane.size()!=size_t(width)*height || item.name.size()>=sizeof(descriptions[i].name))
            throw std::invalid_argument("Invalid EXR channel");
        std::memcpy(descriptions[i].name,item.name.c_str(),item.name.size()+1);
        descriptions[i].x_sampling=descriptions[i].y_sampling=1;
        descriptions[i].pixel_type=real;
        format[i]=item.format;
        data[i]=reinterpret_cast<unsigned char*>(item.plane.data());
    }
    header.channels=descriptions.data();
    header.pixel_types=input.data();
    header.requested_pixel_types=format.data();
    image.images=data.data();
    unsigned char* encoded=nullptr;
    Message msg;
    size_t bytes=SaveEXRImageToMemory(&image,&header,&encoded,&msg.error);
    std::unique_ptr<unsigned char,decltype(&std::free)> hold(encoded,std::free);
    if(!bytes || !encoded) msg.check(-1);
    if(path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
    std::ofstream file(path,std::ios::binary);
    file.write(reinterpret_cast<const char*>(encoded),std::streamsize(bytes));
    file.close();
    if(!file) throw std::runtime_error("Cannot write EXR: "+path.string());
}
} // namespace

Panorama decode(std::span<const uint8_t> bytes) {
    Reader reader;
    Message msg;
    EXRVersion version;
    msg.check(ParseEXRVersionFromMemory(&version,bytes.data(),bytes.size()));
    if(version.tiled || version.non_image || version.multipart)
        throw std::invalid_argument("Expected a single-part scanline EXR");
    auto& header=reader.header;
    msg.check(ParseEXRHeaderFromMemory(&header,&version,bytes.data(),bytes.size(),&msg.error));
    auto& box=header.data_window;
    int64_t w=int64_t(box.max_x)-box.min_x+1,h=int64_t(box.max_y)-box.min_y+1;
    if(w!=2*h || h<1 || h>8192 || header.num_channels<3 || header.num_channels>64 ||
       w*h*header.num_channels>int64_t(1)<<30)
        throw std::invalid_argument("Invalid EXR panorama dimensions");
    std::array<int,4> index{-1,-1,-1,-1};
    for(int i=0;i<header.num_channels;i++) {
        if(header.channels[i].x_sampling!=1 || header.channels[i].y_sampling!=1)
            throw std::invalid_argument("Subsampled EXR layers are not supported");
        std::string_view name(header.channels[i].name);
        if(name=="R") index[0]=i;
        if(name=="G") index[1]=i;
        if(name=="B") index[2]=i;
        if(name=="cloud.T") index[3]=i;
        if(header.pixel_types[i]==half) header.requested_pixel_types[i]=real;
    }
    for(int c=0;c<4;c++) {
        if(index[c]==-1 && c==3) continue;
        if(index[c]==-1 || header.requested_pixel_types[index[c]]!=real)
            throw std::invalid_argument("Expected half or float EXR RGB channels");
    }
    auto& image=reader.image;
    msg.check(LoadEXRImageFromMemory(&image,&header,bytes.data(),bytes.size(),&msg.error));
    if(image.width!=w || image.height!=h || !image.images)
        throw std::runtime_error("Invalid EXR pixel payload");
    Panorama result{uint32_t(w),uint32_t(h)};
    auto load=[&](int c,size_t i) {
        return reinterpret_cast<const float*>(image.images[index[c]])[i];
    };
    result.pixels.resize(size_t(w)*h);
    if(index[3]!=-1) result.transmittance.resize(result.pixels.size());
    for(size_t i=0;i<result.pixels.size();i++) {
        for(int c=0;c<3;c++) result.pixels[i][c]=std::clamp(load(c,i),0.f,65504.f);
        if(index[3]!=-1) result.transmittance[i]=load(3,i);
    }
    result.validate();
    return result;
}

void save(const std::filesystem::path& path,const Panorama& sky) {
    std::vector<Channel> channels;
    rgb(channels,"",sky.pixels,half);
    if(!sky.transmittance.empty()) channels.push_back({"cloud.T",half,sky.transmittance});
    encode(path,sky.width,sky.height,channels);
}
void save(const std::filesystem::path& path,const Film& film,std::span<const vec3> colour) {
    std::vector<Channel> channels;
    rgb(channels,"",colour,real);
    rgb(channels,"albedo.",film.albedo,half);
    rgb(channels,"N.",film.normal,half,"XYZ");
    channels.push_back({"Z",real,film.depth});
    encode(path,film.size.width,film.size.height,channels);
}
} // namespace runeal::exr

