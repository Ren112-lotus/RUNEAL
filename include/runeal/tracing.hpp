#pragma once
#include "runtime.hpp"

namespace runeal {

// The offline renderer traces the same Scene as the interactive renderer. Freeze
// the simulation while taking a photograph. Each sample is a complete light path.
struct FilmRegion {
    uint32_t x=0,y=0;
    Size size;
};
struct TraceSettings {
    Size size{1920,1080};
    uint32_t samples=64;
    uint32_t bounces=5;
    uint32_t seed=1;
    float apertureRadius=0; // metres, zero for a pinhole
    float focusDistance=0; // zero uses the distance to the camera target
    uint32_t firstSample=0; // split a large exposure into contiguous batches
    float highlightClamp=32; // bound rare, high-energy indirect paths
    uint32_t volumeSteps=4; // stratified free-flight samples per camera segment
    // A partial exposure uses the full film gate for rays and scrambling.
    std::optional<FilmRegion> region;
    unsigned apertureBlades=0; // zero for round, otherwise 3..24
    FilmRegion window() const {return region.value_or(FilmRegion{0,0,size});}
    // Horizontal film gate in metres. Use a full-frame sensor by default.
    void setFStop(const Camera& camera,float number,float sensorWidth=0.036f);
    void focusOn(const Camera& camera,vec3 point);
};
// The high-quality OIDN path prefilters the albedo and normal guides
// separately. The single-pass variant is useful for contact sheets.
enum class Denoiser { None, Wavelet, OpenImageDenoise, Automatic, OpenImageDenoiseFast };
struct Film {
    Size size;
    // Scene-linear data, before exposure, bloom or display conversion.
    std::vector<vec3> radiance,albedo,normal;
    std::vector<float> depth;
    uint32_t samples=0;
    Size gate{0,0}; // zero denotes a complete exposure
    glm::uvec2 origin{0};
    uint32_t firstSample=0;
    uint64_t sequence=0;
    Size fullSize() const {return gate.width==0 && gate.height==0?size:gate;}
    // Edge-aware reconstruction for linear HDR export or custom colour pipelines.
    std::vector<vec3> filter(Denoiser method=Denoiser::Automatic) const;
    // Vulkan HDR development. This stage requires no ray tracing extensions.
    Image develop(const Lens& lens,Denoiser method=Denoiser::Automatic,bool validation=false) const;
    // .exr retains linear RGB and depth as floats, normal and albedo as
    // half floats. .hdr writes the linear colour in Radiance RGBE.
    void writeHDR(const std::filesystem::path& path,Denoiser method=Denoiser::None) const;
    void accumulate(const Film& additional); // batches of the same scene and camera
    void save(const std::filesystem::path& path) const;
    static Film load(const std::filesystem::path& path);
    static bool supportsOIDN();
};
struct TraceProgress {
    uint32_t tilesDone,tilesTotal,instances;
    uint64_t triangles;
};
// Optional offline reference. Compiles the same transport and material kernel
// as the Vulkan backend, with only ray traversal and texture fetches replaced.
bool supportsReferenceTracing();
Film traceReference(const Scene& scene, TraceSettings settings={},
                    std::function<void(const TraceProgress&)> progress={}, unsigned workers=0);
class PathTracer {
public:
    explicit PathTracer(bool validation=false);
    ~PathTracer();
    PathTracer(const PathTracer&)=delete;
    PathTracer& operator=(const PathTracer&)=delete;
    Film render(const Scene& scene,TraceSettings settings={},
                std::function<void(const TraceProgress&)> progress={});
    std::string_view deviceName() const;
    uint32_t validationErrors() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace runeal
