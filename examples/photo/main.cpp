#include "valley.hpp"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace {
using namespace runeal;
using valley::LightPreset;
using PhotoClock=std::chrono::steady_clock;
constexpr std::string_view usage=R"(Runeal | Long exposure

  runeal_photo --output lake.png --size 3840x2160 --samples 128
  runeal_photo --view 2 --light sunset --cache bridge.rfilm --output bridge.png
  runeal_photo --develop bridge.rfilm --light sunset --exposure 0.75 --output print.png

Options
  --size WIDTHxHEIGHT                     Output resolution (1920x1080)
  --crop X Y W H                          Shoot a window of the full film, in pixels
  --samples N --bounces N                 Paths per pixel and max diffuse/glossy interactions
  --sample-start N --merge file.rfilm     Continue a film, using the next range by default
  --backend vulkan|embree                 Vulkan ray query (default), or optional CPU reference
  --workers N                             Worker threads in the reference backend
  --denoise auto|oidn|fast|wavelet|none   HDR reconstruction before tone mapping
  --light morning|noon|sunset|moon        Sky, lighting and lens settings
  --time SECONDS --seed N --view 1..6     Frozen simulation and camera bookmark
  --eye X Y Z --look X Y Z --fov DEGREES  Override camera position, target and vertical field
  --sun X Y Z --intensity FLOAT           Override sun direction and multiply its irradiance
  --fog FLOAT --waves FLOAT               Fog density and wave amplitude
  --wind X Z --clarity METRES             Lake wind velocity (m/s) and transmission length
  --sun-radius RADIANS --shafts FLOAT     Apparent solar radius and forward scattering
  --mist FLOAT --mist-height METRES       Low-lying mist density and vertical scale height
  --volume-steps N                        Stratified visibility samples through the air
  --sky physical|analytic|file.exr        Sky source, also accepts Radiance .hdr
  --sky-height N --sky-steps N            Panorama height and cloud march steps
  --sky-only --save-sky file.exr          Cache the dome with cloud transmittance
  --clouds FLOAT --cloud-offset X Z       Coverage and weather field origin (km)
  --cloud-scale FLOAT --cirrus FLOAT      Cloud size and high-altitude veil
  --haze FLOAT                            Atmospheric aerosol multiplier
  --focus METRES --aperture METRES        Focus distance and aperture radius
  --focus-at X Y Z --f-stop N             Focus on a point, set a 36 mm gate aperture
  --blades 3..24                          Polygonal iris (default round)
  --exposure FLOAT --contrast FLOAT       Linear exposure multiplier and contrast
  --saturation FLOAT --bloom FLOAT        Film colour and light diffusion
  --balance R G B --shadow-lift STOPS     White balance gains and shadow exposure
  --definition 0..1                       Edge-limited microcontrast
  --vignette 0..1                         Corner falloff
  --output file.png                       Final print (PNG or JPEG)
  --cache file.rfilm                      Save linear colour, albedo, normal and depth
  --develop file.rfilm                    Reprocess an exposure without tracing
  --hdr file.exr                          Linear RGB, albedo, normal and Z or .hdr colour
  --validation                            Enable the Khronos validation layer
)";

