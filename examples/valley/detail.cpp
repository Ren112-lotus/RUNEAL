#include "layers.hpp"
#include "cache.hpp"

#include <meshoptimizer.h>

#include <algorithm>
#include <map>
#include <set>

namespace valley {
namespace {

struct Step {
    float pixels;
    size_t faces;
    float error;
};

struct Reduction {
    MeshId source;
    std::vector<Step> steps;
    bool tiled,summit;
    std::vector<std::vector<uint32_t>> faces;
};

// Reduce in descending order of projected size. Every level indexes the
// original vertex set. Only the selected indices are cached on disk.
void simplify(const Mesh& input,Reduction& job) {
    size_t nv=input.vertices.size();
    std::span<const uint32_t> from=input.indices;
    auto position=&input.vertices.front().position.x;
    for(size_t i=0;i<job.steps.size();i++) {
        auto step=job.steps[i];
        auto& out=job.faces[i];
        out.clear();
        if(!step.faces || from.size()<=step.faces*3) continue;
        out.resize(from.size());
        unsigned flags=job.tiled?meshopt_SimplifyLockBorder:meshopt_SimplifyPrune;
        if(from.size()<nv) flags|=meshopt_SimplifySparse;
        size_t count;
        if(job.summit) {
            // A snow line crossing basalt is visible even across a flat
            // slope. Include its colour gradient in the collapse cost.
            constexpr float weights[]={0.012f,0.014f,0.022f};
            count=meshopt_simplifyWithAttributes(out.data(),from.data(),from.size(),position,nv,
                  sizeof(Vertex),&input.vertices.front().color.x,sizeof(Vertex),weights,3,nullptr,
                  step.faces*3,step.error,flags,nullptr);
        } else {
            count=meshopt_simplify(out.data(),from.data(),from.size(),position,nv,
                                   sizeof(Vertex),step.faces*3,step.error,flags);
        }
        if(!count || count>=from.size()*9/10) {out.clear();continue;}
        out.resize(count);
        meshopt_optimizeVertexCache(out.data(),out.data(),count,nv);
        from=out;
    }
}
void install(Scene& scene,Reduction& job) {
    std::vector<RasterLod> lods;
    for(size_t i=0;i<job.steps.size();i++) {
        auto step=job.steps[i];
        if(!step.faces) {
            lods.push_back({step.pixels,{}});
            continue;
        }
        if(job.faces[i].empty()) continue;
        auto& input=scene.get(job.source);
        Mesh mesh;
        mesh.indices=std::move(job.faces[i]);
        size_t nv=input.vertices.size(),count=mesh.indices.size();
        mesh.vertices.resize(std::min(nv,count));
        auto size=meshopt_optimizeVertexFetch(mesh.vertices.data(),mesh.indices.data(),count,
                                              input.vertices.data(),nv,sizeof(Vertex));
        mesh.vertices.resize(size);
        mesh.vertices.shrink_to_fit();
        mesh.indices.shrink_to_fit();
        auto id=scene.mesh(std::move(mesh));
        lods.push_back({step.pixels,id});
    }
    std::reverse(lods.begin(),lods.end());
    if(!lods.empty()) scene.setRasterLods(job.source,std::move(lods));
}

struct FoliagePlan {
    AtlasPlan atlas;
    float pixels;
    float proxy=0;
};
FoliagePlan plan(Detail kind) {
    switch(kind) {
    case Detail::Forest:  return {{192,7,0.30f},399,822};
    case Detail::Flowers: return {{192,6,0.34f},86,209};
    case Detail::Leaves:  return {{128,5,0.36f},77,190};
    case Detail::Grass:   return {{96,4,0.28f},45,99};
    default:              return {{96,4,0.30f},72,186};
    }
}

} // namespace

bool World::prepareRaster(const std::filesystem::path& cache,Loading* progress) {
    if(quality!=Quality::Ultra || details.empty()) return false;
    if(progress) progress->begin(Loading::Geometry);
    std::vector<Reduction> jobs;
    auto chain=[&](Model model,std::initializer_list<Step> steps,bool tiled=false) {
        jobs.push_back({model.mesh,steps,tiled,false,{}});
        jobs.back().faces.resize(steps.size());
    };
    std::map<std::pair<Detail,uint32_t>,std::vector<Model>> groups;
    std::set<uint32_t> scheduled;
    for(auto& [m,kind]:details) {
        if(!scheduled.insert(m.mesh.index).second) continue;
        size_t triangles=scene.get(m.mesh).indices.size()/3;
        switch(kind) {
        case Detail::Mountain:
            if(scene.get(m.mesh).bounds.max.y>393.f) {
                chain(m,{{680,23500,0.003f},{370,15000,0.006f},{185,8750,0.011f}},true);
                jobs.back().summit=true;
            } else chain(m,{{680,16100,0.0028f},{370,5330,0.005f},{185,2410,0.009f}},true);
            break;
        case Detail::Ridge:
            chain(m,{{1000,triangles/3,0.0012f},{420,triangles/8,0.0024f}},true);
            break;
        case Detail::Cliff:
            chain(m,{{196,1050,0.009f},{83,296,0.025f},{31,88,0.06f},{13,32,0.12f},{6,16,0.2f}});
            break;
        case Detail::Rock:
            chain(m,{{760,13600,0.003f},{320,3720,0.006f},{145,1060,0.013f},{62,298,0.03f},
                           {26,86,0.06f},{10,28,0.15f}});
            break;
        case Detail::Pebble:
            chain(m,{{98,245,0.021f},{38,83,0.054f},{15,30,0.13f},{5,12,0.21f}});
            break;
        case Detail::Moss:
            // The underlying stone already carries the same lichen mask.
            chain(m,{{340,3200,0.005f},{140,1030,0.013f},{75,0,0}});
            break;
        case Detail::Building:
            if(triangles>=8000)
                chain(m,{{1150,triangles/4,0.00048f},{530,triangles/11,0.001f},
                               {210,triangles/22,0.0025f}});
            break;
        case Detail::Bark:
            chain(m,{{2700,114000,0.0004f},{1350,49600,0.00082f},{630,16000,0.0017f},{270,5810,0.0037f}});
            break;
        case Detail::Limb:
            chain(m,{{790,2120,0.0027f},{376,670,0.0065f},{145,110,0.021f},{63,42,0.046f},{23,16,0.08f}});
            break;
        case Detail::Twigs:
            chain(m,{{214,190,0.006f},{86,57,0.017f},{33,17,0.043f},{12,0,0}});
            break;
        case Detail::Swallow:
            chain(m,{{640,6280,0.00097f},{223,1470,0.0023f},{82,378,0.009f},{31,134,0.023f}});
            break;
        case Detail::Lily:
            if(triangles>300)
                chain(m,{{328,triangles/5,0.0035f},{145,triangles/14,0.009f},{64,triangles/26,0.021f}});
            break;
        default:
            groups[{kind,m.material.index}].push_back(m);
            break;
        }
    }
    Checksum key;
    if(!cache.empty()) {
        key.value(seed);
        key.value(MESHOPTIMIZER_VERSION);
        for(auto& [model,kind]:details) {
            auto& input=scene.get(model.mesh);
            key.value(kind);
            key.value(model.mesh.index);
            key.value(model.material.index);
            key.add(std::span(input.vertices));
            key.add(std::span(input.indices));
        }
        for(auto& job:jobs) {
            key.value(job.tiled); key.value(job.summit);
            for(auto& step:job.steps) {
                key.value(step.faces); key.value(step.error);
            }
        }
    }

    std::vector<LayerAtlas> atlases;
    for(auto& [index,models]:groups) {
        auto p=plan(index.first);
        key.value(p.atlas.edge);
        key.value(p.atlas.slices);
        atlases.push_back(makeAtlas(scene,models,p.atlas));
    }
    auto path=cache/"Ultra.rld";
    auto restore=[&] {
        CacheInput reader(path,key.digest());
        for(auto& job:jobs) for(auto& indices:job.faces)
            if(!reader.indices(indices,scene.get(job.source))) return false;
        for(auto& atlas:atlases)
            if(!reader.textures(atlas.colour,atlas.normals)) return false;
        return reader.complete();
    };
    bool hit=!cache.empty() && restore();
    if(!hit) {
        // Schedule the largest models first. No worker mutates the scene
        // or depends on the insertion order of assets in the final scene.
        std::vector<size_t> order(jobs.size());
        for(size_t i=0;i<jobs.size();i++) order[i]=i;
        std::sort(order.begin(),order.end(),[&](size_t a,size_t b) {
            return scene.get(jobs[a].source).indices.size()>scene.get(jobs[b].source).indices.size();
        });
        runeal::detail::Workers workers;
        workers.run(order.size(),[&](size_t i) {
            if(progress) progress->check();
            auto& job=jobs[order[i]];
            simplify(scene.get(job.source),job);
        });
        if(progress) progress->begin(Loading::Layers);
        size_t k=0;
        for(auto& [index,models]:groups) {
            if(progress) progress->check();
            auto& atlas=atlases[k++];
            // A truncated file may already have populated part of a map.
            std::fill(atlas.colour.rgba.begin(),atlas.colour.rgba.end(),0);
            std::fill(atlas.normals.rgba.begin(),atlas.normals.rgba.end(),0);
            bakeLayers(scene,models,plan(index.first).atlas,atlas,workers);
        }
        if(progress) progress->check();
        if(!cache.empty()) {
            CacheOutput writer(path,key.digest());
            if(writer.available()) {
                for(auto& job:jobs) for(auto& faces:job.faces) writer.indices(faces);
                for(auto& atlas:atlases) writer.textures(atlas.colour,atlas.normals);
                writer.finish();
            }
        }
    }
    if(progress) progress->begin(Loading::Finalize);
    for(auto& job:jobs) install(scene,job);
    size_t k=0;
    for(auto& [index,models]:groups) {
        auto p=plan(index.first);
        auto& atlas=atlases[k++];
        trimLayers(scene,models,p.atlas,atlas);
        atlas.material.albedo=scene.texture(std::move(atlas.colour));
        atlas.material.normal=scene.texture(std::move(atlas.normals));
        auto material=scene.material(atlas.material);
        for(size_t i=0;i<models.size();i++) {
            std::vector<RasterLod> levels{{p.pixels,scene.mesh(std::move(atlas.proxies[i])),material,
                                          index.first==Detail::Forest}};
            if(p.proxy>p.pixels && models[i].farMesh) levels.push_back({p.proxy,models[i].farMesh});
            auto authored=scene.rasterLods(models[i].mesh);
            levels.insert(levels.end(),authored.begin(),authored.end());
            scene.setRasterLods(models[i].mesh,std::move(levels));
        }
    }
    details.clear();
    return hit;
}

} // namespace valley
