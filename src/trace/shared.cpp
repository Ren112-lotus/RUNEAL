#include "shared.hpp"
#include <algorithm>
#include <stdexcept>
#include <cmath>
#include <cstring>

namespace runeal {
void TraceSettings::setFStop(const Camera& camera,float number,float sensorWidth) {
    if(!(number>0 && sensorWidth>0 && size.width && size.height && camera.verticalFov>0 &&
         camera.verticalFov<180 && std::isfinite(number) && std::isfinite(sensorWidth)))
        throw std::invalid_argument("Invalid aperture or film gate");
    float sensorHeight=sensorWidth*float(size.height)/size.width;
    float focalLength=sensorHeight/(2.f*std::tan(glm::radians(camera.verticalFov*0.5f)));
    apertureRadius=focalLength/(2.f*number);
}
void TraceSettings::focusOn(const Camera& camera,vec3 point) {
    auto distance=glm::dot(point-camera.position,camera.direction());
    if(!(distance>0 && std::isfinite(distance)))
        throw std::invalid_argument("The focus point must be in front of the camera");
    focusDistance=distance;
}
} // namespace runeal

namespace runeal::tracing {
void validate(const TraceSettings& cfg) {
    auto area=cfg.window();
    if(!area.size.width || !area.size.height || area.size.width>cfg.size.width ||
       area.size.height>cfg.size.height || area.x>cfg.size.width-area.size.width ||
       area.y>cfg.size.height-area.size.height)
        throw std::invalid_argument("Crop outside the image");
    if(cfg.apertureBlades!=0 && (cfg.apertureBlades<3 || cfg.apertureBlades>24))
        throw std::invalid_argument("An iris needs 3..24 blades");
    if(cfg.samples==0 || cfg.samples>65536 || cfg.firstSample>0x00ffffffu-cfg.samples || cfg.bounces<1 || cfg.bounces>32 ||
       cfg.size.width==0 || cfg.size.height==0 || cfg.size.width>16384 || cfg.size.height>16384 ||
       cfg.volumeSteps<1 || cfg.volumeSteps>128 ||
       !(cfg.apertureRadius>=0 && cfg.focusDistance>=0 && cfg.highlightClamp>0))
        throw std::invalid_argument("Invalid trace configuration");
}
Film allocateFilm(Size sz) {
    Film film{sz};
    size_t count=size_t(sz.width)*sz.height;
    film.radiance.resize(count);
    film.normal.resize(count);
    film.albedo.resize(count);
    film.depth.resize(count);
    return film;
}

std::vector<Instance> gather(const Scene& scene,std::vector<PointLight>& lights) {
    std::vector<Instance> list;
    scene.gather(list,lights);
    std::erase_if(list,[&](const Instance& item) {
        const auto& m=item.model;
        if(m.tint.a<=0) return true;
        if(m.skin) return false;
        if(std::abs(glm::determinant(glm::mat3(item.world)))<1.e-12f) return true;
        auto mid=vec3(item.world*vec4(scene.get(m.mesh).bounds.center(),1));
        float distance=glm::length(mid-scene.camera.position);
        return distance<m.minDistance || distance>m.maxDistance;
    });
    return list;
}
std::vector<RayMaterial> materials(const Scene& scene) {
    std::vector<RayMaterial> table;
    auto map=[](TextureId image){return image?image.index+1:0u;};
    for(auto& m:scene.materials()) {
        vec3 attenuation=m.attenuationDistance>0
            ? -glm::log(glm::max(m.attenuationColor,vec3(1.e-8f)))/m.attenuationDistance
            : vec3(0);
        table.push_back({m.baseColor,vec4(m.emission,m.alphaCutoff),
        {m.roughness,m.metallic,m.normalScale,m.textureScale},{float(m.surface),m.indirect,m.occlusionStrength,m.blend?1.f:0.f},
        {map(m.albedo),map(m.normal),map(m.metalRough),map(m.emissive)},
        {map(m.occlusion),map(m.transmissionMap),map(m.thicknessMap),0},
        {m.ior,m.transmission,m.thickness,0},vec4(attenuation,0)});
    }
    return table;
}

std::vector<Vertex> posed(const Scene& scene,const Mesh& mesh,SkinId skin) {
    auto matrices=scene.jointMatrices(skin);
    auto result=mesh.vertices;
    for(size_t i=0;i<result.size();i++) {
        auto& v=result[i];
        auto& influence=mesh.influences[i];
        mat4 skinning(0);
        for(int j=0;j<4;j++) skinning+=matrices.at(influence.joints[j])*influence.weights[j];
        v.position=vec3(skinning*vec4(v.position,1));
        v.normal=glm::normalize(glm::transpose(glm::inverse(glm::mat3(skinning)))*v.normal);
    }
    return result;
}
TraceFrame prepareFrame(const Scene& scene,const TraceSettings& cfg,std::vector<PointLight> lights) {
    auto& env=scene.sky;
    auto& cam=scene.camera;
    auto& water=scene.water;
    float aspect=float(cfg.size.width)/cfg.size.height;
    cam.view();
    cam.projection(aspect);
    float span=std::tan(glm::radians(cam.verticalFov*0.5f));
    vec3 forward=cam.direction();
    vec3 right=glm::normalize(glm::cross(forward,cam.up));
    vec3 up=glm::cross(right,forward);
    if(!(glm::length(env.sunDirection)>0 && env.fogHeight>0 && water.clarity>0 &&
         env.mistDensity>=0 && env.mistHeight>0 && env.mistVariation>=0 &&
         env.mistVariation<=1 && std::abs(env.anisotropy)<1 && env.fogDensity>=0))
        throw std::invalid_argument("Invalid sky or water");
    TraceFrame frame{};
    frame.eye=vec4(cam.position,float(scene.time));
    frame.forward=vec4(forward,span);
    frame.right=vec4(right,aspect);
    frame.up=vec4(up,span*2/cfg.size.height);
    frame.sun=vec4(glm::normalize(env.sunDirection),env.sunRadius);
    frame.sunlight=vec4(env.sunlight,env.clouds);
    frame.ambient=vec4(env.ambient,env.night);
    frame.zenith=vec4(env.zenith,env.aurora);
    frame.horizon=vec4(env.horizon,env.wind);
    frame.fog=vec4(env.fog,env.fogDensity);
    frame.mist={env.fogHeight,env.shafts,cam.nearPlane,cam.farPlane};
    frame.aerial={env.mistDensity,env.mistHeight,env.mistVariation,env.anisotropy};
    frame.water={water.level,water.waves,water.clarity,water.enabled?1.f:0.f};
    frame.shallow=vec4(water.shallow,water.foam);
    frame.deep=vec4(water.deep,std::min(1.95f,0.055f+0.016f*glm::dot(water.windVelocity,water.windVelocity)));
    frame.panorama={std::cos(env.panoramaRotation),std::sin(env.panoramaRotation),
                    env.panoramaIntensity,env.panorama?(env.panorama->hasTransmittance()?1.f:0.f):-1.f};
    float focus=cfg.focusDistance>0?cfg.focusDistance:glm::distance(cam.target,cam.position);
    frame.lens={cfg.apertureRadius,focus,cfg.highlightClamp,float(cfg.apertureBlades)};
    std::erase_if(lights,[](auto& a){return a.light.intensity<=0 || a.light.radius<=0;});
    if(lights.size()>maxLights) {
        auto relevance=[&](PointLight l){
            vec3 p=l.position-cam.position;
            return l.light.intensity*l.light.radius/(glm::dot(p,p)+1);
        };
        std::partial_sort(lights.begin(),lights.begin()+maxLights,lights.end(),
                          [&](auto& a,auto& b){return relevance(a)>relevance(b);});
        lights.resize(maxLights);
    }
    frame.screen={cfg.size.width,cfg.size.height,cfg.samples,cfg.bounces};
    frame.settings={cfg.seed,uint32_t(lights.size()),cfg.firstSample,cfg.volumeSteps};
    for(size_t i=0;i<lights.size();i++)
        frame.lights[i]={vec4(lights[i].position,lights[i].light.radius),
                        vec4(lights[i].light.color,lights[i].light.intensity)};
    return frame;
}

// A reproducible fingerprint keeps exposures from separate shots out of
// the same accumulation. Sampling ranges and display processing may differ.
Film exposure(const Scene& scene,const TraceSettings& cfg,TraceFrame frame) {
    const auto crop=cfg.window();
    auto out=allocateFilm(crop.size);
    out.origin={crop.x,crop.y};
    out.gate=cfg.size;
    out.firstSample=cfg.firstSample;
    out.samples=cfg.samples;
    uint64_t hash=0x85531dc6a1b23c6dull;
    auto add=[&](uint64_t word) {
        hash=(hash^word)*0x9e3779b185ebca87ull;
        hash^=hash>>31;
    };
    auto bytes=[&](const void* data,size_t size) {
        add(size);
        auto p=static_cast<const unsigned char*>(data);
        while(size>=8) {
            uint64_t word;
            std::memcpy(&word,p,8);
            add(word);
            p+=8;
            size-=8;
        }
        if(size) {
            uint64_t word=0;
            std::memcpy(&word,p,size);
            add(word);
        }
    };
    auto array=[&](const auto& items){bytes(items.data(),items.size()*sizeof(*items.data()));};
    frame.screen.z=0;
    frame.settings.z=0;
    bytes(&frame,offsetof(TraceFrame,lights)+sizeof(Lamp)*frame.settings.y);
    add(scene.water.waveSeed);
    bytes(&scene.water.windVelocity,sizeof(vec2));
    if(scene.sky.panorama) array(scene.sky.panorama->rgba16f());
    for(auto& tex:scene.textures()) {
        add(tex.width);
        array(tex.rgba);
    }
    array(materials(scene));
    for(auto& mesh:scene.meshes()) {
        array(mesh.vertices);
        array(mesh.indices);
        array(mesh.influences);
    }
    std::vector<PointLight> lights;
    for(auto& item:gather(scene,lights)) {
        auto& m=item.model;
        bytes(&item.world,sizeof(mat4));
        bytes(&m.tint,sizeof(vec4));
        bytes(&m.waterlineRadius,sizeof(float));
        add(m.mesh.index);
        add(m.material.index);
        add(unsigned(m.castsShadow)+2u*unsigned(m.reflected));
        if(m.skin) array(scene.jointMatrices(m.skin));
    }
    out.sequence=hash?hash:1;
    return out;
}
} // namespace runeal::tracing
