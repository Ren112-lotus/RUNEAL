#version 460
layout(location=0) in vec2 uv;
layout(location=0) out vec4 outColor;
layout(set=0,binding=0) uniform sampler2D source;
layout(set=0,binding=1) uniform sampler2D larger;
layout(push_constant) uniform Scatter {
    vec4 params;
    vec4 padding;
} pc;
vec3 tap(vec2 delta) {
    vec3 c=textureLod(source,uv+delta*pc.params.zw,0.0).rgb;
    if(pc.params.x==0.0) {
        // Smoothly suppress veiling glare from low luminances. Prevent an
        // unresolved solar disc from dominating every level of the halo.
        float l=dot(c,vec3(0.2126,0.7152,0.0722));
        c*=l/(0.72+l)*(112.0/(112.0+l));
    }
    return c;
}
vec3 downsample() {
    // Four overlapping 2x2 boxes plus the central half-step box.
    vec3 c=tap(vec2(0))*0.125;
    c+=0.0625*(tap(vec2(-2,0))+tap(vec2(2,0))+tap(vec2(0,-2))+tap(vec2(0,2)));
    c+=0.03125*(tap(vec2(2,2))+tap(vec2(2,-2))+tap(vec2(-2,2))+tap(vec2(-2,-2)));
    c+=0.125*(tap(vec2(1,1))+tap(vec2(1,-1))+tap(vec2(-1,1))+tap(vec2(-1,-1)));
    return c;
}
vec3 upsample() {
    // Dual-filter tent reconstruction. Bilinear taps cover the gaps on
    // the next larger grid and keep a point highlight rotationally smooth.
    vec3 c=tap(vec2(0))*0.25;
    c+=0.125*(tap(vec2(-1,0))+tap(vec2(1,0))+tap(vec2(0,-1))+tap(vec2(0,1)));
    c+=0.0625*(tap(vec2(1,1))+tap(vec2(1,-1))+tap(vec2(-1,1))+tap(vec2(-1,-1)));
    return mix(textureLod(larger,uv,0.0).rgb,c,pc.params.y);
}
void main() {
    outColor=vec4(pc.params.x>1.5?upsample():downsample(),1);
}

