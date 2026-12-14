#include "test.hpp"
#include "cache.hpp"
#include "workers.hpp"

#include <atomic>
#include <chrono>
#include <fstream>
#include <numeric>

using namespace valley;
namespace {
struct Directory {
    std::filesystem::path path=std::filesystem::temp_directory_path()/
        ("runeal-assets-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    ~Directory() {
        std::error_code ec;
        std::filesystem::remove(path/"Ultra.rld",ec);
        std::filesystem::remove(path,ec);
    }
};

uint64_t assets(const Directory& d,uint32_t seed,bool expectHit) {
    World w(seed,Quality::Ultra,World::Contents::Sky);
    Geometry g;
    g.icosphere(mat4(1),vec3(1),3);
    auto original=w.detail(w.model(g,w.stone),Detail::Rock);
    g.icosphere(mat4(1),vec3(0.55f),1);
    auto plant=w.detail(w.model(g,w.grass),Detail::Grass);
    w.scene.add(original);
    w.scene.add(plant);
    CHECK(w.prepareRaster(d.path)==expectHit);
    CHECK(!w.scene.rasterLods(original.mesh).empty());
    auto layers=w.scene.rasterLods(plant.mesh);
    CHECK(layers.size()==1 && layers.front().material);
    auto& m=w.scene.get(layers.front().material);
    CHECK(m.projectionAtlas==96u);
    auto& colour=w.scene.get(m.albedo);
    auto& proxy=w.scene.get(layers.front().mesh);
    unsigned edge=m.projectionAtlas;
    size_t before=0,after=0;
    // Unpack the same three rectangles as the vertex shader. Every
    // occupied source texel must lie inside its chosen projection.
    for(size_t q=0;q<proxy.vertices.size();q+=4) {
        auto& lo=proxy.vertices.at(q);
        auto& hi=proxy.vertices.at(q+2);
        for(unsigned axis=0;axis<3;axis++) {
            auto unpack=[&](float v){return (uint32_t(v)>>(axis*8))&255u;};
            unsigned x0=unpack(lo.color.w),y0=unpack(lo.detail.x);
            unsigned x1=unpack(hi.color.w),y1=unpack(hi.detail.x);
            CHECK(x0<=x1 && y0<=y1 && x1<=edge-3 && y1<=edge-3);
            before+=(edge-6)*(edge-6);
            after+=(x1-x0)*(y1-y0);
            for(unsigned y=3;y<edge-3;y++) for(unsigned x=3;x<edge-3;x++) {
                auto pixel=(unsigned(lo.uv.y)+y)*colour.width+unsigned(lo.uv.x)+axis*edge+x;
                if(colour.rgba.at(pixel*4+3))
                    CHECK(x>=x0 && x<x1 && y>=y0 && y<y1);
            }
        }
    }
    CHECK(after>0 && after<before);
    Material invalid=m;
    invalid.projectionAtlas=256;
    THROWS(w.scene.material(invalid));
    invalid.projectionAtlas=100;
    THROWS(w.scene.material(invalid));
    CHECK(std::accumulate(colour.rgba.begin(),colour.rgba.end(),0ull)>0);
    Checksum checksum;
    for(auto& mesh:w.scene.meshes()) {
        checksum.add(std::span(mesh.indices));
        checksum.add(std::span(mesh.vertices));
    }
    for(auto& image:w.scene.textures()) checksum.add(std::span(image.rgba));
    return checksum.digest();
}
} // namespace

int main() try {
    Directory directory;
    auto cold=assets(directory,701,false);
    CHECK(assets(directory,701,true)==cold);
    auto file=directory.path/"Ultra.rld";
    std::filesystem::resize_file(file,32);
    CHECK(assets(directory,701,false)==cold);
    CHECK(assets(directory,701,true)==cold);
    {
        std::fstream cache(file,std::ios::binary|std::ios::in|std::ios::out);
        cache.seekg(-1,std::ios::end);
        int last=cache.get();
        cache.seekp(-1,std::ios::end);
        cache.put(char(last^1));
        CHECK(cache.good());
    }
    CHECK(assets(directory,701,false)==cold);
    CHECK(assets(directory,702,false)==cold);
    CHECK(assets(directory,702,true)==cold);

    runeal::detail::Workers workers(4);
    THROWS(workers.run(1024,[](size_t i){if(i==16) throw std::runtime_error("test");}));
    std::vector<int> slots(16384);
    workers.run(slots.size(),[&](size_t i){slots[i]++;});
    for(auto n:slots) CHECK(n==1);
    std::cout<<"Raster asset tests passed\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
