#pragma once
#include "scene.hpp"

namespace runeal {

struct CameraKey {
    double seconds;
    Camera camera;
};

// Time-aware cubic camera paths. Endpoints use one-sided tangents. Pass the
// resulting camera straight to Scene::camera, or use it as an animation target.
class CameraPath {
public:
    explicit CameraPath(std::vector<CameraKey> keys);
    Camera at(double seconds) const;
    double start() const {return keys.front().seconds;}
    double end() const {return keys.back().seconds;}
private:
    std::vector<CameraKey> keys;
};

} // namespace runeal
