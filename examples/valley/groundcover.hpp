#pragma once
#include "botany.hpp"
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>

namespace valley::flora::garden {
constexpr float pi=glm::pi<float>();
constexpr float tau=glm::two_pi<float>();
constexpr float goldenAngle=2.39996323f;
inline vec3 up(float y) {return {0,y,0};}
inline vec3 ray(float a) {return {std::cos(a),0,std::sin(a)};}
inline vec3 axis(vec3 normal) {
    return glm::normalize(glm::cross(normal,std::abs(normal.y)>0.82f?vec3(0,0,1):up(1)));
}

// Raised midrib and independently tapered margins. The constant angular
// rate along the blade gives an exact circular arc for the centre line.
struct Blade {
    vec3 root,direction,tint;
    float length,width,angle,bend,twist;
    vec3 point(float t) const {
        float a=angle+t*bend;
        float lift=std::sin(a)-std::sin(angle);
        float run=std::cos(angle)-std::cos(a);
        return root+(up(lift)+direction*run)*(length/bend);
    }
    void grow(Geometry& g,int steps,float ribbonWidth=0) const;
};
struct Specimen {
    std::vector<Model> parts;
    void add(World& w,Geometry& g,MaterialId material,float distance=84);
    void plant(World& w,const mat4& t,vec3 dye=vec3(1)) const;
};

struct Flowers {
    std::array<std::vector<Specimen>,4> species;
    std::vector<Specimen> iris;
    explicit Flowers(World& w);
};

void groundcover(World& w);
} // namespace valley::flora::garden

