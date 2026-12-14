#include <runeal/camera.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace runeal {
CameraPath::CameraPath(std::vector<CameraKey> path):keys(std::move(path)) {
    if(keys.empty()) throw std::invalid_argument("Empty camera path");
    for(size_t i=0;i<keys.size();i++) {
        if(!std::isfinite(keys[i].seconds) || (i && keys[i-1].seconds>=keys[i].seconds))
            throw std::invalid_argument("Camera keys must have increasing times");
        keys[i].camera.view();
        keys[i].camera.projection(1);
    }
}
Camera CameraPath::at(double seconds) const {
    if(!std::isfinite(seconds)) throw std::invalid_argument("Invalid camera time");
    if(seconds<=start()) return keys.front().camera;
    if(seconds>=end()) return keys.back().camera;
    size_t i=std::upper_bound(keys.begin(),keys.end(),seconds,
        [](double t,const CameraKey& k){return t<k.seconds;})-keys.begin();
    const CameraKey& a=keys[i>1?i-2:0];
    const CameraKey& b=keys[i-1];
    const CameraKey& c=keys[i];
    const CameraKey& d=keys[std::min(keys.size()-1,i+1)];
    double dt=c.seconds-b.seconds;
    float t=float((seconds-b.seconds)/dt);
    float t2=t*t,t3=t2*t;
    auto interpolate=[&](auto field) {
        auto db=(c.camera.*field-a.camera.*field)*float(dt/(c.seconds-a.seconds));
        auto dc=(d.camera.*field-b.camera.*field)*float(dt/(d.seconds-b.seconds));
        return (2*t3-3*t2+1)*(b.camera.*field)+(t3-2*t2+t)*db+
               (-2*t3+3*t2)*(c.camera.*field)+(t3-t2)*dc;
    };
    Camera result;
    result.position=interpolate(&Camera::position);
    result.target=interpolate(&Camera::target);
    result.up=glm::normalize(interpolate(&Camera::up));
    result.verticalFov=std::clamp(interpolate(&Camera::verticalFov),1.f,178.f);
    result.nearPlane=glm::mix(b.camera.nearPlane,c.camera.nearPlane,t);
    result.farPlane=glm::mix(b.camera.farPlane,c.camera.farPlane,t);
    result.view();
    return result;
}
} // namespace runeal
