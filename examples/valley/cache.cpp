#include "cache.hpp"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cstdlib>
#include <cstring>

namespace valley {
namespace {
namespace fs=std::filesystem;
constexpr uint64_t magic=0x524e4c47454f0001ull;
constexpr size_t block=64;
static_assert(sizeof(uint32_t)==4 && sizeof(uint64_t)==8);
} // namespace

void Checksum::append(std::span<const std::byte> bytes) {
    // A word-at-a-time checksum over mesh data, including the input size.
    // The cache is an expendable acceleration structure, not a save game.
    constexpr uint64_t multiplier=1099511628211ull;
    hash=(hash^bytes.size())*multiplier;
    while(bytes.size()>=8) {
        uint64_t v;
        std::memcpy(&v,bytes.data(),8);
        hash=(hash^v)*multiplier;
        bytes=bytes.subspan(8);
    }
    for(auto b:bytes) hash=(hash^uint8_t(b))*multiplier;
}

CacheInput::CacheInput(const fs::path& path,uint64_t key) : stream(path,std::ios::binary) {
    uint64_t tag=0,signature=0;
    if(!read(&tag,sizeof(tag)) || tag!=magic || !read(&signature,sizeof(signature)) || signature!=key)
        stream.setstate(std::ios::failbit);
}
bool CacheInput::read(void* dst,size_t size) {
    if(size && !stream.read(static_cast<char*>(dst),std::streamsize(size))) return false;
    checksum.add(std::span<const std::byte>(static_cast<const std::byte*>(dst),size));
    return stream.good();
}
bool CacheInput::indices(std::vector<uint32_t>& dst,const Mesh& source) {
    uint32_t n=0;
    if(!read(&n,sizeof(n)) || n%3 || n>source.indices.size()) return false;
    dst.resize(n);
    if(!read(dst.data(),n*sizeof(uint32_t))) return false;
    return std::all_of(dst.begin(),dst.end(),[&](auto i){return i<source.vertices.size();});
}
bool CacheInput::textures(Image& paint,Image& normals) {
    size_t count=paint.rgba.size()/4;
    if(count%block || normals.rgba.size()!=paint.rgba.size()) return false;
    std::vector<uint64_t> mask(count/block);
    if(!read(mask.data(),mask.size()*8)) return false;
    size_t length=0;
    for(auto bits:mask) length+=std::popcount(bits);
    std::vector<uint8_t> pixels(length*8);
    if(!read(pixels.data(),pixels.size())) return false;
    size_t at=0;
    for(size_t i=0;i<mask.size();i++) {
        for(auto bits=mask[i];bits;bits&=bits-1) {
            size_t offset=4*(i*block+std::countr_zero(bits));
            std::memcpy(paint.rgba.data()+offset,pixels.data()+at,4);
            std::memcpy(normals.rgba.data()+offset,pixels.data()+at+4,4);
            at+=8;
        }
    }
    return true;
}
bool CacheInput::complete() {
    uint64_t stored=0;
    return stream.read(reinterpret_cast<char*>(&stored),sizeof(stored)) &&
           checksum.digest()==stored && stream.peek()==std::char_traits<char>::eof();
}

CacheOutput::CacheOutput(const fs::path& file,uint64_t key):path(file) {
    std::error_code ec;
    fs::create_directories(path.parent_path(),ec);
    if(ec) return;
    // Commit by rename so that a crash or concurrent launch never exposes
    // half-written data to the next reader.
    auto stamp=std::chrono::steady_clock::now().time_since_epoch().count();
    temporary=path;
    temporary+="."+std::to_string(stamp)+".tmp";
    stream.open(temporary,std::ios::binary|std::ios::trunc);
    if(!stream) {temporary.clear();return;}
    write(&magic,sizeof(magic));
    write(&key,sizeof(key));
}
CacheOutput::~CacheOutput() {
    if(temporary.empty()) return;
    stream.close();
    std::error_code ec;
    fs::remove(temporary,ec);
}
void CacheOutput::write(const void* src,size_t size) {
    if(size) stream.write(static_cast<const char*>(src),std::streamsize(size));
    checksum.add(std::span<const std::byte>(static_cast<const std::byte*>(src),size));
}
void CacheOutput::indices(std::span<const uint32_t> data) {
    uint32_t n=uint32_t(data.size());
    write(&n,sizeof(n));
    write(data.data(),data.size_bytes());
}
void CacheOutput::textures(const Image& paint,const Image& normals) {
    if(!available()) return;
    size_t count=paint.rgba.size()/4;
    if(count%block || normals.rgba.size()!=paint.rgba.size()) {
        stream.setstate(std::ios::failbit);
        return;
    }
    std::vector<uint64_t> mask(count/block);
    size_t length=0;
    for(size_t i=0;i<count;i++) if(paint.rgba[4*i+3]) {
        mask[i/block]|=uint64_t(1)<<(i%block);
        ++length;
    }
    write(mask.data(),mask.size()*8);
    std::vector<uint8_t> pixels(length*8);
    size_t at=0;
    for(size_t i=0;i<mask.size();i++) {
        for(auto bits=mask[i];bits;bits&=bits-1) {
            size_t offset=4*(i*block+std::countr_zero(bits));
            std::memcpy(pixels.data()+at,paint.rgba.data()+offset,4);
            std::memcpy(pixels.data()+at+4,normals.rgba.data()+offset,4);
            at+=8;
        }
    }
    write(pixels.data(),pixels.size());
}
void CacheOutput::finish() {
    if(!available()) return;
    auto digest=checksum.digest();
    stream.write(reinterpret_cast<const char*>(&digest),sizeof(digest));
    stream.close();
    if(!stream) return;
    std::error_code ec;
    fs::rename(temporary,path,ec);
    if(!ec) temporary.clear();
}

fs::path cacheDirectory() {
#ifdef _WIN32
    if(auto local=_wgetenv(L"LOCALAPPDATA");local && *local) return fs::path(local)/"Runeal"/"Hanagasumi";
#else
    if(auto xdg=std::getenv("XDG_CACHE_HOME");xdg && *xdg) return fs::path(xdg)/"runeal"/"hanagasumi";
    if(auto home=std::getenv("HOME");home && *home) return fs::path(home)/".cache"/"runeal"/"hanagasumi";
#endif
    return {};
}
} // namespace valley
