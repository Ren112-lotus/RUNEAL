#include <runeal/runeal.hpp>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using namespace runeal;
void require(bool value,const char* reason) {
    if(!value) throw std::runtime_error(reason);
}
void checkFilm(const Film& image) {
    auto& pixels=image.radiance;
    require(!pixels.empty() && pixels.size()==size_t(image.size.width)*image.size.height,"Film extent");
    double power=0;
    for(size_t i=0;i<pixels.size();++i) {
        auto p=pixels[i];
        require(std::isfinite(glm::length(p)) && glm::all(glm::greaterThanEqual(p,vec3(0))),"Invalid radiance");
        require(std::isfinite(image.depth[i]) && image.depth[i]>0,"Invalid depth");
        require(glm::length(image.normal[i])<=1.001f,"Invalid normal");
        power+=glm::length(p);
    }
    require(power>pixels.size()*0.0001,"Black image");
}
float compare(const Film& a,const Film& b) {
    require(a.size==b.size,"Film size mismatch");
    double sum=0,ref=0;
    for(size_t i=0;i<a.radiance.size();++i) {
        sum+=glm::length(a.radiance[i]-b.radiance[i]);
        ref+=glm::length(a.radiance[i]);
    }
    return float(sum/ref);
}

void populate(Scene& scene) {
    scene.camera={{0,1.12f,3.35f},{0,0.53f,0},{0,1,0},46};
    scene.sky.sunDirection={0.49f,0.88f,0.23f};
    scene.sky.fogDensity=0.0035f;
    scene.sky.mistDensity=0.0018f;
    scene.sky.mistHeight=3.1f;
    scene.sky.sunRadius=0.013f;
    scene.water.enabled=true;
    scene.water.waves=0.42f;
    scene.time=3.25;
    Geometry g;
    auto add=[&](Material material,const mat4& m=mat4(1)) {
        return scene.add(Model{scene.mesh(g.finish()),scene.material(material)},m);
    };
    Material clay;
    clay.surface=Surface::Granite;
    g.box({0,-0.945f,0},{20,0.3f,20},srgb(0x938673));
    add(clay);
    Material bronze;
    bronze.surface=Surface::Bronze;
    bronze.metallic=0.8f;
    bronze.roughness=0.25f;
    g.sphere(place({0.665f,0.51f,-0.38f},vec3(0.69f)),srgb(0xc0955e),28,18);
    add(bronze);
    Material lacquer;
    lacquer.surface=Surface::Wood;
    g.roundedBox(place({0,0.54f,0},{1.22f,1.81f,0.74f}),srgb(0xb53524),0.057f,3);
    add(lacquer,place({-0.751f,0,-0.43f},vec3(1),-0.32f));
    Material card;
    card.alphaCutoff=0.4f;
    card.roughness=0.62f;
    card.albedo=scene.texture({2,2,{200,119,12,255,45,210,45,0,74,158,43,0,16,145,255,255}});
    g.face({-0.34f,0.08f,0.65f},{0.34f,0.08f,0.65f},{0.34f,0.76f,0.65f},{-0.34f,0.76f,0.65f},vec3(1));
    add(card);
    auto& node=scene.node(scene.create("Firefly"));
    node.local.position={-0.83f,1.44f,1.26f};
    node.light=Light{{1,0.48f,0.14f},2.1f,3.f};
}

