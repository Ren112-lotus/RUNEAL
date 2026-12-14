#include <runeal/gltf.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <unordered_map>

#define CGLTF_IMPLEMENTATION
#include <cgltf.h>

namespace runeal {
namespace {
quat rotation(vec4 v) {
    if(!(glm::dot(v,v)>1e-12f)) throw std::invalid_argument("Invalid rotation key");
    return glm::normalize(quat(v.w,v.x,v.y,v.z));
}
vec4 xyzw(quat q) {return {q.x,q.y,q.z,q.w};}
}

vec4 Track::sample(float t) const {
    const bool cubic=interpolation==Interpolation::CubicSpline;
    const size_t stride=cubic?3:1, offset=cubic?1:0;
    if(!std::isfinite(t) || times.empty() || values.size()!=times.size()*stride)
        throw std::invalid_argument("Invalid animation sample");
    auto key=[&](size_t index) {
        auto v=values[index*stride+offset];
        return channel==Channel::Rotation?xyzw(rotation(v)):v;
    };
    if(t<=times.front()) return key(0);
    if(t>=times.back()) return key(times.size()-1);
    size_t next=std::upper_bound(times.begin(),times.end(),t)-times.begin();
    size_t i=next-1;
    if(interpolation==Interpolation::Step) return key(i);
    float duration=times[next]-times[i];
    float u=(t-times[i])/duration;
    if(cubic) {
        float u2=u*u,u3=u2*u;
        vec4 result=(2*u3-3*u2+1)*key(i)+(u3-2*u2+u)*duration*values[i*3+2]
                  +(-2*u3+3*u2)*key(next)+(u3-u2)*duration*values[next*3];
        return channel==Channel::Rotation?xyzw(rotation(result)):result;
    }
    if(channel==Channel::Rotation) return xyzw(glm::slerp(rotation(key(i)),rotation(key(next)),u));
    return glm::mix(key(i),key(next),u);
}
void Animation::apply(Scene& scene,double seconds,bool loop,float weight) const {
    double t=seconds;
    if(loop && duration>0) {
        t=std::fmod(seconds,duration);
        if(t<0) t+=duration;
    }
    weight=std::clamp(weight,0.f,1.f);
    for(const auto& track:tracks) {
        if(!scene.alive(track.target)) continue;
        auto& node=scene.node(track.target).local;
        vec4 v=track.sample(float(t));
        switch(track.channel) {
        case Channel::Position: node.position=glm::mix(node.position,vec3(v),weight);break;
        case Channel::Rotation: node.rotation=glm::normalize(glm::slerp(node.rotation,rotation(v),weight));break;
        case Channel::Scale: node.scale=glm::mix(node.scale,vec3(v),weight);break;
        }
    }
}

namespace {
void require(bool ok,const std::string& reason) {
    if(!ok) throw std::runtime_error("glTF: "+reason);
}
void checked(cgltf_result result,const std::string& action) {
    require(result==cgltf_result_success,action+" (cgltf result "+std::to_string(int(result))+")");
}
std::string utf8(const std::filesystem::path& path) {
    auto u=path.u8string();
    return {reinterpret_cast<const char*>(u.data()),u.size()};
}
std::filesystem::path filePath(std::string_view utf8) {
    std::u8string value(utf8.begin(),utf8.end());
    return std::filesystem::path(value);
}
// Use the C++ filesystem for UTF-8 asset references on Windows as well as Unix.
cgltf_result readAsset(const cgltf_memory_options*,const cgltf_file_options*,const char* uri,
                       cgltf_size* bytes,void** out) noexcept {
    try {
        std::ifstream file(filePath(uri),std::ios::binary|std::ios::ate);
        if(!file) return cgltf_result_file_not_found;
        std::streamoff length=file.tellg();
        if(length<=0 || uint64_t(length)<*bytes) return cgltf_result_data_too_short;
        size_t n=*bytes?*bytes:size_t(length);
        std::unique_ptr<void,decltype(&std::free)> memory(std::malloc(n),&std::free);
        if(!memory) return cgltf_result_out_of_memory;
        file.seekg(0);
        if(!file.read(static_cast<char*>(memory.get()),std::streamsize(n))) return cgltf_result_io_error;
        *bytes=n;
        *out=memory.release();
        return cgltf_result_success;
    } catch(...) {return cgltf_result_io_error;}
}
Image decodeImage(const cgltf_image& source,const std::filesystem::path& folder) {
    if(source.buffer_view) {
        auto bytes=cgltf_buffer_view_data(source.buffer_view);
        require(bytes!=nullptr,"Missing image buffer");
        return Image::decode({bytes,source.buffer_view->size});
    }
    require(source.uri,"Missing image URI");
    std::string uri=source.uri;
    if(uri.starts_with("data:")) {
        auto comma=uri.find(";base64,");
        require(comma!=std::string::npos,"Expected a base64 data URI");
        std::string_view b64(uri.data()+comma+8,uri.size()-comma-8);
        require(!b64.empty() && b64.size()%4==0,"Malformed base64 image");
        size_t count=b64.size()/4*3-(b64.ends_with("==")?2:b64.ends_with('=')?1:0);
        void* raw=nullptr;
        cgltf_options opts{};
        checked(cgltf_load_buffer_base64(&opts,count,b64.data(),&raw),"Invalid embedded image");
        std::unique_ptr<void,decltype(&std::free)> ptr(raw,std::free);
        return Image::decode({static_cast<const uint8_t*>(raw),count});
    }
    uri.resize(cgltf_decode_uri(uri.data()));
    require(uri.find("://")==std::string::npos && !filePath(uri).is_absolute(),
            "Use a local relative image path");
    return Image::load(folder/filePath(uri));
}
Transform transform(const cgltf_node& n) {
    if(!n.has_matrix) {
        return {glm::make_vec3(n.translation),rotation(glm::make_vec4(n.rotation)),glm::make_vec3(n.scale)};
    }
    auto m=glm::make_mat4(n.matrix);
    vec3 s(glm::length(vec3(m[0])),glm::length(vec3(m[1])),glm::length(vec3(m[2])));
    if(glm::determinant(glm::mat3(m))<0) s.x=-s.x;
    require(std::abs(s.x*s.y*s.z)>1e-12f,"Cannot decompose a singular node matrix");
    glm::mat3 r{vec3(m[0])/s.x,vec3(m[1])/s.y,vec3(m[2])/s.z};
    require(std::abs(glm::determinant(r)-1.f)<0.001f,"Sheared node transforms are unsupported");
    return {vec3(m[3]),glm::normalize(glm::quat_cast(r)),s};
}
std::vector<float> unpack(const cgltf_accessor& a,size_t components) {
    require(cgltf_num_components(a.type)==components && a.count && a.count<=UINT32_MAX/components,
            "Unexpected attribute dimensions");
    std::vector<float> data(a.count*components);
    require(cgltf_accessor_unpack_floats(&a,data.data(),data.size())==data.size(),"Invalid attribute data");
    require(std::all_of(data.begin(),data.end(),[](float v){return std::isfinite(v);}),"Non-finite attribute");
    return data;
}
Mesh primitive(const cgltf_primitive& source) {
    require(source.type==cgltf_primitive_type_triangles && !source.has_draco_mesh_compression,
            "Expected uncompressed triangle primitives");
    auto attribute=[&](cgltf_attribute_type type){return cgltf_find_accessor(&source,type,0);};
    Mesh mesh;
    auto positions=attribute(cgltf_attribute_type_position);
    require(positions!=nullptr,"Missing POSITION attribute");
    size_t n=positions->count;
    auto p=unpack(*positions,3);
    mesh.vertices.resize(n);
    for(size_t i=0;i<n;i++) mesh.vertices[i].position=glm::make_vec3(p.data()+3*i);
    auto normals=attribute(cgltf_attribute_type_normal);
    if(normals) {
        auto data=unpack(*normals,3);
        for(size_t i=0;i<n;i++) mesh.vertices[i].normal=glm::make_vec3(data.data()+3*i);
    }
    if(auto uv=attribute(cgltf_attribute_type_texcoord)) {
        auto data=unpack(*uv,2);
        for(size_t i=0;i<n;i++) mesh.vertices[i].uv=glm::make_vec2(data.data()+2*i);
    }
    if(auto color=attribute(cgltf_attribute_type_color)) {
        size_t width=color->type==cgltf_type_vec3?3:4;
        auto data=unpack(*color,width);
        for(size_t i=0;i<n;i++) {
            auto* v=data.data()+i*width;
            mesh.vertices[i].color=width==3?vec4(glm::make_vec3(v),1):glm::make_vec4(v);
        }
    }
    if(auto joints=attribute(cgltf_attribute_type_joints)) {
        auto weights=attribute(cgltf_attribute_type_weights);
        require(weights,"JOINTS_0 requires WEIGHTS_0");
        auto ids=unpack(*joints,4);
        auto values=unpack(*weights,4);
        mesh.influences.resize(n);
        for(size_t i=0;i<n;i++) {
            auto v=glm::make_vec4(ids.data()+4*i);
            require(glm::all(glm::greaterThanEqual(v,vec4(0))) && glm::all(glm::lessThan(v,vec4(65536))),
                    "Invalid joint index");
            mesh.influences[i]={glm::uvec4(v),glm::make_vec4(values.data()+4*i)};
        }
    }
    if(source.indices) {
        auto& a=*source.indices;
        require(a.count<=UINT32_MAX && !a.is_sparse,"Unsupported index data");
        mesh.indices.resize(a.count);
        require(cgltf_accessor_unpack_indices(&a,mesh.indices.data(),sizeof(uint32_t),a.count)==a.count,
                "Invalid index data");
    } else {
        mesh.indices.resize(n);
        std::iota(mesh.indices.begin(),mesh.indices.end(),0u);
    }
    if(!normals) mesh.computeNormals();
    mesh.validate();
    return mesh;
}

} // namespace

namespace detail {
struct Importer {
    Scene& scene;
    cgltf_data& data;
    std::filesystem::path folder;
    std::vector<Entity> entities;
    std::unordered_map<cgltf_image*,TextureId> textures;
    std::unordered_map<cgltf_material*,MaterialId> materials;
    std::unordered_map<cgltf_skin*,SkinId> skins;
    std::unordered_map<cgltf_primitive*,MeshId> meshes;

