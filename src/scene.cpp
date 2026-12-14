#include <runeal/scene.hpp>

#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <deque>
#include <stdexcept>
#include <utility>

namespace runeal {
namespace {
std::atomic<uint64_t> sequence{1};
uint64_t version() { return sequence.fetch_add(1, std::memory_order_relaxed); }
bool finite(vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
}

vec3 srgb(uint32_t hex) {
    // All packed colours share exactly 256 input values per channel.
    static const auto linear=[] {
        std::array<float,256> table;
        for(unsigned i=0;i<table.size();++i) table[i]=srgb(vec3(i)/255.f).x;
        return table;
    }();
    return {linear[(hex>>16)&255],linear[(hex>>8)&255],linear[hex&255]};
}
vec3 srgb(vec3 c) {
    return glm::mix(glm::pow(glm::max((c + 0.055f) / 1.055f, vec3(0)), vec3(2.4f)),
                    c / 12.92f, glm::lessThanEqual(c, vec3(0.04045f)));
}
mat4 place(vec3 p, vec3 s, float angle) {
    return glm::scale(glm::rotate(glm::translate(mat4(1), p), angle, vec3(0, 1, 0)), s);
}
mat4 Transform::matrix() const {
    return glm::scale(glm::translate(mat4(1), position) * glm::mat4_cast(rotation), scale);
}
vec3 Camera::direction() const {
    vec3 d = target - position;
    if (!(glm::dot(d, d) > 1e-12f)) throw std::invalid_argument("Camera must have a direction");
    return glm::normalize(d);
}
mat4 Camera::view() const {
    vec3 r = glm::cross(direction(), up);
    if (!(glm::dot(r,r) > 1e-12f)) throw std::invalid_argument("Degenerate camera up vector");
    return glm::lookAtRH(position, target, up);
}
mat4 Camera::projection(float aspect) const {
    if (!(aspect > 0 && verticalFov > 0 && verticalFov < 179 && nearPlane > 0 && farPlane > nearPlane))
        throw std::invalid_argument("Invalid camera frustum");
    // Reversed Z retains precision across a large mountain vista.
    mat4 p = glm::perspectiveRH_ZO(glm::radians(verticalFov), aspect, farPlane, nearPlane);
    p[1][1] *= -1.f;
    return p;
}
vec3 Camera::ray(vec2 uv, float aspect) const {
    vec4 w = glm::inverse(projection(aspect) * view()) * vec4(2.f * uv - 1.f, 1.f, 1.f);
    return glm::normalize(vec3(w) / w.w - position);
}
void Bounds::expand(vec3 p) {
    min = glm::min(min,p);
    max = glm::max(max,p);
}
Bounds Bounds::transformed(const mat4& m) const {
    const vec3 mid = vec3(m * vec4(center(),1));
    const vec3 r = extent();
    const vec3 h = glm::abs(vec3(m[0]))*r.x + glm::abs(vec3(m[1]))*r.y + glm::abs(vec3(m[2]))*r.z;
    return {mid-h, mid+h};
}
std::vector<vec3> Mesh::skinnedPositions(std::span<const mat4> palette) const {
    if(influences.size()!=vertices.size() || palette.size()<jointCount)
        throw std::invalid_argument("Missing joint weights or transforms");
    std::vector<vec3> positions;
    positions.reserve(vertices.size());
    for(size_t i=0;i<vertices.size();i++) {
        const auto& influence=influences[i];
        mat4 skin(0);
        for(int k=0;k<4;k++) {
            auto j=influence.joints[k];
            if(j>=palette.size()) throw std::invalid_argument("Joint number exceeds palette");
            skin+=palette[j]*influence.weights[k];
        }
        positions.emplace_back(skin*vec4(vertices[i].position,1));
    }
    return positions;
}
void Mesh::computeNormals() {
    if (indices.size()%3 != 0) throw std::invalid_argument("Incomplete triangle");
    for(auto& v : vertices) v.normal = vec3(0);
    for (size_t i=0; i<indices.size(); i+=3) {
        auto& a = vertices.at(indices[i]);
        auto& b = vertices.at(indices[i+1]);
        auto& c = vertices.at(indices[i+2]);
        vec3 n = glm::cross(b.position-a.position, c.position-a.position);
        a.normal += n; b.normal += n; c.normal += n;
    }
    for(auto& v : vertices)
        v.normal = glm::dot(v.normal,v.normal) > 1e-20f ? glm::normalize(v.normal) : vec3(0,1,0);
}
void Mesh::validate() {
    if(vertices.empty() || indices.empty() || indices.size()%3 != 0)
        throw std::invalid_argument("A mesh needs indexed triangles");
    jointCount=0;
    if(!influences.empty() && influences.size()!=vertices.size())
        throw std::invalid_argument("Invalid skin influence count");
    for(auto& influence:influences) {
        auto& w=influence.weights;
        float sum=w.x+w.y+w.z+w.w;
        if(!std::isfinite(sum) || sum<=1e-7f || glm::any(glm::lessThan(w,vec4(0))))
            throw std::invalid_argument("Invalid skin weights");
        w/=sum;
        for(int k=0;k<4;k++) {
            auto& index=influence.joints[k];
            if(w[k]==0) index=0;
            if(index>=65536) throw std::out_of_range("Joint index too large");
            jointCount=std::max(jointCount,index+1);
        }
    }
    bounds = {};
    windExtent=0;
    for(const auto& v : vertices) {
        if(!finite(v.position) || !finite(v.normal) || !finite(vec3(v.color)) || !std::isfinite(v.color.w)
            || !finite(vec3(v.uv,0)) || !finite(vec3(v.detail,0)))
            throw std::invalid_argument("Non-finite vertex");
        bounds.expand(v.position);
        windExtent=std::max(windExtent,std::abs(v.detail.y));
    }
    if (*std::max_element(indices.begin(), indices.end()) >= vertices.size())
        throw std::out_of_range("Invalid mesh index");
}

struct Scene::Storage {
    struct Slot {
        uint32_t generation = 1;
        bool occupied = false;
        Node node;
        Entity parent;
        std::vector<Entity> children;
    };
    std::deque<Slot> slots;
    std::vector<uint32_t> free;
    std::vector<Mesh> meshes;
    std::vector<Material> materials;
    std::vector<Image> textures;
    std::vector<Skin> skins;
    std::vector<Instance> statics;
    std::vector<std::vector<RasterLod>> lods;
    uint64_t staticVersion = version();
    uint64_t geometryVersion = version();
    uint64_t materialVersion = version();
};

Scene::Scene() : data(std::make_unique<Storage>()) {}
Scene::Scene(Scene&&) noexcept = default;
Scene& Scene::operator=(Scene&&) noexcept = default;
Scene::~Scene() = default;

Scene::ResourceMark Scene::mark() const {
    return {data->meshes.size(),data->materials.size(),data->textures.size(),data->skins.size(),
            data->geometryVersion,data->materialVersion};
}
void Scene::rollback(ResourceMark mark) {
    data->meshes.resize(mark.meshes);
    data->materials.resize(mark.materials);
    data->textures.resize(mark.textures);
    data->skins.resize(mark.skins);
    data->geometryVersion=mark.geometryVersion;
    data->materialVersion=mark.materialVersion;
}
MeshId Scene::mesh(Mesh m) {
    m.validate();
    data->meshes.push_back(std::move(m));
    data->geometryVersion = version();
    return {uint32_t(data->meshes.size()-1)};
}
void Scene::check(const Material& m) const {
    for (auto t : {m.albedo,m.normal,m.metalRough,m.emissive,m.occlusion,m.transmissionMap,m.thicknessMap})
        if(t) get(t);
    if(auto edge=m.projectionAtlas) {
        if(!m.albedo || !m.normal || edge<=6 || edge>255)
            throw std::invalid_argument("Invalid projection cell");
        auto& a=get(m.albedo);
        auto& n=get(m.normal);
        if(a.width!=n.width || a.height!=n.height || a.width%(3*edge) || a.height%edge)
            throw std::invalid_argument("Unmatched projection grids");
    }
    if(!(m.ior>=1 && std::isfinite(m.ior) && m.transmission>=0 && m.transmission<=1 &&
         m.thickness>=0 && std::isfinite(m.thickness) &&
         m.attenuationDistance>=0 && std::isfinite(m.attenuationDistance) &&
         finite(m.attenuationColor) && glm::all(glm::greaterThanEqual(m.attenuationColor,vec3(0))) &&
         glm::all(glm::lessThanEqual(m.attenuationColor,vec3(1)))))
        throw std::invalid_argument("Invalid material optics");
}
void Scene::check(const Model& m) const {
    get(m.mesh);
    get(m.material);
    if(m.farMesh) get(m.farMesh);
    if(m.skin) {
        const auto& skeleton=get(m.skin);
        auto fits=[&](MeshId mesh){
            auto count=get(mesh).jointCount;
            return count>0 && count<=skeleton.joints.size();
        };
        if(!fits(m.mesh) || (m.farMesh && !fits(m.farMesh)))
            throw std::invalid_argument("Mesh and skin do not match");
    }
}
MaterialId Scene::material(Material m) {
    check(m);
    data->materials.push_back(m);
    data->materialVersion = version();
    return {uint32_t(data->materials.size()-1)};
}
TextureId Scene::texture(Image img) {
    img.validate();
    data->textures.push_back(std::move(img));
    data->geometryVersion = version();
    return {uint32_t(data->textures.size()-1)};
}
SkinId Scene::skin(Skin s) {
    if(s.joints.empty() || s.joints.size()!=s.inverseBind.size())
        throw std::invalid_argument("A skin needs one inverse bind matrix per joint");
    for(auto e:s.joints) node(e);
    data->skins.push_back(std::move(s));
    return {uint32_t(data->skins.size()-1)};
}
const Skin& Scene::get(SkinId id) const {return data->skins.at(id.index);}
std::vector<mat4> Scene::jointMatrices(SkinId id) const {
    const auto& skeleton=get(id);
    std::vector<mat4> matrices;
    matrices.reserve(skeleton.joints.size());
    for(size_t i=0;i<skeleton.joints.size();i++)
        matrices.push_back(world(skeleton.joints[i])*skeleton.inverseBind[i]);
    return matrices;
}
const Mesh& Scene::get(MeshId id) const {return data->meshes.at(id.index);}
const Material& Scene::get(MaterialId id) const {return data->materials.at(id.index);}
const Image& Scene::get(TextureId id) const {return data->textures.at(id.index);}
void Scene::update(MaterialId id, Material m) {
    check(m);
    data->materials.at(id.index) = m;
    data->materialVersion = version();
}
std::span<const Mesh> Scene::meshes() const {return data->meshes;}
std::span<const Material> Scene::materials() const {return data->materials;}
std::span<const Image> Scene::textures() const {return data->textures;}
uint64_t Scene::geometryVersion() const {return data->geometryVersion;}
uint64_t Scene::materialVersion() const {return data->materialVersion;}
uint64_t Scene::staticVersion() const {return data->staticVersion;}

void Scene::setRasterLods(MeshId id, std::vector<RasterLod> levels) {
    const auto& base=get(id);
    float previous=0;
    for(const auto& level:levels) {
        if(!std::isfinite(level.maxPixelRadius) || level.maxPixelRadius<=previous)
            throw std::invalid_argument("Raster radii must be positive and strictly increasing");
        if(level.material) get(level.material);
        if(level.mesh && get(level.mesh).jointCount!=base.jointCount)
            throw std::invalid_argument("Incompatible skeleton in raster LOD");
        previous=level.maxPixelRadius;
    }
    if(data->lods.size()<=id.index) data->lods.resize(id.index+1);
    data->lods[id.index]=std::move(levels);
    data->staticVersion=version();
}
std::span<const RasterLod> Scene::rasterLods(MeshId id) const {
    get(id);
    if(id.index>=data->lods.size()) return {};
    return data->lods[id.index];
}

Entity Scene::create(std::string name, Entity parent) {
    if (parent) node(parent);
    uint32_t index;
    if(data->free.empty()) {
        index = uint32_t(data->slots.size());
        data->slots.emplace_back();
    } else {
        index = data->free.back(); data->free.pop_back();
    }
    auto& slot = data->slots[index];
    Entity id{index,slot.generation};
    slot.node.name = std::move(name);
    slot.occupied = true;
    slot.parent = parent;
    if(parent) data->slots[parent.index].children.push_back(id);
    return id;
}
Entity Scene::spawn(Model model, Transform transform, Entity parent) {
    check(model);
    Entity e = create({}, parent);
    auto& n = node(e);
    n.local = transform; n.model = model;
    return e;
}
bool Scene::alive(Entity e) const noexcept {
    return data && e.index < data->slots.size() && data->slots[e.index].occupied
        && e.generation == data->slots[e.index].generation;
}
Node& Scene::node(Entity e) {
    if(!alive(e)) throw std::out_of_range("Invalid or expired entity");
    return data->slots[e.index].node;
}
const Node& Scene::node(Entity e) const {
    if(!alive(e)) throw std::out_of_range("Invalid or expired entity");
    return data->slots[e.index].node;
}
Entity Scene::find(std::string_view name) const {
    for(uint32_t i=0; i<data->slots.size(); ++i) {
        const auto& s = data->slots[i];
        if(s.occupied && s.node.name == name) return {i,s.generation};
    }
    return {};
}
std::vector<Entity> Scene::roots() const {
    std::vector<Entity> result;
    for(uint32_t i=0;i<data->slots.size();i++) {
        const auto& slot=data->slots[i];
        if(slot.occupied && !slot.parent) result.push_back({i,slot.generation});
    }
    return result;
}
std::span<const Entity> Scene::children(Entity e) const {
    node(e);
    return data->slots[e.index].children;
}
std::optional<Bounds> Scene::bounds() const {
    std::vector<Instance> instances;
    std::vector<PointLight> lights;
    gather(instances,lights);
    Bounds bounds;
    for(auto& item:instances) {
        if(item.model.tint.a<=0) continue;
        const Mesh& mesh=get(item.model.mesh);
        if(item.model.skin) {
            auto palette=jointMatrices(item.model.skin);
            for(auto p:mesh.skinnedPositions(palette)) bounds.expand(p);
        } else {
            auto box=mesh.bounds.transformed(item.world);
            bounds.expand(box.min); bounds.expand(box.max);
        }
    }
    if(bounds.min.x>bounds.max.x) return std::nullopt;
    return bounds;
}
Entity Scene::parent(Entity e) const {
    node(e);
    return data->slots[e.index].parent;
}
void Scene::reparent(Entity e, Entity newParent) {
    auto old = parent(e);
    if (old == newParent) return;
    for(auto p = newParent; p; p = parent(p))
        if(p == e) throw std::invalid_argument("Cycle in scene graph");
    if(newParent) data->slots[newParent.index].children.push_back(e);
    if(old) std::erase(data->slots[old.index].children, e);
    data->slots[e.index].parent = newParent;
}
void Scene::destroy(Entity e) {
    reparent(e, {});
    std::vector<Entity> todo{e};
    while(!todo.empty()) {
        Entity item = todo.back(); todo.pop_back();
        auto& s = data->slots[item.index];
        todo.insert(todo.end(), s.children.begin(), s.children.end());
        s.children.clear();
        s.occupied = false;
        s.node = {};
        ++s.generation;
        data->free.push_back(item.index);
    }
}
mat4 Scene::world(Entity e) const {
    mat4 matrix = node(e).local.matrix();
    while((e = parent(e))) matrix = node(e).local.matrix() * matrix;
    return matrix;
}
void Scene::add(Model model, const mat4& matrix) {
    check(model);
    data->statics.push_back({matrix, model});
    data->staticVersion=version();
}
void Scene::clearStatic() { data->statics.clear(); data->staticVersion=version(); }
std::span<const Instance> Scene::statics() const {return data->statics;}

void Scene::gather(std::vector<Instance>& instances, std::vector<PointLight>& lights, std::vector<Entity>* owners) const {
    instances.assign(data->statics.begin(), data->statics.end());
    if(owners) owners->assign(instances.size(), Entity{});
    appendNodes(instances,lights,owners);
}
void Scene::gatherDynamic(std::vector<Instance>& instances, std::vector<PointLight>& lights,
                          std::vector<Entity>* owners) const {
    instances.clear();
    if(owners) owners->clear();
    appendNodes(instances,lights,owners);
}
void Scene::appendNodes(std::vector<Instance>& instances, std::vector<PointLight>& lights,
                        std::vector<Entity>* owners) const {
    lights.clear();
    struct Work { uint32_t i; mat4 parent; };
    std::vector<Work> work;
    for(uint32_t i=0; i<data->slots.size(); ++i) {
        const auto& s = data->slots[i];
        if(s.occupied && !s.parent) work.push_back({i,mat4(1)});
    }
    while(!work.empty()) {
        auto [i, matrix] = work.back(); work.pop_back();
        const auto& s = data->slots[i];
        const auto& n = s.node;
        if(!n.visible) continue;
        matrix *= n.local.matrix();
        if(n.model) {
            check(*n.model);
            instances.push_back({matrix, *n.model});
            if(owners) owners->push_back({i, s.generation});
        }
        if(n.light) lights.push_back({vec3(matrix[3]),*n.light});
        for(auto child : s.children) work.push_back({child.index,matrix});
    }
}
} // namespace runeal