void absorption(PathTracer& tracer) {
    Scene scene;
    scene.sky.fogDensity=0;
    scene.camera={{0,0,4},{0,0,0},{0,1,0},4};
    Material glass;
    // Match indices across each interface to isolate Beer-Lambert from
    // reflection and bending. The nominal thickness is deliberately wrong.
    glass.ior=1.f;
    glass.roughness=0;
    glass.transmission=1;
    glass.thickness=1.5f;
    glass.attenuationColor={0.36f,0.81f,0.16f};
    glass.attenuationDistance=0.5f;
    auto id=scene.material(glass);
    Geometry g;
    for(int i=0;i<3;i++) {
        g.box({(i-1)*0.278f,0,0},{0.266f,0.8f,0.25f*float(1<<i)},vec3(1));
        scene.add(Model{scene.mesh(g.finish()),id});
    }
    Material source;
    source.surface=Surface::Unlit;
    g.box({0,0,-1.4f},{3,3,0.1f},vec3(1));
    scene.add(Model{scene.mesh(g.finish()),scene.material(source)});
    TraceSettings cfg{{27,9},4,3};
    auto verify=[&](const Film& frame) {
        checkFilm(frame);
        for(int i=0;i<3;i++) {
            auto pixel=frame.radiance[27*4+9*i+4];
            auto expected=glm::pow(glass.attenuationColor,vec3(0.5f*float(1<<i)));
            require(glm::length(pixel-expected)<0.003f,"Incorrect absorption distance");
        }
    };
    verify(tracer.render(scene,cfg));
    if(supportsReferenceTracing()) verify(traceReference(scene,cfg));
}
} // namespace

int main(int argc,char** argv) try {
    using namespace runeal;
    PathTracer tracer(true);
    std::cout<<"Testing "<<tracer.deviceName()<<" with ray queries\n"<<std::flush;
    Scene sky;
    TraceSettings cfg{{19,13},2,3};
    auto empty=tracer.render(sky,cfg);
    checkFilm(empty);
    absorption(tracer);
    require(empty.depth.front()==sky.camera.farPlane,"Miss depth");
    Scene scene;
    populate(scene);
    cfg.size={75,47};
    cfg.samples=5;
    cfg.firstSample=7;
    cfg.bounces=4;
    cfg.apertureRadius=0.007f;
    cfg.focusDistance=3.65f;
    cfg.apertureBlades=9;
    unsigned completed=0;
    auto gpu=tracer.render(scene,cfg,[&](auto& p) {
        require(p.instances==4 && p.triangles>500,"Invalid TLAS");
        require(p.tilesDone<=p.tilesTotal,"Invalid progress");
        completed=p.tilesDone;
    });
    checkFilm(gpu);
    require(completed==1 && gpu.samples==5,"Tile completion");
    auto area=cfg;
    area.region=FilmRegion{19,13,{21,17}};
    auto crop=tracer.render(scene,area);
    checkFilm(crop);
    require(crop.sequence==gpu.sequence && crop.fullSize()==gpu.size,"Crop sequence changed");
    require(crop.size==Size{21,17} && crop.origin==glm::uvec2(19,13),"Crop gate changed");
    for(unsigned y=0;y<17;y++) for(unsigned x=0;x<21;x++) {
        auto pixel=gpu.radiance[(y+13)*gpu.size.width+x+19];
        require(glm::length(crop.radiance[y*21+x]-pixel)<0.00004f,"Full-gate sample mismatch");
    }
    area.region=FilmRegion{66,13,{21,17}};
    bool rejected=false;
    try {tracer.render(scene,area);}
    catch(const std::invalid_argument&) {rejected=true;}
    require(rejected,"Out of bounds crop accepted");
    require(tracer.validationErrors()==0,"Validation errors");
    if(supportsReferenceTracing()) {
        auto reference=traceReference(scene,cfg);
        require(reference.sequence==gpu.sequence,"Inconsistent exposure fingerprints");
        checkFilm(reference);
        auto error=compare(reference,gpu);
        std::cout<<"Linear RGB mean relative L2 difference "<<error<<'\n';
        require(error<0.025f,"Significant Vulkan / reference divergence");
    }
    // The exponentiation and mip pyramid in the development pass should
    // handle odd extents without requiring a multiple of a work group.
    auto image=gpu.develop(scene.lens,Denoiser::Wavelet,true);
    image.validate();
    if(argc==2) image.write(argv[1]);
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    if(std::string_view(e.what()).starts_with("Path tracing requires")) return 77;
    return 1;
}