    Entity get(cgltf_node* node) const {
        if(!node) return {};
        return entities.at(size_t(node-data.nodes));
    }
    TextureId texture(const cgltf_texture_view& view) {
        if(!view.texture) return {};
        require(view.texcoord==0 && !view.has_transform,"Use TEXCOORD_0 with baked UV transforms");
        auto* image=view.texture->image;
        require(image,"Missing PNG/JPEG texture");
        auto& id=textures[image];
        if(!id) id=scene.texture(decodeImage(*image,folder));
        return id;
    }
    MaterialId material(cgltf_material* src) {
        auto& id=materials[src];
        if(id) return id;
        Material m;
        m.roughness=1;
        m.metallic=1;
        if(src) {
            auto& pbr=src->pbr_metallic_roughness;
            m.albedo=texture(pbr.base_color_texture);
            m.metalRough=texture(pbr.metallic_roughness_texture);
            m.baseColor=glm::make_vec4(pbr.base_color_factor);
            m.metallic=pbr.metallic_factor;
            m.roughness=pbr.roughness_factor;
            m.emission=glm::make_vec3(src->emissive_factor);
            if(src->has_emissive_strength) m.emission*=src->emissive_strength.emissive_strength;
            m.emissive=texture(src->emissive_texture);
            m.normal=texture(src->normal_texture);
            m.normalScale=src->normal_texture.scale;
            m.occlusion=texture(src->occlusion_texture);
            m.occlusionStrength=src->occlusion_texture.scale;
            if(src->has_ior && src->ior.ior!=0) m.ior=src->ior.ior;
            if(src->has_transmission) {
                m.transmission=src->transmission.transmission_factor;
                m.transmissionMap=texture(src->transmission.transmission_texture);
            }
            if(src->has_volume) {
                m.thickness=src->volume.thickness_factor;
                m.thicknessMap=texture(src->volume.thickness_texture);
                m.attenuationColor=glm::make_vec3(src->volume.attenuation_color);
                if(src->volume.attenuation_distance<std::numeric_limits<float>::max())
                    m.attenuationDistance=src->volume.attenuation_distance;
            }
            if(src->unlit) m.surface=Surface::Unlit;
            if(src->alpha_mode==cgltf_alpha_mode_mask) m.alphaCutoff=src->alpha_cutoff;
            m.blend=src->alpha_mode==cgltf_alpha_mode_blend;
        }
        return id=scene.material(m);
    }
    SkinId skin(cgltf_skin* src) {
        if(!src) return {};
        auto& id=skins[src];
        if(id) return id;
        Skin result;
        result.inverseBind.resize(src->joints_count,mat4(1));
        if(auto matrices=src->inverse_bind_matrices) {
            require(matrices->count==src->joints_count,"Mismatched inverse bind matrices");
            auto values=unpack(*matrices,16);
            for(size_t i=0;i<matrices->count;i++) result.inverseBind[i]=glm::make_mat4(values.data()+16*i);
        }
        for(size_t i=0;i<src->joints_count;i++) {
            auto joint=get(src->joints[i]);
            require(bool(joint),"Joint outside the selected scene");
            result.joints.push_back(joint);
        }
        return id=scene.skin(std::move(result));
    }
    void hierarchy(Entity root) {
        using Child=std::pair<cgltf_node*,Entity>;
        std::vector<Child> stack;
        entities.resize(data.nodes_count);
        auto selected=data.scene;
        if(!selected && data.scenes_count) selected=&data.scenes[0];
        if(selected) {
            for(size_t i=0;i<selected->nodes_count;++i) stack.emplace_back(selected->nodes[i],root);
        } else {
            for(size_t i=0;i<data.nodes_count;++i) if(!data.nodes[i].parent) stack.emplace_back(&data.nodes[i],root);
        }
        while(!stack.empty()) {
            auto [n,parent]=stack.back(); stack.pop_back();
            require(n && !get(n),"Invalid node hierarchy");
            auto e=scene.create(n->name?n->name:"Node",parent);
            entities[size_t(n-data.nodes)]=e;
            auto& node=scene.node(e);
            node.local=transform(*n);
            if(n->light && n->light->type==cgltf_light_type_point) {
                auto& l=*n->light;
                node.light=Light{glm::make_vec3(l.color),l.intensity,l.range>0?l.range:25.f};
            }
            for(size_t i=0;i<n->children_count;i++) stack.emplace_back(n->children[i],e);
        }
        for(size_t i=0;i<data.nodes_count;++i) {
            auto& node=data.nodes[i];
            if(!entities[i] || !node.mesh) continue;
            for(size_t j=0;j<node.mesh->primitives_count;++j) {
                auto& source=node.mesh->primitives[j];
                auto& id=meshes[&source];
                if(!id) id=scene.mesh(primitive(source));
                Model model{id,material(source.material)};
                model.skin=skin(node.skin);
                auto e=scene.spawn(model,{},entities[i]);
                scene.node(e).name=node.mesh->name?node.mesh->name:"Primitive";
            }
        }
    }

