#version 460
#include "frame.glsl"
layout(location=0) in vec3 world;
layout(location=2) in vec2 tex;
layout(location=3) in vec4 tint;
// Only the alpha test is paid for hidden layers. Colour and lighting are
// evaluated by the equal-depth pass on the nearest surviving layer.
void main() {
    if(draw.view==1u && world.y<frame.water.x-0.035) discard;
    Material m=materials[draw.material];
    float a=m.albedo.a*tint.a;
    if((int(m.extra.w)&1)!=0) a*=texture(albedoMap,tex*m.extra.x).a;
    if(a<cutoffFor(m.emission.a,tex,gl_FragCoord.xy)) discard;
}