template<class T>
T number(std::string_view s,T lo,T hi) {
    T n{};
    auto [end,err]=std::from_chars(s.data(),s.data()+s.size(),n);
    if(err!=std::errc() || end!=s.data()+s.size() || !(n>=lo && n<=hi))
        throw std::invalid_argument("Invalid number: "+std::string(s));
    return n;
}
struct Options {
    TraceSettings trace;
    LightPreset preset=LightPreset::Morning;
    uint32_t seed=701,view=1,workers=0;
    double time=3.25;
    bool validation=false,reference=false;
    Denoiser denoiser=Denoiser::Automatic;
    std::filesystem::path output="photo.png",cache,develop,hdr,merge;
    std::optional<vec3> eye,target,sun;
    std::optional<float> fov,exposure,contrast,saturation,vignette,bloom,fog,waves;
    std::optional<float> mist,mistHeight,shafts,radius;
    std::optional<vec2> wind;
    std::optional<float> clarity;
    std::optional<float> lift,definition;
    std::optional<vec3> balance;
    float intensity=1;
    SkyBake bake;
    std::string sky="physical";
    std::filesystem::path saveSky;
    std::optional<float> clouds;
    bool skyOnly=false;
    bool explicitStart=false;
    std::optional<vec3> focus;
    std::optional<float> fstop;
};
Options parse(int argc,char** argv) {
    Options o;
    for(int i=1;i<argc;i++) {
        std::string_view arg=argv[i];
        auto value=[&]() -> std::string_view {
            if(++i>=argc) throw std::invalid_argument("Missing value after "+std::string(arg));
            return argv[i];
        };
        auto choice=[&](std::initializer_list<std::string_view> names) {
            auto name=value();
            auto it=std::find(names.begin(),names.end(),name);
            if(it==names.end()) throw std::invalid_argument("Invalid "+std::string(arg)+": "+std::string(name));
            return int(it-names.begin());
        };
        auto point=[&](){
            auto component=[&](){return number(value(),-1000000.f,1000000.f);};
            return vec3{component(),component(),component()};
        };
        auto& t=o.trace;
        if(arg=="--help" || arg=="-h") {std::cout<<usage;std::exit(0);}
        else if(arg=="--size") {
            auto s=value();
            auto p=s.find('x');
            if(p==s.npos) throw std::invalid_argument("Use --size WIDTHxHEIGHT");
            t.size={number(s.substr(0,p),1u,16384u),number(s.substr(p+1),1u,16384u)};
        }
        else if(arg=="--samples") t.samples=number(value(),1u,65536u);
        else if(arg=="--sample-start") {
            t.firstSample=number(value(),0u,0xffffffu);
            o.explicitStart=true;
        }
        else if(arg=="--crop") {
            auto coord=[&](){return number(value(),0u,16384u);};
            t.region=FilmRegion{coord(),coord(),{coord(),coord()}};
        }
        else if(arg=="--bounces") t.bounces=number(value(),1u,32u);
        else if(arg=="--volume-steps") t.volumeSteps=number(value(),1u,128u);
        else if(arg=="--mist") o.mist=number(value(),0.f,100.f);
        else if(arg=="--wind") o.wind=vec2{number(value(),-80.f,80.f),number(value(),-80.f,80.f)};
        else if(arg=="--clarity") o.clarity=number(value(),0.01f,1.e4f);
        else if(arg=="--mist-height") o.mistHeight=number(value(),0.01f,100000.f);
        else if(arg=="--shafts") o.shafts=number(value(),0.f,100.f);
        else if(arg=="--sun-radius") o.radius=number(value(),0.00001f,0.785f);
        else if(arg=="--sky") o.sky=value();
        else if(arg=="--sky-only") o.skyOnly=true;
        else if(arg=="--save-sky") o.saveSky=value();
        else if(arg=="--sky-height") o.bake.height=number(value(),8u,8192u);
        else if(arg=="--sky-steps") o.bake.steps=number(value(),4u,512u);
        else if(arg=="--clouds") o.clouds=number(value(),0.f,1.f);
        else if(arg=="--cloud-offset") {
            o.bake.offset.x=number(value(),-1.e4f,1.e4f);
            o.bake.offset.y=number(value(),-1.e4f,1.e4f);
        }
        else if(arg=="--cloud-scale") o.bake.cloudScale=number(value(),0.01f,100.f);
        else if(arg=="--cirrus") o.bake.cirrus=number(value(),0.f,3.f);
        else if(arg=="--haze") o.bake.haze=number(value(),0.f,50.f);
        else if(arg=="--time") o.time=number(value(),0.,1.e6);
        else if(arg=="--seed") o.seed=number(value(),0u,UINT32_MAX);
        else if(arg=="--view") o.view=number(value(),1u,6u);
        else if(arg=="--workers") o.workers=number(value(),1u,512u);
        else if(arg=="--backend") o.reference=choice({"vulkan","embree"})!=0;
        else if(arg=="--light") o.preset=LightPreset(choice({"morning","noon","sunset","moon"}));
        else if(arg=="--denoise") o.denoiser=Denoiser(choice({"none","wavelet","oidn","auto","fast"}));
        else if(arg=="--balance") o.balance=point();
        else if(arg=="--shadow-lift") o.lift=number(value(),-4.f,4.f);
        else if(arg=="--definition") o.definition=number(value(),0.f,1.f);
        else if(arg=="--validation") o.validation=true;
        else if(arg=="--eye") o.eye=point();
        else if(arg=="--look") o.target=point();
        else if(arg=="--sun") o.sun=point();
        else if(arg=="--intensity") o.intensity=number(value(),0.f,1.e5f);
        else if(arg=="--fov") o.fov=number(value(),1.f,160.f);
        else if(arg=="--fog") o.fog=number(value(),0.f,10.f);
        else if(arg=="--waves") o.waves=number(value(),0.f,10.f);
        else if(arg=="--focus") {t.focusDistance=number(value(),0.f,1.e6f);o.focus.reset();}
        else if(arg=="--focus-at") o.focus=point();
        else if(arg=="--aperture") {t.apertureRadius=number(value(),0.f,10.f);o.fstop.reset();}
        else if(arg=="--f-stop") o.fstop=number(value(),0.1f,512.f);
        else if(arg=="--blades") t.apertureBlades=number(value(),3u,24u);
        else if(arg=="--exposure") o.exposure=number(value(),1.e-5f,1.e5f);
        else if(arg=="--saturation") o.saturation=number(value(),0.f,5.f);
        else if(arg=="--contrast") o.contrast=number(value(),0.01f,5.f);
        else if(arg=="--vignette") o.vignette=number(value(),0.f,1.f);
        else if(arg=="--bloom") o.bloom=number(value(),0.f,10.f);
        else if(arg=="--output") o.output=value();
        else if(arg=="--hdr") o.hdr=value();
        else if(arg=="--cache") o.cache=value();
        else if(arg=="--develop") o.develop=value();
        else if(arg=="--merge") o.merge=value();
        else throw std::invalid_argument("Unknown argument "+std::string(arg));
    }
    return o;
}

