#pragma once

#include "scene.hpp"
#include <functional>

namespace runeal {

struct SurfaceSample {
    vec3 point,normal;
    vec2 uv;
    vec4 color;
    vec3 barycentric;
    uint32_t triangle;
};

// Sample a rigid mesh with a constant expected number of points per m².
// Normals, vertex colours and UVs retain the source interpolation. The
// visitor can use these to control slope limits, biome masks or growth.
// Keep the source mesh alive and stationary throughout the call.
void scatterSurface(const Mesh& mesh,const mat4& world,float density,uint32_t seed,
                    const std::function<void(const SurfaceSample&)>& visit);

struct SurfaceHit {
    vec3 point,normal;
    vec3 barycentric;
    float distance;
    uint32_t instance,triangle; // indices in the source span and mesh
};

// A two-level CPU acceleration structure for many visibility or placement
// queries. The snapshot owns the positions and is independent of the scene
// after construction. Only rigid meshes are accepted, with both faces solid.
class TriangleIndex {
public:
    TriangleIndex(const Scene& scene,std::span<const Instance> instances);
    ~TriangleIndex();
    TriangleIndex(TriangleIndex&&) noexcept;
    TriangleIndex& operator=(TriangleIndex&&) noexcept;

    // Directions need not be normalized. The returned face normal points
    // towards the ray origin. Distance and range are always world metres.
    std::optional<SurfaceHit> raycast(vec3 origin,vec3 direction,float range) const;
    bool blocked(vec3 origin,vec3 direction,float range) const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace runeal

