#include "valley.hpp"
#include <cmath>

namespace valley {
namespace {
CameraKey key(double t,vec3 eye,vec3 target,float fov) {
    return {t,{eye,target,{0,1,0},fov,0.065f,3600}};
}
CameraKey bridge(double t,float distance) {
    return key(t,xyz(glm::mix(bridgeStart,bridgeEnd,distance),bridgeHeight(distance)+1.74f),
               {7.26f,7.56f+distance*4.95f,-29.72f},51.2f+distance*13.3f);
}
}
void World::film(double time) {
    struct Shot { unsigned view; LightPreset mode; CameraPath path; };
    static const Shot shots[]={
        {1,LightPreset::Morning,CameraPath({
            key(0,{0.14f,5.46f,20.6f},{-0.7f,6.53f,-14},43.6f),
            key(2.65,{1.5f,4.87f,19.1f},{-0.6f,6.35f,-14},43.f),
            key(5.5,{3.11f,4.05f,16.7f},{-0.45f,6.17f,-16},44.7f)})},
        {2,LightPreset::Noon,CameraPath({bridge(5.5,0.045f),bridge(7.75,0.241f),bridge(10,0.414f)})},
        {5,LightPreset::Morning,CameraPath({
            key(10,{2.66f,1.13f,-8.45f},{11.7f,8.16f,-32.f},56.9f),
            key(12,{5.52f,1.51f,-7.84f},{11.36f,8.27f,-31.7f},54.4f),
            key(14,{8.66f,1.84f,-8.23f},{11.04f,8.6f,-31.4f},54.f)})},
        {4,LightPreset::Sunset,CameraPath({
            key(14,{39.9f,21.1f,6.21f},{1.6f,7.98f,-31.f},45.7f),
            key(16.7,{34.2f,22.4f,10.8f},{-0.85f,7.8f,-31.f},44.5f),
            key(19.5,{27.8f,23.77f,12.9f},{-1.42f,7.75f,-30.7f},44.9f)})},
        {6,LightPreset::Moon,CameraPath({
            key(19.5,{1.65f,2.32f,10.4f},{-0.45f,6.24f,-15.7f},51.4f),
            key(21.6,{1.97f,3.68f,14.94f},{-0.44f,6.14f,-14.97f},46.5f),
            key(24,{1.5f,4.87f,19.1f},{-0.6f,6.35f,-14},43.f)})}
    };
    double t=std::fmod(time,24.0);
    for(auto& segment:shots) {
        if(t>=segment.path.end()) continue;
        if(preset!=segment.mode) lighting(segment.mode);
        shot=segment.view;
        scene.camera=segment.path.at(t);
        break;
    }
}
} // namespace valley
