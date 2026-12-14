#pragma once

#include "scene.hpp"
#include <functional>

namespace runeal {

struct BoxCollider {
    vec3 center{0};
    vec3 halfSize{0.5f};
    float heading = 0;
    uint32_t layer = 1;
    Entity owner{};
};

struct RayHit {
    vec3 point;
    vec3 normal;
    float distance;
    Entity owner;
    uint32_t layer;
};

struct Character {
    vec3 feet{0};
    vec3 velocity{0};
    float radius = 0.31f;
    float height = 1.74f;
    float stepHeight = 0.32f;
    float maxSlope = 47; // degrees
    float jumpSpeed = 5.8f;
    float gravity = 17.5f;
    bool grounded = false;
};

// Y-up kinematic character world with yaw-oriented solid boxes and a terrain callback.
// Heights and horizontal movement are in world coordinates. The ground uses layer 1.
class CollisionWorld {
public:
    using Ground = std::function<float(vec2 xz)>;
    Ground ground;
    std::vector<BoxCollider> boxes;

    // Call from a fixed tick. The desired velocity is in metres/second along X and Z.
    void move(Character& body,vec2 desired,bool jump,float dt,uint32_t mask=UINT32_MAX) const;
    std::optional<RayHit> raycast(vec3 origin,vec3 direction,float distance,
                                  uint32_t mask=UINT32_MAX) const;
    bool overlaps(vec3 center,float radius,uint32_t mask=UINT32_MAX) const;
};

// Closest intersection with the scene's visible node and static triangles.
// Appropriate for occasional picking, not for simulating thousands of bodies per tick.
struct Pick {
    vec3 point;
    vec3 normal;
    vec2 uv;
    float distance;
    Entity entity; // empty for static instances
    MeshId mesh;
    MaterialId material;
};
std::optional<Pick> pick(const Scene& scene,vec3 origin,vec3 direction,float distance);

} // namespace runeal
