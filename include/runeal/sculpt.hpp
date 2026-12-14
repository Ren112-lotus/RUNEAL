#pragma once

#include "geometry.hpp"

namespace runeal {

// A stroke is a polyline of centres and radii. Adjacent segments on one
// stroke form a single tapered solid. Separate strokes are smoothly fused
// in the overlap region. Cell spacing controls world-space tessellation.
class Sculpture {
public:
    void stroke(std::span<const vec4> samples,vec3 colour=vec3(1),float blend=0.33f);
    void ball(vec3 center,float radius,vec3 colour=vec3(1),float blend=0.33f);
    struct Brush {
        vec3 tangent;
        float radius;
        float distance; // arc length to the projection on the centre line
        size_t stroke;
    };
    // UV.x is the distance around the brush, UV.y is arc length in metres.
    // A callback may displace the surface, tint it or generate a custom UV.
    using Detail = std::function<void(Vertex& vertex,const Brush& nearest)>;
    Mesh build(float cellSize,const Detail& detail={}) const;
    bool empty() const {return strokes.empty();}
private:
    struct Stroke {
        std::vector<vec4> points;
        vec3 colour;
        float blend;
    };
    std::vector<Stroke> strokes;
};

} // namespace runeal
