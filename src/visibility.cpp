#include "visibility.hpp"
#include "workers.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <map>
#include <stdexcept>
#include <tuple>
#include <unordered_map>

namespace runeal::detail {
namespace {
constexpr uint32_t movingBit=1u<<31;

struct Plane {
    vec3 n;
    float d;
    vec3 absN;
};

struct Frustum {
    Plane planes[6];
    vec4 depth;
    Frustum(const mat4& clip,vec2 guard) {
        mat4 t=glm::transpose(clip);
        depth=t[3];
        auto set=[&](int i,vec4 p) {
            planes[i]={vec3(p),p.w,glm::abs(vec3(p))};
        };
        set(0,t[3]*guard.x+t[0]); set(1,t[3]*guard.x-t[0]);
        set(2,t[3]*guard.y+t[1]); set(3,t[3]*guard.y-t[1]);
        set(4,t[2]);              set(5,t[3]-t[2]);
    }
    // Classify a whole cluster first. Only clusters crossing a plane
    // require individual per-instance tests against that plane.
    int classify(vec3 center,vec3 extent) const {
        int mask=0;
        for(int i=0;i<6;i++) {
            auto& p=planes[i];
            float d=glm::dot(p.n,center)+p.d;
            float r=glm::dot(p.absN,extent);
            if(d < -r) return -1;
            if(d < r) mask|=1<<i;
        }
        return mask;
    }
    bool contains(vec3 center,vec3 extent,unsigned mask=63) const {
        while(mask) {
            auto& p=planes[std::countr_zero(mask)];
            if(glm::dot(p.n,center)+p.d+glm::dot(p.absN,extent)<0) return false;
            mask&=mask-1;
        }
        return true;
    }
};

struct Item {
    vec3 center;
    float wind;
    vec3 extent;
    float radius;
    float minDistance,maxDistance,lodDistance,minPixels;
    uint32_t index;
    vec3 expanded(float strength) const {return extent+strength*wind;}
};

struct Shape {
    Bounds local;
    float wind;
    explicit Shape(const Scene& scene,const Model& model) {
        auto& base=scene.get(model.mesh);
        local=base.bounds;
        wind=base.windExtent;
        auto include=[&](MeshId mesh){
            if(!mesh) return;
            auto& other=scene.get(mesh);
            local.expand(other.bounds.min);local.expand(other.bounds.max);
            wind=std::max(wind,other.windExtent);
        };
        auto levels=scene.rasterLods(model.mesh);
        if(levels.empty()) include(model.farMesh);
        for(auto& level:levels) include(level.mesh);
    }
    Item bounds(const Instance& obj,uint32_t index,std::span<const mat4> palette={}) const {
        Bounds b;
        if(palette.empty()) b=local.transformed(obj.world);
        else for(auto& joint:palette) {
            auto part=local.transformed(joint);
            b.expand(part.min);b.expand(part.max);
        }
        auto& m=obj.model;
        return {b.center(),wind,b.extent(),glm::length(b.extent()),m.minDistance,m.maxDistance,
                m.lodDistance,m.minPixelRadius,index};
    }
};

// A caster that can shade a visible point lies on a ray from the point
// toward the sun. Keep only those eye-frustum planes that such a ray can
// never leave. The infinite cone includes fog samples in front of the near
// clip plane, and separate cones account for the reflected view of the lake.
struct Receivers {
    Plane planes[4]{};
    unsigned count=0;
    void build(const Views& v,unsigned eye,float pad) {
        auto t=glm::transpose(v.clip[eye]);
        for(int i=0;i<4;++i) {
            vec4 edge=t[3]*v.guard[i/2]+(i%2?-t[i/2]:t[i/2]);
            vec3 n(edge);
            float length=glm::length(n);
            if(glm::dot(n,v.sun)>1.e-5f*length)
                planes[count++]={n,edge.w+pad*length,glm::abs(n)};
        }
    }
    bool reachable(vec3 center,vec3 extent) const {
        for(unsigned i=0;i<count;++i) {
            auto& p=planes[i];
            if(glm::dot(p.n,center)+p.d+glm::dot(p.absN,extent)<0) return false;
        }
        return true;
    }
};

struct Pass {
    Frustum frustum;
    Receivers eye,lake;
    vec3 camera;
    float pixels,legacyLod,wind,water,footprint,windPixels;
    bool mirror,shadow,enabled,reflected;
    Pass(const Views& v,unsigned p)
        :frustum(v.clip[p],p<2?v.guard:vec2(1)),camera(v.eyes[0]),pixels(v.pixels[p]),
         wind(1.15f*std::abs(v.wind)),water(v.waterLevel),
         mirror(p==1),shadow(p>=2),enabled((!mirror || v.reflected) && (p!=3 || v.quality!=Quality::Draft)),
         reflected(v.reflected) {
        constexpr float factors[]={0.4f,0.72f,1.f,1.7f};
        legacyLod=factors[int(v.quality)];
        if(mirror && v.quality!=Quality::Ultra) legacyLod*=0.66f;
        // Ripple distortion broadens the effective footprint of reflected
        // detail. Leave the render target and the primary eye untouched.
        footprint=mirror?v.reflectionFootprint:1.f;
        // moveWind varies by at most (.52 + .21) * length(1,.16,.42)
        // around its mean. Measure in shadow texels, before the PCF taps.
        windPixels=0.81f*std::abs(v.wind)*pixels;
        if(shadow) {
            legacyLod*=p==2?0.74f:0.29f;
            // Include normal offset, PCF kernel, bilinear footprint and
            // rounding at the edge of a shadow texel.
            float pad=5.f/std::max(pixels,0.0001f)+0.002f;
            eye.build(v,0,pad);
            if(reflected) lake.build(v,1,pad);
        }
    }
    bool canCast(vec3 center,vec3 extent) const {
        return eye.reachable(center,extent) || (reflected && lake.reachable(center,extent));
    }
    bool accepts(const Model& m) const {
        return enabled && (!mirror || m.reflected) && (!shadow || m.castsShadow);
    }
    // Select using projected size in the actual render target. A narrow
    // field of view, supersampling or walking closer all restore detail.
    int select(const Item& item,std::span<const RasterLod> levels,bool hasFar) const {
        if(mirror && item.center.y+item.extent.y+wind*item.wind<water-0.035f) return -1;
        // Most scenery has no distance limit. Its perspective size uses
        // clip.w and its orthographic size is already known.
        bool legacy=levels.empty() && hasFar;
        if(legacy || item.minPixels>0 || item.minDistance>0 ||
           item.maxDistance<std::numeric_limits<float>::infinity()) {
            float distance=glm::length(item.center-camera);
            if(distance<item.minDistance || distance>item.maxDistance) return -1;
            if(item.minPixels>0) {
                float ppm=shadow?pixels:pixels/std::max(distance,0.01f);
                float r=item.wind==0?item.radius:glm::length(item.expanded(wind));
                if(r*ppm<item.minPixels) return -1;
            }
            if(legacy) return distance>item.lodDistance*legacyLod?1:0;
        }
        if(levels.empty()) return 0;
        float radius=pixels*item.radius*footprint;
        if(shadow) {
            // Four bilinear comparison taps span roughly three texels.
            // Geometry below that footprint does not resolve in the shadow.
            radius*=0.36f;
        } else {
            float z=glm::dot(frustum.depth,vec4(item.center,1.f));
            radius/=std::max(z-0.38f*item.radius,0.01f);
        }
        for(size_t i=0;i<levels.size();++i)
            if(radius<=levels[i].maxPixelRadius) return levels[i].mesh?int(i+1):-1;
        return 0;
    }
};

struct Choice {
    MeshId mesh;
    MaterialId material;
};

Choice choice(const Model& m,std::span<const RasterLod> levels,int selected) {
    if(selected==0) return {m.mesh,m.material};
    if(levels.empty()) return {m.farMesh,m.material};
    auto& level=levels[selected-1];
    return {level.mesh,level.material?level.material:m.material};
}
bool isBlend(const Material& m) {
    return m.blend || m.transmission>0;
}

uint32_t morton(vec3 p) {
    auto axis=[](float x) {
        uint32_t a=uint32_t(std::clamp(2.f*x+512.f,0.f,1023.f));
        a=(a|(a<<16))&0x030000ffu;
        a=(a|(a<<8))&0x0300f00fu;
        a=(a|(a<<4))&0x030c30c3u;
        return (a|(a<<2))&0x09249249u;
    };
    return axis(p.x)|(axis(p.z)<<1)|(axis(p.y)<<2);
}

struct Cluster {
    vec3 center,extent;
    float wind;
    uint32_t first,end;
};

struct Group {
    Model model;
    Shape shape;
    bool staticShadow,filtered;
    std::vector<Item> items;
    std::vector<Cluster> clusters;
    std::vector<std::vector<uint32_t>> bins;
    Group(const Scene& scene,const Model& m,bool fixed):model(m),shape(scene,m),
        staticShadow(fixed && shape.wind==0) {
        auto levels=scene.rasterLods(m.mesh);
        filtered=fixed && std::any_of(levels.begin(),levels.end(),
            [](const RasterLod& level){return level.filterWindShadow;});
        bins.resize(1+(levels.empty()?size_t(bool(m.farMesh)):levels.size()));
    }
    void build() {
        constexpr uint32_t block=32;
        if(items.size()>block) {
            std::vector<std::pair<uint32_t,uint32_t>> order;
            order.reserve(items.size());
            for(uint32_t i=0;i<items.size();i++) order.emplace_back(morton(items[i].center),i);
            std::sort(order.begin(),order.end());
            std::vector<Item> sorted;
            sorted.reserve(items.size());
            for(auto& key:order) sorted.push_back(items[key.second]);
            items.swap(sorted);
        }
        for(uint32_t i=0;i<items.size();i+=block) {
            Bounds b;
            float wind=0;
            uint32_t end=std::min(i+block,uint32_t(items.size()));
            for(uint32_t j=i;j<end;++j) {
                b.expand(items[j].center-items[j].extent);
                b.expand(items[j].center+items[j].extent);
                wind=std::max(wind,items[j].wind);
            }
            clusters.push_back({b.center(),b.extent(),wind,i,end});
        }
    }
    void view(const Pass& pass,const Scene& scene,DrawList& out,unsigned p,bool cached,int strip=-1) {
        if(!pass.accepts(model)) return;
        bool filter=pass.shadow && filtered && shape.wind*pass.windPixels<=1.125f;
        if(strip>=0 && !staticShadow && !filter) return;
        // A cached caster may be needed after the camera turns, even if
        // it cannot reach any receiver visible in this frame.
        bool testCast=pass.shadow && !staticShadow && !filter;
        auto levels=scene.rasterLods(model.mesh);
        for(auto& bin:bins) bin.clear();
        for(auto& c:clusters) {
            auto extent=c.extent+(c.wind*pass.wind+0.0001f);
            if(pass.mirror && c.center.y+extent.y<pass.water-0.035f) continue;
            int mask=pass.frustum.classify(c.center,extent);
            if(mask<0) continue;
            if(testCast && !pass.canCast(c.center,extent)) continue;
            for(uint32_t i=c.first;i<c.end;i++) {
                auto& item=items[i];
                if(mask && !pass.frustum.contains(item.center,item.expanded(pass.wind),unsigned(mask))) continue;
                if(testCast && !pass.canCast(item.center,item.expanded(pass.wind))) continue;
                int level=pass.select(item,levels,bool(model.farMesh));
                if(level>=0) bins[level].push_back(item.index);
            }
        }
        for(size_t i=0;i<bins.size();i++) {
            auto& bin=bins[i];
            if(bin.empty()) continue;
            // Four bilinear PCF taps cover more than three texels. Only
            // explicitly marked levels with motion inside that footprint
            // can be stored in the stable depth layer.
            bool stable=staticShadow || (filter && i && levels[i-1].filterWindShadow);
            if((cached && stable) || (strip>=0 && !stable)) continue;
            auto draw=choice(model,levels,int(i));
            out.batches[p].push_back({draw.mesh.index,draw.material.index,uint32_t(out.indices.size()),
                                      uint32_t(bin.size()),UINT32_MAX,false,stable,
                                      uint32_t(std::max(0,strip))});
            out.indices.insert(out.indices.end(),bin.begin(),bin.end());
        }
    }
};

struct Visible {
    uint32_t mesh,material,base,index;
    bool blend;
    float depth;
};

struct Candidate {
    Item bounds;
    uint32_t jointBase;
};

} // namespace

void DrawList::clear() {
    indices.clear();
    for(auto& list:batches) list.clear();
}

struct Visibility::Cache {
    uint64_t revision=0,materials=0;
    std::optional<Views> previous;
    std::vector<Group> groups;
    struct Part {size_t first,end; DrawList list;};
    std::vector<Part> parts;
    std::unique_ptr<Workers> workers;
    std::vector<uint32_t> special;
    std::vector<bool> blending;
    std::vector<Visible> visible;
    std::vector<Candidate> candidates;
    DrawList opaque;
    uint32_t count=0;

