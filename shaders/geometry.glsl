#include "wind.glsl"

layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 uv;
layout(location=3) in vec4 color;
layout(location=4) in vec2 detail;

layout(location=0) out vec3 world;
invariant gl_Position;
layout(location=2) out vec2 tex;
layout(location=3) out vec4 tint;
#ifndef RUNEAL_COVERAGE
layout(location=1) out vec3 n;
layout(location=4) out float ao;
layout(location=5) flat out uint ref;
#endif
void main() {
    Instance obj=loadInstance(instanceID);
    obj.model=transformVertex(obj.model);
    tex=uv;
    float wind=detail.y;
    vec3 p=position;
    if(draw.atlas!=0u) {
        p=projectLayers(obj.model,position,normal,color,detail,false,tex,wind);
        tint=obj.tint;
    } else tint=color*obj.tint;
#ifndef RUNEAL_COVERAGE
    ref=instanceID;
    n=draw.atlas!=0u?vec3(0,1,0):normalize(transpose(inverse(mat3(obj.model)))*normal);
    ao=draw.atlas!=0u?1.0:detail.x;
#endif
    world=moveWind((obj.model*vec4(p,1)).xyz,wind);
    gl_Position=frame.vp[draw.view]*vec4(world,1);
#ifdef RUNEAL_WATER_CLIP
    gl_ClipDistance[0]=draw.view==1u?world.y-frame.water.x+0.035:1.0;
#endif
}
