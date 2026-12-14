#version 460
#include "wind.glsl"
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 uv;
layout(location=3) in vec4 color;
layout(location=4) in vec2 detail;
layout(location=0) out vec2 tex;
layout(location=1) out float alpha;
void main() {
    Instance obj=loadInstance(instanceID);
    obj.model=transformVertex(obj.model);
    tex=uv;
    vec3 p=position;
    float wind=detail.y;
    if(draw.atlas!=0u) p=projectLayers(obj.model,position,normal,color,detail,true,tex,wind);
    vec3 world=moveWind((obj.model*vec4(p,1)).xyz,wind);
    alpha=(draw.atlas!=0u?1.0:color.a)*obj.tint.a;
    gl_Position=frame.shadow[draw.view]*vec4(world,1);
}
