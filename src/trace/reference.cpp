#include "shared.hpp"
#include "wave_field.hpp"
#include <stdexcept>

#if RUNEAL_EMBREE
#include <embree4/rtcore.h>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/packing.hpp>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <exception>
#include <map>
#include <mutex>
#include <thread>

namespace runeal {
namespace {
using namespace glm;
using namespace tracing;
using std::pow;
using std::abs;
using std::floor;
using std::log2;
using std::log;
using std::sqrt;
using std::sin;
using std::cos;
using std::exp;
using std::exp2;

// Match Vulkan's normalized unorm sampler: texel centres are at (i+0.5)/n.
struct Map {
    std::vector<Image> chain;
    static vec4 read(const Image& img, int x,int y) {
        if(x<0) x+=int(img.width);
        if(y<0) y+=int(img.height);
        if(x>=int(img.width)) x=0;
        if(y>=int(img.height)) y=0;
        auto* c=img.rgba.data()+4*(size_t(y)*img.width+x);
        return vec4(c[0],c[1],c[2],c[3])*(1.0f/255.0f);
    }
    static vec4 sample(const Image& img, vec2 uv) {
        auto p=fract(uv)*vec2(img.width,img.height)-0.5f;
        auto i=ivec2(glm::floor(p));
        auto f=fract(p);
        return mix(mix(read(img,i.x,i.y),read(img,i.x+1,i.y),f.x),
                   mix(read(img,i.x,i.y+1),read(img,i.x+1,i.y+1),f.x),f.y);
    }
    explicit Map(const Image& src):chain{src} {
        while(chain.back().width>1 || chain.back().height>1) {
            auto& tail=chain.back();
            Image img{std::max(1u,tail.width/2),std::max(1u,tail.height/2)};
            img.rgba.resize(size_t(img.width)*img.height*4);
            for(uint32_t y=0;y<img.height;++y) for(uint32_t x=0;x<img.width;x++) {
                auto tex=sample(tail,(vec2(x,y)+0.5f)/vec2(img.width,img.height));
                for(int c=0;c<4;++c) img.rgba[4*(y*img.width+x)+c]=uint8_t(tex[c]*255.f+0.5f);
            }
            chain.push_back(std::move(img));
        }
    }
    vec4 lookup(vec2 uv,float cone) const {
        float size=cone*chain.front().width;
        if(size<=1 || chain.size()==1) return sample(chain[0],uv);
        float level=std::log2(size);
        if(level>=chain.size()-1) return sample(chain.back(),uv);
        size_t i=size_t(level);
        return mix(sample(chain[i],uv),sample(chain[i+1],uv),level-i);
    }
};

template<class T,void(*Release)(T)> struct Owned {
    T handle;
    explicit Owned(T h):handle(h) {
        if(!handle) throw std::runtime_error("Embree allocation failed");
    }
    ~Owned(){if(handle) Release(handle);}
    Owned(const Owned&)=delete;
    Owned& operator=(const Owned&)=delete;
    operator T() const {return handle;}
};
using Device=Owned<RTCDevice,rtcReleaseDevice>;
using Acceleration=Owned<RTCScene,rtcReleaseScene>;
using Geometry=Owned<RTCGeometry,rtcReleaseGeometry>;
struct Shape {
    Acceleration bottom;
    std::vector<Vertex> pose;
    const Vertex* vertices;
    const uint32_t* indices;
    explicit Shape(RTCDevice device):bottom(rtcNewScene(device)) {}
};
struct Object {
    const Shape* mesh;
    const RayMaterial* surface;
    vec4 tint;
    mat3 transform,normalMatrix;
};

void filter(const RTCFilterFunctionNArguments* args);
struct Snapshot {
    Device device{rtcNewDevice(nullptr)};
    TraceProgress stats{};
    TraceFrame frame{};
    std::vector<RayMaterial> materials;
    std::vector<Map> maps;
    Panorama panorama;
    WaveField waves;
    std::map<std::pair<uint32_t,uint32_t>,Shape> shapes;
    std::vector<Object> objects;
    Acceleration top{rtcNewScene(device)};
    void check() const {
        auto error=rtcGetDeviceError(device);
        if(error!=RTC_ERROR_NONE) throw std::runtime_error("Embree error "+std::to_string(int(error)));
    }
    Snapshot(const Scene& scene,const TraceSettings& cfg) {
        std::vector<PointLight> lights;
        auto list=tracing::gather(scene,lights);
        frame=prepareFrame(scene,cfg,std::move(lights));
        waves.bake(scene,false,list);
        materials=tracing::materials(scene);
        for(auto& image:scene.textures()) maps.emplace_back(image);
        if(auto& env=scene.sky.panorama) {
            panorama.width=env->width();panorama.height=env->height();
            const auto* texels=env->rgba16f().data();
            panorama.pixels.resize(size_t(panorama.width)*panorama.height);
            if(env->hasTransmittance()) panorama.transmittance.reserve(panorama.pixels.size());
            for(auto& tex:panorama.pixels) {
                tex=vec3(unpackHalf1x16(texels[0]),unpackHalf1x16(texels[1]),unpackHalf1x16(texels[2]));
                if(env->hasTransmittance()) panorama.transmittance.push_back(unpackHalf1x16(texels[3]));
                texels+=4;
            }
        }
        auto key=[](const Model& m){return std::pair{m.mesh.index,m.skin.index};};
        // One acceleration structure per (mesh, joint palette), even for an
        // entire forest. Filters need only be enabled for alpha-tested shapes.
        std::map<std::pair<uint32_t,uint32_t>,bool> masks;
        for(auto& item:list) {
            auto& m=item.model;
            auto& surface=scene.get(m.material);
            masks[key(m)]|=surface.blend || surface.alphaCutoff>0 || surface.transmission>0;
        }
        for(auto& item:list) {
            auto& m=item.model;
            auto& src=scene.get(m.mesh);
            auto [it,created]=shapes.try_emplace(key(m),device.handle);
            auto& mesh=it->second;
            if(created) {
                if(m.skin) mesh.pose=posed(scene,src,m.skin);
                mesh.vertices=m.skin?mesh.pose.data():src.vertices.data();
                mesh.indices=src.indices.data();
                Geometry g(rtcNewGeometry(device,RTC_GEOMETRY_TYPE_TRIANGLE));
                // The Embree default may only expose bit zero. Restrict visibility
                // on the instance; keep shadow and reflection bits on the triangles.
                rtcSetGeometryMask(g,0xffffffffu);
                rtcSetSharedGeometryBuffer(g,RTC_BUFFER_TYPE_VERTEX,0,RTC_FORMAT_FLOAT3,
                                            mesh.vertices,0,sizeof(Vertex),src.vertices.size());
                rtcSetSharedGeometryBuffer(g,RTC_BUFFER_TYPE_INDEX,0,RTC_FORMAT_UINT3,
                                            mesh.indices,0,3*sizeof(uint32_t),src.indices.size()/3);
                if(masks.at(key(m))) {
                    rtcSetGeometryIntersectFilterFunction(g,filter);
                    rtcSetGeometryOccludedFilterFunction(g,filter);
                }
                rtcCommitGeometry(g);
                rtcAttachGeometryByID(mesh.bottom,g,0);
                rtcCommitScene(mesh.bottom);
                check();
            }
            auto world=m.skin?mat4(1):item.world;
            const uint32_t id=uint32_t(objects.size());
            objects.push_back({&mesh,&materials.at(m.material.index),m.tint,mat3(world),
                               transpose(inverse(mat3(world)))});
            Geometry instance(rtcNewGeometry(device,RTC_GEOMETRY_TYPE_INSTANCE));
            rtcSetGeometryInstancedScene(instance,mesh.bottom);
            rtcSetGeometryTransform(instance,0,RTC_FORMAT_FLOAT4X4_COLUMN_MAJOR,value_ptr(world));
            rtcSetGeometryMask(instance,1u|(m.castsShadow?2u:0u)|(m.reflected?4u:0u));
            rtcCommitGeometry(instance);
            rtcAttachGeometryByID(top,instance,id);
            stats.triangles+=src.indices.size()/3;
        }
        stats.instances=uint32_t(objects.size());
        rtcCommitScene(top);
        check();
    }
};

struct Kernel;
struct RayContext: RTCRayQueryContext { Kernel* kernel; };
struct Kernel {
    const Snapshot& scene;
    const TraceFrame& frame;
    RayContext context;
    bool shadowQuery=false;
    explicit Kernel(const Snapshot& s):scene(s),frame(s.frame) {
        rtcInitRayQueryContext(&context);
        context.kernel=this;
    }
#include "../../shaders/trace_math.glsl"
    vec4 texel(uint id,vec2 uv,float cone) {
        return scene.maps[id-1].lookup(uv,cone);
    }
    vec4 fetchSky(vec3 direction) {
        return scene.panorama.sampleSky(direction);
    }
    vec4 sampleBand(vec2 uv,uint band,float level) {
        return scene.waves.sample(uv,band,level);
    }
    float sunlightFlux(vec2 uv,uint plane) {
        return scene.waves.flux(uv,plane);
    }
#include "../../shaders/trace_hit.glsl"

