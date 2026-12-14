#version 460
#include "frame.glsl"
layout(location=0) in vec2 uv;
layout(location=1) in vec4 color;
layout(location=2) in vec2 local;
layout(location=3) flat in vec4 shape;
layout(location=0) out vec4 outColor;

void main() {
    vec4 c=color;
    if(draw.material!=0xffffffffu) {
        vec4 tex=texture(albedoMap,uv);
        c*=materials[draw.material].albedo*vec4(linearize(tex.rgb),tex.a);
    } else {
        vec2 q=abs(local)-shape.xy+shape.z;
        float d=length(max(q,vec2(0)))+min(max(q.x,q.y),0.0)-shape.z;
        float feather=max(0.0001,0.68*fwidth(d));
        if(shape.w>0.0) d=max(d,-shape.w-d);
        c.a*=1.0-smoothstep(-feather,feather,d);
    }
    outColor=vec4(frame.options.z>0.5?c.rgb:gammaEncode(c.rgb),c.a);
}
