#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <array>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace runeal {
using glm::mat4;
using glm::quat;
using glm::vec2;
using glm::vec3;
using glm::vec4;

// All distances are metres. All colours in a scene are linear RGB.
vec3 srgb(uint32_t hex);
vec3 srgb(vec3 colour);
mat4 place(vec3 position, vec3 scale = vec3(1), float heading = 0.0f);

struct Transform {
    vec3 position{0};
    quat rotation{1, 0, 0, 0};
    vec3 scale{1};
    mat4 matrix() const;
};

struct Camera {
    vec3 position{0, 2, 6};
    vec3 target{0, 1, 0};
    vec3 up{0, 1, 0};
    float verticalFov = 50; // degrees
    float nearPlane = 0.08f;
    float farPlane = 3000;
    mat4 view() const;
    mat4 projection(float aspect) const;
    vec3 direction() const;
    vec3 ray(vec2 normalizedPixel, float aspect) const;
};

struct Vertex {
    vec3 position{0};
    vec3 normal{0, 1, 0};
    vec2 uv{0};
    vec4 color{1};
    // Ambient occlusion multiplier, wind displacement in metres.
    vec2 detail{1, 0};
};

struct Bounds {
    vec3 min{std::numeric_limits<float>::max()};
    vec3 max{std::numeric_limits<float>::lowest()};
    void expand(vec3 point);
    vec3 center() const { return 0.5f * (min + max); }
    vec3 extent() const { return 0.5f * (max - min); }
    Bounds transformed(const mat4& matrix) const;
};

struct Influence {
    glm::uvec4 joints{0};
    vec4 weights{1,0,0,0};
};

struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<Influence> influences; // empty, or one set of weights per vertex
    uint32_t jointCount = 0;
    float windExtent = 0;
    Bounds bounds;
    // Deform with the same joint palette used for GPU skinning.
    std::vector<vec3> skinnedPositions(std::span<const mat4> palette) const;
    void computeNormals();
    void validate();
};

struct Image {
    uint32_t width{}, height{};
    std::vector<uint8_t> rgba;
    static Image load(const std::filesystem::path& path);
    static Image decode(std::span<const uint8_t> bytes);
    void write(const std::filesystem::path& path) const;
    std::vector<uint8_t> encodePng() const;
    void validate() const;
};

template<class T> struct Handle {
    uint32_t index = UINT32_MAX;
    explicit constexpr operator bool() const { return index != UINT32_MAX; }
    bool operator==(const Handle&) const = default;
};
struct Material;
using MeshId = Handle<Mesh>;
using TextureId = Handle<Image>;
using MaterialId = Handle<Material>;

// Ordered from the smallest screen footprint to the largest. A null mesh
// omits a subpixel object. An empty material uses the original material.
// The photograph renderer always uses the original mesh and material.
struct RasterLod {
    float maxPixelRadius;
    MeshId mesh;
    MaterialId material;
    // For distant foliage only. The shadow can use mean wind deflection
    // when the entire sway fits within the shadow filter. Colour passes
    // and close-up levels always animate at the current simulation time.
    bool filterWindShadow=false;
};

enum class Surface : uint32_t {
    Standard, Foliage, Rock, Wood, Ground, Snow, Tile, Unlit, Paper, Bark, Blossom,
    Bronze, Granite, Moss
};

struct Material {
    vec4 baseColor{1};
    vec3 emission{0};
    float roughness = 0.75f;
    float metallic = 0;
    float normalScale = 1;
    float alphaCutoff = 0;
    Surface surface = Surface::Standard;
    TextureId albedo, normal, metalRough, emissive, occlusion;
    float textureScale = 1;
    float indirect = 1;
    float occlusionStrength = 1;
    bool blend = false;
    // glTF dielectric parameters. Set transmission to reveal surfaces
    // behind the object. Nonzero thickness denotes a closed volume. The
    // ray tracer measures the actual optical path between its interfaces.
    float ior = 1.5f;
    float transmission = 0;
    float thickness = 0;
    float attenuationDistance = 0; // zero means no volume attenuation
    vec3 attenuationColor{1};
    TextureId transmissionMap,thicknessMap;
    // Cell edge in texels, zero for ordinary materials. Projected layers use
    // premultiplied colour, object-space normals and occlusion. The geometry
    // format is documented by the baker in examples/valley/layers.cpp.
    uint32_t projectionAtlas = 0;
};

struct Entity {
    uint32_t index = UINT32_MAX;
    uint32_t generation = 0;
    explicit constexpr operator bool() const { return index != UINT32_MAX; }
    bool operator==(const Entity&) const = default;
};

struct Skin {
    std::vector<Entity> joints;
    std::vector<mat4> inverseBind;
};
using SkinId = Handle<Skin>;

struct Model {
    MeshId mesh;
    MaterialId material;
    vec4 tint{1};
    bool castsShadow = true;
    bool reflected = true;
    float minDistance = 0;
    float maxDistance = std::numeric_limits<float>::infinity();
    MeshId farMesh;
    float lodDistance = 80;
    SkinId skin;
    float minPixelRadius = 0; // Optional small-object culling threshold
    // Positive values fit a rigid body's pose to the spectral water. Radius
    // is in world metres. The authored origin represents the still-water pose.
    float waterlineRadius = 0;
};

struct Light {
    vec3 color{1};
    float intensity = 1;
    float radius = 5;
};

struct Node {
    std::string name;
    Transform local;
    std::optional<Model> model;
    std::optional<Light> light;
    bool visible = true;
};