Film shoot(const Scene& scene,const Options& opt) {
    auto start=PhotoClock::now();
    unsigned last=0;
    auto report=[&](const TraceProgress& stats) {
        auto secs=std::chrono::duration<double>(PhotoClock::now()-start).count();
        if(!stats.tilesDone) {
            std::cout<<stats.instances<<" instances, "<<stats.triangles<<" triangles\n"<<std::flush;
            return;
        }
        unsigned percent=100*stats.tilesDone/stats.tilesTotal;
        if(percent<last+5 && percent!=100) return;
        last=percent;
        std::cout<<percent<<"%   "<<std::fixed<<std::setprecision(2)<<secs<<" s"<<std::endl;
    };
    if(opt.reference) {
        std::cout<<"Embree reference traversal, Vulkan development\n";
        return traceReference(scene,opt.trace,report,opt.workers);
    }
    PathTracer tracer(opt.validation);
    std::cout<<tracer.deviceName()<<" / VK_KHR_ray_query\n";
    auto film=tracer.render(scene,opt.trace,report);
    if(tracer.validationErrors()) throw std::runtime_error("Vulkan ray traversal validation failed");
    return film;
}
} // namespace

int main(int argc,char** argv) try {
    auto opt=parse(argc,argv);
    Film film;
    std::optional<Film> previous;
    if(!opt.merge.empty()) {
        previous=Film::load(opt.merge);
        if(!opt.explicitStart) opt.trace.firstSample=previous->firstSample+previous->samples;
    }
    Lens lens=valley::lensFor(opt.preset);
    if(opt.develop.empty()) {
        using Contents=valley::World::Contents;
        valley::World world(opt.seed,Quality::Ultra,opt.skyOnly?Contents::Sky:Contents::Complete);
        world.lighting(opt.preset);
        world.camera(opt.view);
        world.animate(opt.time);
        auto& scene=world.scene;
        if(opt.eye) scene.camera.position=*opt.eye;
        if(opt.target) scene.camera.target=*opt.target;
        if(opt.fov) scene.camera.verticalFov=*opt.fov;
        if(opt.focus) opt.trace.focusOn(scene.camera,*opt.focus);
        if(opt.fstop) opt.trace.setFStop(scene.camera,*opt.fstop);
        if(opt.sun) scene.sky.sunDirection=*opt.sun;
        scene.sky.sunlight*=opt.intensity;
        if(opt.fog) scene.sky.fogDensity=*opt.fog;
        if(opt.mist) scene.sky.mistDensity=*opt.mist;
        if(opt.mistHeight) scene.sky.mistHeight=*opt.mistHeight;
        if(opt.shafts) scene.sky.shafts=*opt.shafts;
        if(opt.radius) scene.sky.sunRadius=*opt.radius;
        if(opt.waves) scene.water.waves=*opt.waves;
        if(opt.wind) scene.water.windVelocity=*opt.wind;
        if(opt.clarity) scene.water.clarity=*opt.clarity;
        if(opt.clouds) scene.sky.clouds=*opt.clouds;
        if(opt.sky!="analytic") {
            opt.bake.time=float(opt.time);
            auto start=PhotoClock::now();
            Panorama dome=opt.sky=="physical"?bakeSky(scene.sky,opt.bake,opt.validation):
                                                Panorama::load(opt.sky);
            std::cout<<"Illumination map "<<dome.width<<" x "<<dome.height<<", "
                     <<std::chrono::duration<double>(PhotoClock::now()-start).count()<<" s\n"<<std::flush;
            if(!opt.saveSky.empty()) dome.write(opt.saveSky);
            scene.sky.panorama=EnvironmentMap::radiance(std::move(dome));
        } else if(!opt.saveSky.empty()) throw std::invalid_argument("Use --sky physical with --save-sky");
        if(opt.skyOnly) {
            Scene sky;
            sky.camera=scene.camera;
            sky.sky=scene.sky;
            film=shoot(sky,opt);
        } else film=shoot(scene,opt);
    } else film=Film::load(opt.develop);
    if(previous) {
        film.accumulate(*previous);
        previous.reset();
    }
    if(!opt.cache.empty()) film.save(opt.cache);
    if(opt.exposure) lens.exposure=*opt.exposure;
    if(opt.saturation) lens.saturation=*opt.saturation;
    if(opt.contrast) lens.contrast=*opt.contrast;
    if(opt.bloom) lens.bloom=*opt.bloom;
    if(opt.vignette) lens.vignette=*opt.vignette;
    if(opt.balance) lens.balance=*opt.balance;
    if(opt.lift) lens.shadowLift=*opt.lift;
    if(opt.definition) lens.definition=*opt.definition;
    if(!opt.hdr.empty()) {
        // The EXR and the display-referred print must share one
        // reconstruction. The cache above retains the raw light paths.
        if(opt.denoiser!=Denoiser::None) film.radiance=film.filter(opt.denoiser);
        opt.denoiser=Denoiser::None;
        film.writeHDR(opt.hdr,opt.denoiser);
    }
    auto image=film.develop(lens,opt.denoiser,opt.validation);
    image.write(opt.output);
    std::cout<<"Saved "<<opt.output<<" ("<<image.width<<" x "<<image.height<<", "<<film.samples<<" spp)\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr<<"Photo: "<<e.what()<<'\n';
    return 1;
}