    bool blocked(vec3 p,vec3 dir,float distance) {
        shadowTint=vec3(1);
        shadowQuery=true;
        RTCRay ray{p.x,p.y,p.z,0.0001f,dir.x,dir.y,dir.z,0,distance,SHADOW,0,0};
        RTCOccludedArguments args;
        rtcInitOccludedArguments(&args);
        args.context=&context;
        rtcOccluded1(scene.top,&ray,&args);
        return ray.tfar<0;
    }
    bool trace(vec3 origin,vec3 dir,float from,float to,uint mask,bool shadow,float cone,Hit& hit) {
        if(shadow) return blocked(origin,dir,to);
        shadowQuery=false;
        RTCRayHit r{};
        r.ray={origin.x,origin.y,origin.z,from,dir.x,dir.y,dir.z,0,to,mask,0,0};
        r.hit.geomID=RTC_INVALID_GEOMETRY_ID;
        RTCIntersectArguments args;
        rtcInitIntersectArguments(&args);
        args.context=&context;
        rtcIntersect1(scene.top,&r,&args);
        if(r.hit.geomID==RTC_INVALID_GEOMETRY_ID) return false;
        auto& obj=scene.objects[r.hit.instID[0]];
        auto* idx=obj.mesh->indices+3*r.hit.primID;
        auto* verts=obj.mesh->vertices;
        shadeHit(verts[idx[0]],verts[idx[1]],verts[idx[2]],*obj.surface,obj.tint,bary({r.hit.u,r.hit.v}),
                 obj.transform,obj.normalMatrix,origin,dir,r.ray.tfar,cone,hit);
        return true;
    }
#include "../../shaders/transport.glsl"
};

void filter(const RTCFilterFunctionNArguments* args) {
    auto* ctx=static_cast<RayContext*>(args->context);
    auto& kernel=*ctx->kernel;
    const auto& obj=kernel.scene.objects[ctx->instID[0]];
    if(obj.surface->emission.w<=0 && obj.surface->surface.w<0.5f &&
       (!kernel.shadowQuery || obj.surface->optics.y<=0)) return;
    for(unsigned i=0;i<args->N;i++) if(args->valid[i]) {
        auto* idx=obj.mesh->indices+3*RTCHitN_primID(args->hit,args->N,i);
        auto* v=obj.mesh->vertices;
        auto w=kernel.bary(vec2(RTCHitN_u(args->hit,args->N,i),RTCHitN_v(args->hit,args->N,i)));
        if(!kernel.acceptHit(v[idx[0]],v[idx[1]],v[idx[2]],*obj.surface,obj.tint,w,kernel.shadowQuery))
            args->valid[i]=0;
    }
}
} // namespace

bool supportsReferenceTracing(){return true;}
Film traceReference(const Scene& scene,TraceSettings cfg,std::function<void(const TraceProgress&)> report,
                    unsigned workers) {
    validate(cfg);
    Snapshot data(scene,cfg);
    auto region=cfg.window();
    auto film=exposure(scene,cfg,data.frame);
    auto stats=data.stats;
    constexpr uint32_t tile=16;
    auto [width,height]=region.size;
    uint32_t cols=(width+tile-1)/tile;
    stats.tilesTotal=cols*((height+tile-1)/tile);
    if(report) report(stats);
    std::atomic_uint32_t next{0};
    std::mutex mutex;
    std::exception_ptr problem;
    auto run=[&]() {
        try {
            Kernel kernel(data);
            float scale=1.f/cfg.samples;
            while(true) {
                uint32_t n=next++;
                if(n>=stats.tilesTotal) break;
                uint32_t x=n%cols*tile,y=n/cols*tile;
                for(uint32_t j=y;j<std::min(y+tile,height);j++) for(uint32_t i=x;i<std::min(x+tile,width);i++) {
                    Pixel p{vec4(0),vec4(0),vec4(0)};
                    for(uint32_t sample=0;sample<cfg.samples;sample++)
                        kernel.integrate({i+region.x,j+region.y},sample,p);
                    size_t index=size_t(j)*width+i;
                    film.radiance[index]=vec3(p.color)*scale;
                    film.albedo[index]=vec3(p.albedo)*scale;
                    film.normal[index]=vec3(p.normal)*scale;
                    film.depth[index]=p.normal.w*scale;
                }
                std::scoped_lock lock(mutex);
                ++stats.tilesDone;
                if(report && !problem) report(stats);
            }
        } catch(...) {
            next=stats.tilesTotal;
            std::scoped_lock lock(mutex);
            if(!problem) problem=std::current_exception();
        }
    };
    if(!workers) workers=std::max(std::thread::hardware_concurrency(),1u);
    std::vector<std::jthread> pool;
    for(unsigned i=1;i<std::min(workers,stats.tilesTotal);++i) pool.emplace_back(run);
    run();
    pool.clear();
    if(problem) std::rethrow_exception(problem);
    data.check();
    return film;
}
} // namespace runeal

#else
namespace runeal {
bool supportsReferenceTracing(){return false;}
Film traceReference(const Scene&,TraceSettings,std::function<void(const TraceProgress&)>,unsigned) {
    throw std::runtime_error("Reference tracer disabled. Build with -DRUNEAL_EMBREE=ON and Embree 4.");
}
}
#endif

