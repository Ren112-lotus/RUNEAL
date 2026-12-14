#pragma once
#include "valley.hpp"
#include <fstream>

namespace valley {

// This cache contains only derived index streams and filtered texels.
// Original vertices, lights, object transforms and game state never come
// from disk. A different seed or source mesh invalidates the whole file.
class Checksum {
public:
    template<class T> void add(std::span<const T> bytes) {append(std::as_bytes(bytes));}
    template<class T> void value(const T& v) {add(std::span<const T>(&v,1));}
    uint64_t digest() const {return hash;}
private:
    void append(std::span<const std::byte> bytes);
    uint64_t hash=14695981039346656037ull;
};

class CacheInput {
public:
    explicit CacheInput(const std::filesystem::path& file,uint64_t key);
    bool indices(std::vector<uint32_t>& indices,const Mesh& source);
    bool textures(Image& paint,Image& normals);
    bool complete();
private:
    std::ifstream stream;
    Checksum checksum;
    bool read(void* dst,size_t size);
};

class CacheOutput {
public:
    explicit CacheOutput(const std::filesystem::path& file,uint64_t key);
    ~CacheOutput();
    bool available() const {return stream.is_open() && stream.good();}
    void indices(std::span<const uint32_t> data);
    void textures(const Image& paint,const Image& normals);
    void finish();
private:
    std::filesystem::path path,temporary;
    std::ofstream stream;
    Checksum checksum;
    void write(const void* src,size_t size);
};

std::filesystem::path cacheDirectory();

} // namespace valley
