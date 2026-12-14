#include <runeal/lighting.hpp>
#include <runeal/tracing.hpp>
#include "exr.hpp"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <stdexcept>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_HDR
#include <stb_image.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

namespace runeal {
void Image::validate() const {
    if(!width || !height || width>INT32_MAX/4 || height>INT32_MAX || uint64_t(width)*height*4!=rgba.size())
        throw std::invalid_argument("Expected an RGBA8 image");
}
namespace {
std::vector<uint8_t> read(const std::filesystem::path& path) {
    std::ifstream input(path,std::ios::binary|std::ios::ate);
    auto n=input.tellg();
    if(n<=0 || n>INT32_MAX) throw std::runtime_error("Cannot read image: "+path.string());
    std::vector<uint8_t> bytes(static_cast<size_t>(n));
    input.seekg(0);
    if(!input.read(reinterpret_cast<char*>(bytes.data()), n)) throw std::runtime_error("Truncated image");
    return bytes;
}
auto extension(const std::filesystem::path& path) {
    auto ext=path.extension().string();
    for(char& c:ext) c=char(std::tolower(static_cast<unsigned char>(c)));
    return ext;
}
void writeBytes(void* ctx,void* data,int n) {
    static_cast<std::ofstream*>(ctx)->write(static_cast<const char*>(data),n);
}
}
Image Image::load(const std::filesystem::path& path) {
    return decode(read(path));
}
Image Image::decode(std::span<const uint8_t> bytes) {
    if(bytes.empty() || bytes.size()>INT32_MAX) throw std::invalid_argument("Invalid image length");
    int w=0,h=0;
    std::unique_ptr<uint8_t,decltype(&stbi_image_free)> pixels(
        stbi_load_from_memory(bytes.data(),int(bytes.size()),&w,&h,nullptr,4),stbi_image_free);
    if(!pixels) throw std::runtime_error("Invalid PNG or JPEG");
    return {uint32_t(w),uint32_t(h),{pixels.get(),pixels.get()+size_t(w)*h*4}};
}
std::vector<uint8_t> Image::encodePng() const {
    validate();
    std::vector<uint8_t> bytes;
    auto append=[](void* ctx,void* data,int n) {
        auto& dst=*static_cast<std::vector<uint8_t>*>(ctx);
        auto* p=static_cast<uint8_t*>(data);
        dst.insert(dst.end(),p,p+n);
    };
    if(!stbi_write_png_to_func(append,&bytes,width,height,4,rgba.data(),width*4))
        throw std::runtime_error("Cannot encode PNG");
    return bytes;
}
void Image::write(const std::filesystem::path& path) const {
    validate();
    auto ext=extension(path);
    bool jpeg=ext==".jpg" || ext==".jpeg";
    if(!jpeg && ext!=".png") throw std::invalid_argument("Use .jpg or .png to save an image");
    if(path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
    std::ofstream file(path,std::ios::binary);
    int ok=jpeg?stbi_write_jpg_to_func(writeBytes,&file,width,height,4,rgba.data(),96)
               :stbi_write_png_to_func(writeBytes,&file,width,height,4,rgba.data(),width*4);
    file.close();
    if(!ok || !file) throw std::runtime_error("Cannot write image: "+path.string());
}
Panorama Panorama::load(const std::filesystem::path& path) {
    auto bytes=read(path);
    if(extension(path)==".exr") return exr::decode(bytes);
    int n=int(bytes.size());
    Panorama p;
    if(stbi_is_hdr_from_memory(bytes.data(),n)) {
        int w=0,h=0;
        std::unique_ptr<float,decltype(&stbi_image_free)> pixels(
            stbi_loadf_from_memory(bytes.data(),n,&w,&h,nullptr,3),stbi_image_free);
        if(!pixels) throw std::runtime_error("Invalid HDR image");
        p.width=uint32_t(w); p.height=uint32_t(h);
        p.pixels.reserve(size_t(w)*h);
        for(size_t i=0;i<size_t(w)*h*3;i+=3)
            p.pixels.emplace_back(pixels.get()[i],pixels.get()[i+1],pixels.get()[i+2]);
    } else {
        auto image=Image::decode(bytes);
        p.width=image.width; p.height=image.height;
        p.pixels.reserve(image.rgba.size()/4);
        for(size_t i=0;i<image.rgba.size();i+=4)
            p.pixels.push_back(srgb(vec3(image.rgba[i],image.rgba[i+1],image.rgba[i+2])/255.f));
    }
    p.validate();
    return p;
}
static void saveHDR(const std::filesystem::path& path,uint32_t width,uint32_t height,const std::vector<vec3>& pixels) {
    if(extension(path)!=".hdr") throw std::invalid_argument("Use .hdr to save radiance");
    if(path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
    std::ofstream file(path,std::ios::binary);
    static_assert(sizeof(vec3)==3*sizeof(float));
    int ok=stbi_write_hdr_to_func(writeBytes,&file,int(width),int(height),3,&pixels[0].x);
    file.close();
    if(!ok || !file) throw std::runtime_error("Cannot write HDR: "+path.string());
}
void Panorama::write(const std::filesystem::path& path) const {
    validate();
    if(extension(path)==".exr") return exr::save(path,*this);
    saveHDR(path,width,height,pixels);
}
void Film::writeHDR(const std::filesystem::path& path,Denoiser method) const {
    if(extension(path)==".exr") return exr::save(path,*this,filter(method));
    saveHDR(path,size.width,size.height,filter(method));
}
} // namespace runeal
