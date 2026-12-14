#version 460
#include "frame.glsl"
layout(location=0) in vec2 uv;
layout(location=0) out vec4 outColor;
void main() {
    vec2 d=0.5/frame.screen.xy;
    vec3 c=(texture(postColor,uv+d).rgb+texture(postColor,uv-d).rgb+
            texture(postColor,uv+vec2(d.x,-d.y)).rgb+texture(postColor,uv-vec2(d.x,-d.y)).rgb)*0.25;
    float bright=max(c.r,max(c.g,c.b))*frame.lens.x;
    outColor=vec4(min(c,vec3(12))*smoothstep(0.65,1.8,bright),1);
}
