#pragma once

#include "scene.hpp"
#include <functional>

namespace runeal {

// Low-level indexed construction and common procedural shapes. Angles are radians.
class Geometry {
public:
    uint32_t vertex(Vertex v);
    void triangle(uint32_t a, uint32_t b, uint32_t c);
    void quad(uint32_t a, uint32_t b, uint32_t c, uint32_t d);
    void face(vec3 a, vec3 b, vec3 c, vec3 d, vec3 colour, float ao = 1);
    // Optional radius in metres applied by box() and beam(). Zero keeps sharp edges.
    float edgeRadius=0;
    int edgeSegments=2;
    void roundedBox(const mat4& transform,vec3 colour,float radius,int segments=2);
    void box(const mat4& transform, vec3 colour);
    void box(vec3 center, vec3 size, vec3 colour);
    void beam(vec3 start, vec3 end, vec2 width, vec3 colour);
    void cylinder(vec3 a, vec3 b, float bottom, float top, vec3 colour, int sides = 12,
                  bool caps = true);
    void tube(std::span<const vec4> points, vec3 colour, int sides = 10);
    // Sweep a smooth, counterclockwise 2D section along a 3D path without
    // rolling the section at bends. Use a convex profile when filling the ends.
    void sweep(std::span<const vec3> path, std::span<const vec2> section,
               vec3 initialUp, vec3 colour, bool caps = true);
    void sphere(const mat4& transform, vec3 colour, int slices = 16, int rings = 10);
    // Welded geodesic sphere with evenly spaced triangles and no polar
    // singularities. Uses planar XZ coordinates for procedural materials.
    void icosphere(const mat4& transform,vec3 colour,int subdivisions=3);
    void append(const Mesh& source, const mat4& transform = mat4(1), vec3 tint = vec3(1));
    Mesh finish();
    Mesh mesh;
};

class Random {
public:
    explicit Random(uint32_t seed) : state(seed) {}
    uint32_t next();
    float unit();
    float range(float min, float max);
    int integer(int min, int max); // inclusive
    vec2 rectangle(vec2 minimum, vec2 maximum);
    vec2 disk();
    vec3 direction();
private:
    uint32_t state;
};

class Noise {
public:
    explicit Noise(uint32_t seed = 0) : seed(seed) {}
    float operator()(vec2 p) const; // gradient noise, approximately -1..1
    float volume(vec3 p) const; // seeded three-dimensional gradient noise
    float fbm(vec2 p, int octaves = 5, float persistence = 0.5f) const;
    float fbm(vec3 p, int octaves = 5, float persistence = 0.5f) const;
    float ridges(vec2 p, int octaves = 5) const;
private:
    uint32_t seed;
};

// A shower of sediment-bearing particles. Distances in the brush and
// run length are measured in units of the shortest cell side.
struct RainErosion {
    uint32_t seed = 1;
    uint32_t droplets = 10000;
    unsigned lifetime = 52;
    float inertia = 0.34f;
    float capacity = 2.6f;
    float erosion = 0.25f;
    float deposition = 0.38f;
    float evaporation = 0.024f;
};

// A sampled height field shared between rendering, scatter and collision.
class HeightField {
public:
    using Paint = std::function<vec3(vec3 position, vec3 normal)>;
    // Leave workers at one for stateful generators. Independent samples
    // can opt into parallel rows without changing the grid or erosion order.
    HeightField(vec2 origin, vec2 size, glm::uvec2 cells,
                const std::function<float(vec2)>& generator, unsigned workers = 1);
    float at(vec2 point) const;
    vec3 normal(vec2 point) const;
    vec3 surface(vec2 point) const { return {point.x, at(point), point.y}; }
    bool contains(vec2 point) const;
    Mesh build(const Paint& paint, unsigned stride = 1) const;
    // cellOrigin and count are in finest-level cells. Lowered borders can hide LOD cracks.
    Mesh tile(glm::uvec2 cellOrigin, glm::uvec2 count, const Paint& paint,
              unsigned stride = 1, float skirtDepth = 0) const;
    void erode(int passes, float talus, float transfer = 0.2f);
    // Transport loose material downhill. Residual sediment settles at
    // the final particle position, including at the field boundaries.
    void rain(const RainErosion& storm);
    vec2 origin() const { return start; }
    vec2 size() const { return span; }
private:
    float sample(glm::uvec2 cell) const;
    vec2 start, span, step;
    glm::uvec2 cells;
    std::vector<float> heights;
};

} // namespace runeal
