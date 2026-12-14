#pragma once
#include "scene.hpp"

namespace runeal {

enum class Channel { Position, Rotation, Scale };
enum class Interpolation { Step, Linear, CubicSpline };

struct Track {
    Entity target;
    Channel channel = Channel::Position;
    Interpolation interpolation = Interpolation::Linear;
    std::vector<float> times;
    // Quaternion order is XYZW. Cubic keys store incoming tangent, value, outgoing tangent.
    std::vector<vec4> values;
    vec4 sample(float time) const;
};

struct Animation {
    std::string name;
    float duration = 0;
    std::vector<Track> tracks;
    void apply(Scene& scene, double seconds, bool loop = true, float weight = 1) const;
};

struct GltfAsset {
    Entity root;
    std::vector<Animation> animations;
    // Duplicate a hierarchy in its owning scene. The new rig is independent,
    // while mesh, texture and material handles are shared.
    GltfAsset instantiate(Scene& scene,Entity parent={}) const;
};

// Instantiate the default glTF 2.0 scene. The returned root controls the entire model.
GltfAsset loadGltf(Scene& scene,const std::filesystem::path& path,Entity parent = {});

// Use a self-contained GLB or JSON with embedded data URIs. No external files are opened.
GltfAsset loadGltf(Scene& scene,std::span<const uint8_t> bytes,Entity parent = {});

// Export portable mesh, material, rig, animation and point light data. With no root,
// include the whole hierarchy and static instances. Effects and game logic stay in C++.
std::vector<uint8_t> encodeGlb(const Scene& scene,const GltfAsset& asset={});
void saveGlb(const Scene& scene,const std::filesystem::path& path,const GltfAsset& asset={});

} // namespace runeal
