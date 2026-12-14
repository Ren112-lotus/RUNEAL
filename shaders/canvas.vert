#version 460
layout(location=0) in vec3 positionStroke;
layout(location=1) in vec3 extentRadius;
layout(location=2) in vec2 tex;
layout(location=3) in vec4 tint;
layout(location=4) in vec2 offset;
layout(location=0) out vec2 uv;
layout(location=1) out vec4 color;
layout(location=2) out vec2 local;
layout(location=3) flat out vec4 shape;

void main() {
    gl_Position=vec4(positionStroke.xy,0,1);
    uv=tex;
    color=tint;
    local=offset;
    shape=vec4(extentRadius,positionStroke.z);
}
