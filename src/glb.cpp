#include <runeal/gltf.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <json.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <fstream>
#include <map>
#include <set>
#include <stdexcept>
#include <tuple>

namespace runeal {
namespace {
using Json=nlohmann::json;
constexpr int u16=5123,u32=5125,f32=5126;
static_assert(std::endian::native==std::endian::little && sizeof(vec3)==12 && sizeof(mat4)==64);

Json field(vec3 v) {return {v.x,v.y,v.z};}
Json field(vec4 v) {return {v.x,v.y,v.z,v.w};}
void pad(std::vector<uint8_t>& data) {
    while(data.size()%4) data.push_back(0);
}
template<class T> void append(std::vector<uint8_t>& data,std::span<const T> values) {
    if(data.size()+values.size_bytes()>UINT32_MAX) throw std::length_error("GLB exceeds 4 GiB");
    auto p=reinterpret_cast<const uint8_t*>(values.data());
    if(!values.empty()) data.insert(data.end(),p,p+values.size_bytes());
}

struct Encoder {
    const Scene& scene;
    Json file={{"asset",{{"version","2.0"},{"generator","Runeal"}}},{"scene",0}};
    std::vector<uint8_t> binary;
    std::set<std::string> extensions;
    std::map<uint32_t,size_t> textures,joints,nodes;
    std::map<std::tuple<uint32_t,float,float,float,float>,size_t> materials;
    std::map<std::tuple<uint32_t,size_t,bool>,size_t> meshes;
    std::map<std::tuple<uint32_t,float,bool>,Json> streams;
    std::map<uint32_t,size_t> indices;