    Animation animation(const cgltf_animation& clip) const {
        Animation result;
        result.name=clip.name?clip.name:"Animation";
        for(size_t i=0;i<clip.channels_count;++i) {
            auto& c=clip.channels[i];
            Track track;
            track.target=get(c.target_node);
            if(!track.target) continue;
            switch(c.target_path) {
            case cgltf_animation_path_type_translation: track.channel=Channel::Position; break;
            case cgltf_animation_path_type_rotation: track.channel=Channel::Rotation; break;
            case cgltf_animation_path_type_scale: track.channel=Channel::Scale; break;
            default: throw std::runtime_error("glTF: Morph weight animation is unsupported");
            }
            auto& sampler=*c.sampler;
            track.interpolation=sampler.interpolation==cgltf_interpolation_type_step?Interpolation::Step:
                sampler.interpolation==cgltf_interpolation_type_cubic_spline?Interpolation::CubicSpline:Interpolation::Linear;
            track.times=unpack(*sampler.input,1);
            for(size_t j=1;j<track.times.size();j++) require(track.times[j]>track.times[j-1],"Unordered animation keys");
            require(track.times.front()>=0 && sampler.output->count==track.times.size()*
                (track.interpolation==Interpolation::CubicSpline?3:1),"Invalid animation sampler");
            result.duration=std::max(result.duration,track.times.back());
            size_t width=track.channel==Channel::Rotation?4:3;
            auto out=unpack(*sampler.output,width);
            for(size_t j=0;j<sampler.output->count;j++) {
                const float* p=out.data()+j*width;
                track.values.push_back(width==4?glm::make_vec4(p):vec4(glm::make_vec3(p),0));
            }
            result.tracks.push_back(std::move(track));
        }
        return result;
    }
    GltfAsset instantiate(std::string name,Entity parent) {
        const auto resources=scene.mark();
        GltfAsset result;
        result.root=scene.create(std::move(name),parent);
        try {
            hierarchy(result.root);
            for(size_t i=0;i<data.animations_count;i++) {
                auto clip=animation(data.animations[i]);
                if(!clip.tracks.empty()) result.animations.push_back(std::move(clip));
            }
        } catch(...) {
            scene.destroy(result.root);
            scene.rollback(resources);
            throw;
        }
        return result;
    }
};
} // namespace detail

namespace {
GltfAsset import(Scene& scene,const std::filesystem::path& path,std::span<const uint8_t> bytes,Entity parent) {
    cgltf_options opts{};
    opts.file.read=readAsset;
    cgltf_data* ptr=nullptr;
    auto file=utf8(path);
    bool embedded=path.empty();
    if(embedded) {
        require(!bytes.empty(),"No encoded asset");
        checked(cgltf_parse(&opts,bytes.data(),bytes.size(),&ptr),"Cannot parse in-memory model");
    } else checked(cgltf_parse_file(&opts,file.c_str(),&ptr),"Cannot parse "+file);
    std::unique_ptr<cgltf_data,decltype(&cgltf_free)> data(ptr,cgltf_free);
    for(size_t i=0;i<data->extensions_required_count;i++) {
        std::string_view name(data->extensions_required[i]);
        require(name=="KHR_materials_unlit" || name=="KHR_materials_emissive_strength" ||
                name=="KHR_materials_transmission" || name=="KHR_materials_volume" ||
                name=="KHR_materials_ior" ||
                name=="KHR_mesh_quantization" || name=="KHR_lights_punctual",
                "Unsupported required extension: "+std::string(name));
    }
    auto checkURI=[&](const char* uri) {
        if(!uri || std::string_view(uri).starts_with("data:")) return;
        require(!embedded,"In-memory glTF must be self-contained");
        std::string decoded=uri;
        decoded.resize(cgltf_decode_uri(decoded.data()));
        auto local=filePath(decoded);
        require(!local.has_root_path() && decoded.find("://")==std::string::npos &&
                decoded.find('\0')==std::string::npos,"Expected a relative resource URI");
    };
    for(size_t i=0;i<data->buffers_count;i++) {
        auto& b=data->buffers[i];
        checkURI(b.uri);
        if(b.uri && std::string_view(b.uri).starts_with("data:")) {
            std::string_view uri=b.uri;
            auto pos=uri.find(";base64,");
            require(pos!=uri.npos && (uri.size()-pos-8)/4*3>=b.size,"Truncated base64 data");
        }
    }
    for(size_t i=0;i<data->images_count;i++) checkURI(data->images[i].uri);
    checked(cgltf_load_buffers(&opts,data.get(),embedded?nullptr:file.c_str()),"Cannot load buffers for "+file);
    for(size_t i=0;i<data->buffers_count;i++) require(data->buffers[i].data,"Missing buffer data");
    checked(cgltf_validate(data.get()),"Invalid "+file);
    detail::Importer importer{scene,*data,path.parent_path()};
    return importer.instantiate(embedded?"Model":utf8(path.stem()),parent);
}
} // namespace
GltfAsset loadGltf(Scene& scene,const std::filesystem::path& path,Entity parent) {
    return import(scene,path,{},parent);
}
GltfAsset loadGltf(Scene& scene,std::span<const uint8_t> bytes,Entity parent) {
    return import(scene,{},bytes,parent);
}
GltfAsset GltfAsset::instantiate(Scene& scene,Entity parent) const {
    scene.node(root);
    if(parent) scene.node(parent);
    const auto mark=scene.mark();
    GltfAsset copy;
    // Keep the new subtree detached while enumerating the original.
    copy.root=scene.create();
    try {
        std::unordered_map<uint32_t,Entity> map;
        map[root.index]=copy.root;
        std::vector<Entity> order{root};
        for(size_t i=0;i<order.size();i++) {
            Entity from=order[i],to=map.at(from.index);
            scene.node(to)=scene.node(from);
            for(auto child:scene.children(from)) {
                map[child.index]=scene.create({},to);
                order.push_back(child);
            }
        }
        auto remap=[&](Entity e) {
            if(!scene.alive(e) || !map.contains(e.index))
                throw std::invalid_argument("The model has a reference outside its hierarchy");
            return map.at(e.index);
        };
        std::unordered_map<uint32_t,SkinId> skeletons;
        for(auto from:order) {
            auto& model=scene.node(remap(from)).model;
            if(!model || !model->skin) continue;
            auto& skin=skeletons[model->skin.index];
            if(!skin) {
                Skin duplicate=scene.get(model->skin);
                for(auto& joint:duplicate.joints) joint=remap(joint);
                skin=scene.skin(std::move(duplicate));
            }
            model->skin=skin;
        }
        copy.animations=animations;
        for(auto& clip:copy.animations)
            for(auto& track:clip.tracks) track.target=remap(track.target);
        scene.reparent(copy.root,parent);
    } catch(...) {
        scene.destroy(copy.root);
        scene.rollback(mark);
        throw;
    }
    return copy;
}
} // namespace runeal
