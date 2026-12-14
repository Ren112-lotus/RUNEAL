#version 460
#include "frame.glsl"
layout(location=0) in vec2 tex;
layout(location=1) in float alpha;
void main() {
    Material m=materials[draw.material];
    float a=texture(albedoMap,tex*m.extra.x).a*m.albedo.a*alpha;
    if(a<cutoffFor(m.emission.a,tex,gl_FragCoord.xy)) discard;
}