class EnvironmentMap;
struct Environment {
    vec3 sunDirection{-0.55f, 0.65f, 0.48f}; // points towards the sun
    vec3 sunlight{4.5f, 3.9f, 3.15f};
    vec3 ambient{0.35f, 0.47f, 0.66f};
    vec3 zenith{0.035f, 0.23f, 0.64f};
    vec3 horizon{0.72f, 0.88f, 1.05f};
    vec3 fog{0.45f, 0.64f, 0.85f};
    float fogDensity = 0.0035f;
    float fogHeight = 140;
    float clouds = 0.48f; // coverage, 0..1
    float wind = 1;
    float night = 0; // star and moon visibility, 0..1
    float shafts = 0.16f;
    float aurora = 0;
    float shadowDistance = 145;
    float sunRadius = 0.012f; // angular radius, radians
    // When set, the panorama supplies sky, ambient light and reflections.
    // The direct sun and local lamps remain independently controllable.
    std::shared_ptr<const EnvironmentMap> panorama;
    float panoramaIntensity = 1;
    float panoramaRotation = 0; // yaw in radians
    // A separate heterogeneous layer close to the water. The path tracer
    // integrates its density and direct visibility along camera segments.
    float mistDensity = 0; // extinction per metre at the water line
    float mistHeight = 4; // exponential scale height in metres
    float mistVariation = 0.85f;
    float anisotropy = 0.65f; // Henyey-Greenstein asymmetry of atmospheric particles
};

struct Water {
    bool enabled = false;
    float level = 0;
    vec3 shallow{0.05f, 0.55f, 0.47f};
    vec3 deep{0.005f, 0.105f, 0.17f};
    float waves = 1;
    float clarity = 2.75f; // absorption length
    float foam = 0.8f;
    vec2 windVelocity{1.39f,1.97f}; // horizontal wind (X,Z), metres/second
    uint32_t waveSeed=317;
};

struct Lens {
    float exposure = 1;
    float bloom = 0.1f;
    float saturation = 1;
    float vignette = 0.22f;
    float contrast = 1;
    // Photographic finishing, applied by the HDR film developer.
    vec3 balance{1}; // relative camera channel gains in linear space
    float definition = 0; // 0..1 edge-limited local detail
    float shadowLift = 0; // stops at luminance 0, tapers to 0 in highlights
};

struct Instance {
    mat4 world;
    Model model;
};
struct PointLight {
    vec3 position;
    Light light;
};

namespace detail { struct Importer; }
class Scene {
public:
    Scene();
    Scene(const Scene&) = delete;
    Scene& operator=(const Scene&) = delete;
    Scene(Scene&&) noexcept;
    Scene& operator=(Scene&&) noexcept;
    ~Scene();

    Camera camera;
    Environment sky;
    Water water;
    Lens lens;
    double time = 0;

    MeshId mesh(Mesh mesh);
    MaterialId material(Material material);
    TextureId texture(Image image);
    SkinId skin(Skin skin);
    const Skin& get(SkinId id) const;
    std::vector<mat4> jointMatrices(SkinId id) const;
    const Mesh& get(MeshId id) const;
    const Material& get(MaterialId id) const;
    const Image& get(TextureId id) const;
    void update(MaterialId id, Material material);
    std::span<const Mesh> meshes() const;
    std::span<const Material> materials() const;
    std::span<const Image> textures() const;
    uint64_t geometryVersion() const;
    uint64_t materialVersion() const;
    uint64_t staticVersion() const;
    // Per-mesh raster levels supersede Model::farMesh when present.
    void setRasterLods(MeshId mesh, std::vector<RasterLod> levels);
    std::span<const RasterLod> rasterLods(MeshId mesh) const;

    Entity create(std::string name = {}, Entity parent = {});
    Entity spawn(Model model, Transform transform = {}, Entity parent = {});
    bool alive(Entity entity) const noexcept;
    void destroy(Entity entity); // includes descendants
    Node& node(Entity entity);
    const Node& node(Entity entity) const;
    Entity find(std::string_view name) const;
    Entity parent(Entity entity) const;
    std::vector<Entity> roots() const;
    std::span<const Entity> children(Entity entity) const; // invalidated by hierarchy changes
    // Union of visible rigid bounds and the current skinned poses. Ignores wind and LOD.
    std::optional<Bounds> bounds() const;
    void reparent(Entity entity, Entity newParent); // retains the local transform
    mat4 world(Entity entity) const;

    // Immutable transforms avoid a node per blade of grass. Meshes are shared by all instances.
    void add(Model model, const mat4& matrix = mat4(1));
    void clearStatic();
    std::span<const Instance> statics() const;
    void gather(std::vector<Instance>& instances, std::vector<PointLight>& lights,
                std::vector<Entity>* owners = nullptr) const;
    void gatherDynamic(std::vector<Instance>& instances, std::vector<PointLight>& lights,
                       std::vector<Entity>* owners = nullptr) const;
private:
    friend struct detail::Importer;
    friend struct GltfAsset;
    struct ResourceMark {
        size_t meshes,materials,textures,skins;
        uint64_t geometryVersion,materialVersion;
    };
    ResourceMark mark() const;
    void rollback(ResourceMark mark);
    struct Storage;
    std::unique_ptr<Storage> data;
    void check(const Material&) const;
    void check(const Model&) const;
    void appendNodes(std::vector<Instance>& instances, std::vector<PointLight>& lights,
                     std::vector<Entity>* owners) const;
};

} // namespace runeal
