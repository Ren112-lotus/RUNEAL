#include "journey.hpp"
#include <glm/gtc/constants.hpp>
#include <cmath>

namespace valley {
Journey::Journey(World& world) : w(world) {
    collisions.ground=[&world](vec2 p){return world.surface(p);};
    vec2 axis=glm::normalize(bridgeEnd-bridgeStart);
    vec2 side(-axis.y,axis.x);
    float yaw=std::atan2(-axis.x,-axis.y);
    float length=glm::length(bridgeEnd-bridgeStart);
    for(float sign:{-1.f,1.f}) {
        auto center=(bridgeStart+bridgeEnd)*0.5f+side*sign*1.59f;
        collisions.boxes.push_back({xyz(center,2.25f),{0.098f,3.2f,length*0.5f},yaw});
        vec2 gate=vec2(5.48f,-26.83f)+vec2(0.774f,0.633f)*(2.25f*sign);
        collisions.boxes.push_back({xyz(gate,3.5f),{0.32f,3.2f,0.32f},-0.685f});
    }
    collisions.boxes.push_back({xyz(towerCenter,5.6f),{4.32f,4.8f,4.32f},-0.34f});
    for(auto& lamp:w.lanterns) {
        vec3 p=w.scene.node(lamp.light).local.position;
        if(p.y<3.8f && w.shore->at(xz(p))>0)
            collisions.boxes.push_back({p-vec3(0,0.7f,0),{0.285f,1.28f,0.285f}});
    }
    Geometry g;
    g.sphere(mat4(1),vec3(1),16,8);
    Material m;
    m.surface=Surface::Unlit;
    m.baseColor={0.04f,0.93f,0.85f,1};
    m.emission={0.27f,7.5f,4.2f};
    auto orb=w.model(g,w.scene.material(m),false);
    for(int i=0;i<24;i++) {
        auto p=[](int k){float a=glm::two_pi<float>()*k/24;return vec3(std::cos(a),std::sin(a),0);};
        g.cylinder(p(i),p(i+1),0.026f,0.026f,vec3(1),5,false);
    }
    auto ring=w.model(g,orb.material,false);
    for(auto& e:beacons) {
        e=w.scene.spawn(orb);
        auto& n=w.scene.node(e);
        n.name="Spirit";
        n.visible=false;
        n.light=Light{{0.21f,1.f,0.745f},2.8f,2.3f};
        w.scene.spawn(ring,{{0,0,0},{1,0,0,0},vec3(2.35f)},e);
    }
}
void Journey::resetPosition() {
    vec2 start{-7.12f,10.62f};
    body={};
    body.feet=xyz(start,w.surface(start));
    body.grounded=true;
    before=body.feet;
    auto& cam=w.scene.camera;
    cam.position=body.feet+vec3(0,1.58f,0);
    cam.target=xyz(route[0],cam.position.y-0.68f);
    cam.verticalFov=62;
}
void Journey::start(bool collect) {
    visited=0; age=0; litAt=-30;
    challenge=collect;
    active=true;
    if(challenge) w.lighting(LightPreset::Sunset);
    resetPosition();
    update(1);
}
void Journey::end() {
    active=false;
    challenge=false;
    for(auto e:beacons) w.scene.node(e).visible=false;
}
void Journey::step(vec2 direction,bool jump,bool run,float dt) {
    if(!active) return;
    before=body.feet;
    age+=dt;
    if(challenge && complete()) return;
    direction/=std::max(1.f,glm::length(direction));
    collisions.move(body,direction*(run?6.1f:3.25f),jump,dt);
    if(body.feet.y< -0.62f || !w.shore->contains(xz(body.feet))) resetPosition();
    if(challenge && !complete() && glm::length(xz(body.feet)-route[visited])<1.26f) {
        w.scene.node(beacons[visited]).visible=false;
        ++visited;
        litAt=age;
        if(complete()) w.lighting(LightPreset::Moon);
    }
}
void Journey::update(float blend) {
    if(!active) return;
    if(challenge && complete()) {
        // End on a view of the moon. Returning to free flight keeps this camera.
        double eased=glm::smoothstep(0.0,6.0,age-litAt);
        w.film(19.5+4.36*eased);
        return;
    }
    auto& cam=w.scene.camera;
    vec3 look=cam.direction();
    cam.position=glm::mix(before,body.feet,blend)+vec3(0,1.58f,0);
    cam.target=cam.position+look;
    float t=float(w.scene.time);
    for(size_t i=0;i<beacons.size();i++) {
        auto& node=w.scene.node(beacons[i]);
        node.visible=challenge && i==visited;
        if(!node.visible) continue;
        node.local.position=xyz(route[i],w.surface(route[i])+1.16f+0.146f*std::sin(t*2.21f));
        node.local.rotation=glm::angleAxis(t*1.28f,vec3(0,1,0));
        node.local.scale=vec3(0.115f+0.018f*std::sin(t*3.6f));
    }
}
} // namespace valley