    void rebuild(const Scene& scene) {
        previous.reset();
        groups.clear(); special.clear(); blending.clear();
        for(auto& m:scene.materials()) blending.push_back(isBlend(m));
        using Key=std::tuple<uint32_t,uint32_t,uint32_t,bool,bool,bool>;
        std::map<Key,size_t> keys;
        uint32_t index=0;
        for(auto& instance:scene.statics()) {
            uint32_t i=index++;
            auto& m=instance.model;
            if(m.tint.a<=0) continue;
            auto levels=scene.rasterLods(m.mesh);
            if(m.skin || blending[m.material.index] || std::any_of(levels.begin(),levels.end(),
                [&](auto& l){return l.material && blending[l.material.index];})) {
                special.push_back(i);
                continue;
            }
            // The orthographic LOD is independent of the camera. Only
            // instances with camera-independent range and no wind can be
            // kept in a persistent depth layer.
            bool permanent=m.minDistance<=0 && m.maxDistance==std::numeric_limits<float>::infinity() &&
                           (!m.farMesh || !levels.empty());
            Key key{m.material.index,m.mesh.index,m.farMesh.index,m.reflected,m.castsShadow,permanent};
            auto [it,inserted]=keys.try_emplace(key,groups.size());
            if(inserted) groups.emplace_back(scene,m,permanent);
            auto& group=groups[it->second];
            group.items.push_back(group.shape.bounds(instance,i));
        }
        for(auto& g:groups) g.build();
        std::sort(groups.begin(),groups.end(),[](auto& a,auto& b) {
            return std::tie(a.model.material.index,a.model.mesh.index)<
                   std::tie(b.model.material.index,b.model.mesh.index);
        });
        parts.clear();
        if(scene.statics().size()>=16384) {
            if(!workers) workers=std::make_unique<Workers>(4);
            size_t chunk=std::max<size_t>(2048,scene.statics().size()/48);
            for(size_t i=0;i<groups.size();) {
                size_t first=i,n=0;
                do {n+=groups[i++].items.size();} while(i<groups.size() && n<chunk);
                parts.push_back({first,i,{}});
            }
        } else workers.reset();
        revision=scene.staticVersion();
        materials=scene.materialVersion();
    }
    void prepare(const Scene& scene,const Views& views) {
        // Light changes can edit emissive materials without changing the
        // opacity classification of any draw.
        if(materials!=scene.materialVersion() && blending.size()==scene.materials().size() &&
           std::equal(blending.begin(),blending.end(),scene.materials().begin(),
                      [](bool b,const Material& m){return b==isBlend(m);}))
            materials=scene.materialVersion();
        if(revision!=scene.staticVersion() || materials!=scene.materialVersion()) rebuild(scene);
        if(previous && *previous==views) return;
        opaque.clear();
        std::array<Pass,4> passes{{{views,0},{views,1},{views,2},{views,3}}};
        std::array<std::array<std::optional<Pass>,2>,2> updates;
        for(unsigned i=0;i<2;i++) {
            auto& shift=views.scroll[i];
            if(!shift.active()) continue;
            for(unsigned strip=0;strip<2;strip++) {
                auto& area=shift.exposed[strip];
                if(area.empty()) continue;
                auto& update=updates[i][strip].emplace(passes[i+2]);
                // Crop the culling planes only. Pixel density, projection
                // and the selected LOD remain the same across the seam.
                update.frustum=Frustum(area.crop(shift.size)*views.clip[i+2],vec2(1.0002f));
            }
        }
        auto visit=[&](size_t first,size_t end,DrawList& output) {
            for(unsigned p=0;p<4;p++) {
                auto& pass=passes[p];
                if(!pass.enabled) continue;
                bool scrolling=p>=2 && views.scroll[p-2].active();
                bool cached=scrolling || (p>=2 && (views.cachedShadows&(1u<<(p-2))));
                for(size_t i=first;i<end;++i) {
                    if(cached && groups[i].staticShadow) continue;
                    groups[i].view(pass,scene,output,p,cached);
                }
                if(scrolling) for(unsigned strip=0;strip<2;++strip) {
                    auto& update=updates[p-2][strip];
                    if(!update) continue;
                    for(size_t i=first;i<end;++i)
                        groups[i].view(*update,scene,output,p,false,int(strip));
                }
            }
        };
        if(workers) {
            workers->run(parts.size(),[&](size_t i) {
                auto& part=parts[i];
                part.list.clear();
                visit(part.first,part.end,part.list);
            });
            for(auto& part:parts) {
                auto offset=uint32_t(opaque.indices.size());
                auto& ids=part.list.indices;
                opaque.indices.insert(opaque.indices.end(),ids.begin(),ids.end());
                for(unsigned p=0;p<4;p++) for(auto batch:part.list.batches[p]) {
                    batch.first+=offset;
                    opaque.batches[p].push_back(batch);
                }
            }
        } else visit(0,groups.size(),opaque);
        count=0;
        for(auto& batch:opaque.batches[0]) count+=batch.count;
        previous=views;
    }
};

Visibility::Visibility():cache(std::make_unique<Cache>()) {}
Visibility::~Visibility()=default;
void Visibility::collect(const Scene& scene,const Views& views,std::span<const Instance> moving) {
    if(scene.statics().size()>=movingBit || moving.size()>=movingBit)
        throw std::length_error("Too many instances for indexed rendering");
    cache->prepare(scene,views);
    draws=cache->opaque;
    visible=cache->count;
    poses.clear();
    std::unordered_map<uint32_t,uint32_t> palettes;
    // Joint palettes, transformed bounds and all LOD extents are shared
    // by the main eye, the reflection and both shadow projections.
    auto& candidates=cache->candidates;
    candidates.clear();
    auto include=[&](const Instance& item,uint32_t idx) {
        auto& m=item.model;
        if(m.tint.a<=0) return;
        uint32_t base=UINT32_MAX;
        std::span<const mat4> palette;
        if(m.skin) {
            auto [it,inserted]=palettes.try_emplace(m.skin.index,uint32_t(poses.size()));
            if(inserted) {
                auto matrices=scene.jointMatrices(m.skin);
                poses.insert(poses.end(),matrices.begin(),matrices.end());
            }
            base=it->second;
            palette={poses.data()+base,scene.get(m.skin).joints.size()};
        }
        candidates.push_back({Shape(scene,m).bounds(item,idx,palette),base});
    };
    auto fixed=scene.statics();
    for(auto i:cache->special) include(fixed[i],i);
    for(uint32_t i=0;i<moving.size();i++) include(moving[i],movingBit|i);
    for(unsigned p=0;p<4;p++) {
        Pass pass(views,p);
        if(!pass.enabled) continue;
        auto& sorted=cache->visible;
        sorted.clear();
        for(auto& [b,base]:candidates) {
            auto& m=(b.index&movingBit?moving[b.index&~movingBit]:fixed[b.index]).model;
            if(!pass.accepts(m) || !pass.frustum.contains(b.center,b.expanded(pass.wind))) continue;
            if(pass.shadow && !pass.canCast(b.center,b.expanded(pass.wind))) continue;
            auto levels=scene.rasterLods(m.mesh);
            int level=pass.select(b,levels,bool(m.farMesh));
            if(level<0) continue;
            auto draw=choice(m,levels,level);
            bool blend=cache->blending[draw.material.index];
            if(blend && pass.shadow) continue;
            float depth=blend?glm::length(b.center-views.eyes[p]):0.f;
            sorted.push_back({draw.mesh.index,draw.material.index,base,b.index,blend,depth});
        }
        if(p==0) visible+=uint32_t(sorted.size());
        std::sort(sorted.begin(),sorted.end(),[](const Visible& a,const Visible& b) {
            if(a.blend!=b.blend) return !a.blend;
            if(a.blend && a.depth!=b.depth) return a.depth>b.depth;
            return std::tie(a.material,a.mesh,a.base)<std::tie(b.material,b.mesh,b.base);
        });
        auto& list=draws.batches[p];
        for(auto& x:sorted) {
            if(list.empty() || list.back().mesh!=x.mesh || list.back().material!=x.material ||
               list.back().staticShadow || list.back().jointBase!=x.base || list.back().first+list.back().count!=draws.indices.size())
                list.push_back({x.mesh,x.material,uint32_t(draws.indices.size()),0,x.base,x.blend});
            ++list.back().count;
            draws.indices.push_back(x.index);
        }
    }
}

} // namespace runeal::detail