    size_t insert(const char* name,Json value) {
        auto& values=file[name];
        values.push_back(std::move(value));
        return values.size()-1;
    }
    size_t nodeId(Entity id) const {
        if(!scene.alive(id) || !nodes.contains(id.index))
            throw std::invalid_argument("Joint or track outside export root");
        return nodes.at(id.index);
    }
    template<class T> size_t view(std::span<const T> values,int target=0) {
        pad(binary);
        Json object={{"buffer",0},{"byteOffset",binary.size()},{"byteLength",values.size_bytes()}};
        if(target) object["target"]=target;
        append(binary,values);
        return insert("bufferViews",std::move(object));
    }
    template<class T> size_t accessor(const std::vector<T>& values,const char* type,
                                      int component=f32,int target=0,Json limits=Json::object()) {
        if(values.empty()) throw std::invalid_argument("Empty GLB accessor");
        limits["bufferView"]=view<T>(values,target);
        limits["type"]=type;
        limits["componentType"]=component;
        limits["count"]=values.size();
        return insert("accessors",std::move(limits));
    }
    Json texture(TextureId id) {
        if(!textures.contains(id.index)) {
            auto png=scene.get(id).encodePng();
            size_t image=insert("images",{{"bufferView",view<uint8_t>(png)},{"mimeType","image/png"}});
            textures[id.index]=insert("textures",{{"source",image}});
        }
        return {{"index",textures.at(id.index)}};
    }
    size_t material(const Model& model) {
        auto t=model.tint;
        auto key=std::make_tuple(model.material.index,t.r,t.g,t.b,t.a);
        if(materials.contains(key)) return materials.at(key);
        auto& m=scene.get(model.material);
        Json pbr={{"baseColorFactor",field(glm::clamp(m.baseColor*t,0.f,1.f))},
                  {"metallicFactor",glm::clamp(m.metallic,0.f,1.f)},
                  {"roughnessFactor",glm::clamp(m.roughness,0.f,1.f)}};
        if(m.albedo) pbr["baseColorTexture"]=texture(m.albedo);
        if(m.metalRough) pbr["metallicRoughnessTexture"]=texture(m.metalRough);
        bool volume=m.thickness>0 || m.thicknessMap || m.attenuationDistance>0;
        Json result={{"pbrMetallicRoughness",std::move(pbr)},{"doubleSided",!volume}};
        if(m.blend) result["alphaMode"]="BLEND";
        else if(m.alphaCutoff>0) {
            result["alphaMode"]="MASK";
            result["alphaCutoff"]=m.alphaCutoff;
        }
        if(m.normal) {
            result["normalTexture"]=texture(m.normal);
            result["normalTexture"]["scale"]=m.normalScale;
        }
        if(m.occlusion) {
            result["occlusionTexture"]=texture(m.occlusion);
            result["occlusionTexture"]["strength"]=glm::clamp(m.occlusionStrength,0.f,1.f);
        }
        if(m.emissive) result["emissiveTexture"]=texture(m.emissive);
        float power=std::max({1.f,m.emission.x,m.emission.y,m.emission.z});
        result["emissiveFactor"]=field(glm::max(vec3(0),m.emission/power));
        if(power>1) {
            extensions.insert("KHR_materials_emissive_strength");
            result["extensions"]["KHR_materials_emissive_strength"]["emissiveStrength"]=power;
        }
        if(m.surface==Surface::Unlit && m.ior==1.5f && !volume &&
           m.transmission==0 && !m.transmissionMap) {
            extensions.insert("KHR_materials_unlit");
            result["extensions"]["KHR_materials_unlit"]=Json::object();
        }
        if(m.ior!=1.5f) {
            extensions.insert("KHR_materials_ior");
            result["extensions"]["KHR_materials_ior"]["ior"]=m.ior;
        }
        if(m.transmission>0 || m.transmissionMap || volume) {
            extensions.insert("KHR_materials_transmission");
            auto& optical=result["extensions"]["KHR_materials_transmission"];
            optical["transmissionFactor"]=m.transmission;
            if(m.transmissionMap) optical["transmissionTexture"]=texture(m.transmissionMap);
        }
        if(volume) {
            extensions.insert("KHR_materials_volume");
            auto& medium=result["extensions"]["KHR_materials_volume"];
            medium["thicknessFactor"]=m.thickness;
            if(m.thicknessMap) medium["thicknessTexture"]=texture(m.thicknessMap);
            medium["attenuationColor"]=field(m.attenuationColor);
            if(m.attenuationDistance>0) medium["attenuationDistance"]=m.attenuationDistance;
        }
        return materials[key]=insert("materials",std::move(result));
    }
    const Json& attributes(const Model& model) {
        auto& mesh=scene.get(model.mesh);
        float scale=scene.get(model.material).textureScale;
        auto key=std::make_tuple(model.mesh.index,scale,bool(model.skin));
        if(streams.contains(key)) return streams.at(key);
        auto& attrs=streams[key];
        std::vector<vec3> position,normal;
        std::vector<vec4> color;
        std::vector<vec2> uv;
        for(auto& v:mesh.vertices) {
            position.push_back(v.position);
            normal.push_back(glm::dot(v.normal,v.normal)>1e-12f?glm::normalize(v.normal):vec3(0,1,0));
            color.push_back(glm::clamp(v.color,0.f,1.f));
            uv.push_back(v.uv*scale);
        }
        constexpr int vertex=34962;
        attrs["POSITION"]=accessor(position,"VEC3",f32,vertex,
                                   {{"min",field(mesh.bounds.min)},{"max",field(mesh.bounds.max)}});
        attrs["NORMAL"]=accessor(normal,"VEC3",f32,vertex);
        attrs["COLOR_0"]=accessor(color,"VEC4",f32,vertex);
        attrs["TEXCOORD_0"]=accessor(uv,"VEC2",f32,vertex);
        if(model.skin) {
            std::vector<glm::u16vec4> bones;
            std::vector<vec4> weights;
            for(auto& influence:mesh.influences) {
                bones.emplace_back(influence.joints);
                weights.push_back(influence.weights);
            }
            attrs["JOINTS_0"]=accessor(bones,"VEC4",u16,vertex);
            attrs["WEIGHTS_0"]=accessor(weights,"VEC4",f32,vertex);
        }
        return attrs;
    }
    size_t mesh(const Model& model) {
        size_t m=material(model);
        auto key=std::make_tuple(model.mesh.index,m,bool(model.skin));
        if(meshes.contains(key)) return meshes.at(key);
        if(!indices.contains(model.mesh.index))
            indices[model.mesh.index]=accessor(scene.get(model.mesh).indices,"SCALAR",u32,34963);
        Json part={{"attributes",attributes(model)},{"indices",indices.at(model.mesh.index)},{"material",m}};
        return meshes[key]=insert("meshes",{{"primitives",Json::array({part})}});
    }
    size_t skin(SkinId id) {
        if(joints.contains(id.index)) return joints.at(id.index);
        auto& rig=scene.get(id);
        Json list=Json::array();
        for(auto joint:rig.joints) list.push_back(nodeId(joint));
        return joints[id.index]=insert("skins",{{"joints",list},{"inverseBindMatrices",accessor(rig.inverseBind,"MAT4")}});
    }
    void animation(const Animation& clip) {
        if(clip.tracks.empty()) return;
        Json channels=Json::array(),samplers=Json::array();
        for(auto& track:clip.tracks) {
            track.sample(0); // Check key count and interpolation layout.
            if(track.times.front()<0 || std::adjacent_find(track.times.begin(),track.times.end(),
                [](float a,float b){return !(a<b);})!=track.times.end())
                throw std::invalid_argument("Invalid animation time sequence");
            size_t input=accessor(track.times,"SCALAR",f32,0,
                                  {{"min",{track.times.front()}},{"max",{track.times.back()}}});
            size_t output;
            if(track.channel==Channel::Rotation) output=accessor(track.values,"VEC4");
            else {
                std::vector<vec3> translation(track.values.begin(),track.values.end());
                output=accessor(translation,"VEC3");
            }
            const char* mode=track.interpolation==Interpolation::Step?"STEP":
                             track.interpolation==Interpolation::CubicSpline?"CUBICSPLINE":"LINEAR";
            const char* path=track.channel==Channel::Rotation?"rotation":
                             track.channel==Channel::Scale?"scale":"translation";
            Json target={{"node",nodeId(track.target)},{"path",path}};
            channels.push_back({{"sampler",samplers.size()},{"target",target}});
            samplers.push_back({{"input",input},{"output",output},{"interpolation",mode}});
        }
        insert("animations",{{"name",clip.name},{"channels",channels},{"samplers",samplers}});
    }
    void hierarchy(const GltfAsset& asset) {
        auto order=asset.root?std::vector<Entity>{asset.root}:scene.roots();
        size_t rootCount=order.size();
        Json roots=Json::array();
        for(size_t i=0;i<order.size();i++) {
            nodes.emplace(order[i].index,i);
            auto children=scene.children(order[i]);
            order.insert(order.end(),children.begin(),children.end());
            if(i<rootCount) roots.push_back(i);
        }
        // Joint matrices place skinned geometry directly in scene space.
        // Export such primitives at the scene root. A node that also
        // carries lights, child transforms, animation or a joint must keep
        // its original identity in the hierarchy.
        std::set<uint32_t> referenced,detached;
        for(auto& clip:asset.animations) for(auto& track:clip.tracks)
            referenced.insert(track.target.index);
        auto rememberJoints=[&](const Model& model) {
            if(model.skin) for(auto joint:scene.get(model.skin).joints)
                referenced.insert(joint.index);
        };
        for(auto id:order) if(auto& model=scene.node(id).model) rememberJoints(*model);
        if(!asset.root) for(auto& instance:scene.statics()) rememberJoints(instance.model);
        for(auto id:order) {
            auto& node=scene.node(id);
            if(node.model && node.model->skin && scene.children(id).empty() &&
               !node.light && !referenced.contains(id.index)) {
                detached.insert(id.index);
                if(nodeId(id)>=rootCount) roots.push_back(nodeId(id));
            }
        }
        std::vector<Json> separate;
        for(auto id:order) {
            const auto& node=scene.node(id);
            if(detached.contains(id.index)) {
                insert("nodes",{{"name",node.name},{"mesh",mesh(*node.model)},
                                {"skin",skin(node.model->skin)}});
                continue;
            }
            auto& t=node.local;
            auto q=glm::normalize(t.rotation);
            Json result={{"name",node.name},{"translation",field(t.position)},
                         {"rotation",{q.x,q.y,q.z,q.w}},{"scale",field(t.scale)}};
            for(auto child:scene.children(id)) if(!detached.contains(child.index))
                result["children"].push_back(nodeId(child));
            if(node.model) {
                if(node.model->skin) {
                    separate.push_back({{"name",node.name+" (skin)"},{"mesh",mesh(*node.model)},
                                        {"skin",skin(node.model->skin)}});
                } else result["mesh"]=mesh(*node.model);
            }
            if(node.light) {
                auto& light=*node.light;
                extensions.insert("KHR_lights_punctual");
                auto& lights=file["extensions"]["KHR_lights_punctual"]["lights"];
                result["extensions"]["KHR_lights_punctual"]["light"]=lights.size();
                lights.push_back({{"type","point"},{"color",field(light.color)},{"intensity",light.intensity},
                                  {"range",light.radius}});
            }
            insert("nodes",std::move(result));
        }
        for(auto& node:separate) roots.push_back(insert("nodes",std::move(node)));
        if(!asset.root) for(auto& instance:scene.statics()) {
            auto ptr=glm::value_ptr(instance.world);
            Json node={{"mesh",mesh(instance.model)}};
            if(instance.model.skin) node["skin"]=skin(instance.model.skin);
            else node["matrix"]=std::vector<float>(ptr,ptr+16);
            roots.push_back(insert("nodes",std::move(node)));
        }
        Json sceneInfo=Json::object();
        if(!roots.empty()) sceneInfo["nodes"]=roots;
        insert("scenes",std::move(sceneInfo));
        for(auto& clip:asset.animations) animation(clip);
        if(!extensions.empty()) file["extensionsUsed"]=extensions;
    }
    std::vector<uint8_t> finish() {
        if(!binary.empty()) insert("buffers",{{"byteLength",binary.size()}});
        auto json=file.dump();
        while(json.size()%4) json.push_back(' ');
        pad(binary);
        size_t length=20+json.size()+(binary.empty()?0:8+binary.size());
        if(length>UINT32_MAX) throw std::length_error("GLB exceeds 4 GiB");
        std::vector<uint8_t> glb;
        glb.reserve(length);
        auto word=[&](uint32_t x) {append<uint32_t>(glb,{&x,1});};
        word(0x46546c67); word(2); word(uint32_t(length)); // glTF
        word(uint32_t(json.size())); word(0x4e4f534a); // JSON
        append<char>(glb,json);
        if(!binary.empty()) {
            word(uint32_t(binary.size())); word(0x004e4942); // BIN
            append<uint8_t>(glb,binary);
        }
        return glb;
    }
};
} // namespace

std::vector<uint8_t> encodeGlb(const Scene& scene,const GltfAsset& asset) {
    Encoder encoder{scene};
    encoder.hierarchy(asset);
    return encoder.finish();
}
void saveGlb(const Scene& scene,const std::filesystem::path& path,const GltfAsset& asset) {
    auto bytes=encodeGlb(scene,asset);
    if(path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
    std::ofstream output(path,std::ios::binary);
    output.write(reinterpret_cast<const char*>(bytes.data()),std::streamsize(bytes.size()));
    output.close();
    if(!output) throw std::runtime_error("Cannot write GLB");
}
} // namespace runeal
