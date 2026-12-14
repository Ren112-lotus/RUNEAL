#pragma once
#include "valley.hpp"

namespace valley {

// Small playable example. Collect the five lights from the shore to the temple.
class Journey {
public:
    explicit Journey(World& w);
    void start(bool collect);
    void end();
    void step(vec2 direction,bool jump,bool run,float dt);
    void update(float interpolation);
    void resetPosition();
    void prepareHud();
    void draw(Size window,std::string_view performance={});
    Canvas hud;
    bool walking() const {return active;}
    bool collecting() const {return challenge;}
    size_t count() const {return visited;}
    bool complete() const {return visited==route.size();}
    vec3 feet() const {return body.feet;}
    vec2 nextGoal() const {return route.at(visited);}
    static constexpr std::array<vec2,5> route{{
        {-9.33f,3.5f},{-10.72f,-4.204f},{-4.f,-13.9f},{2.44f,-23.192f},{6.63f,-28.03f}
    }};
private:
    std::optional<Font> font;
    double age=0,litAt=-30;
    World& w;
    CollisionWorld collisions;
    Character body;
    std::array<Entity,route.size()> beacons;
    bool active=false, challenge=false;
    size_t visited=0;
    vec3 before{0};
};
} // namespace valley
