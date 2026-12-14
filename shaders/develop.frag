#version 460
layout(location=0) in vec2 uv;
layout(location=0) out vec4 outColor;
layout(set=0,binding=0) uniform sampler2D film;
layout(set=0,binding=1) uniform sampler2D bloom;
layout(push_constant) uniform Develop {
    vec4 lens;
    vec4 settings;
    vec4 gate;
    vec4 grade;
} camera;

float luminance(vec3 v) {return dot(v,vec3(0.2126,0.7152,0.0722));}
vec3 sampleFilm(vec2 p) {return textureLod(film,p,0).rgb;}
float dither(vec2 p) {
    return fract(52.9829189*fract(dot(p,vec2(0.06711056,0.00583715))))-0.5;
}
// Fit of the AgX sigmoid by Benjamin Wrensch, adapted from Troy Sobotka's
// log encoding. The input and output of this function are display-encoded.
vec3 sigmoid(vec3 x) {
    vec3 a=x*x;
    vec3 b=a*a;
    return 15.5*b*a-40.14*b*x+31.96*b-6.868*a*x+0.4298*a+0.1191*x-0.00232;
}
vec3 tonemap(vec3 c) {
    // Wide-gamut inset and inverse. A soft shoulder gradually washes the
    // colour from highlights, retaining hue in sunlit saturated pigments.
    const mat3 inset=mat3(0.8424790623,0.0423282423,0.0423756549,
                          0.0784335990,0.8784686365,0.0784336000,
                          0.0792237451,0.0791661275,0.8791429738);
    const mat3 outset=mat3(1.1968790051,-0.0528968518,-0.0529716355,
                          -0.0980208811,1.1519031299,-0.0980434501,
                          -0.0990297441,-0.0989611768,1.1510736726);
    vec3 x=log2(max(vec3(1e-6),inset*c));
    x=clamp((x+12.47393)/16.5,0.0,1.0);
    vec3 value=clamp(sigmoid(x),0.0,1.0);
    value=pow(value,vec3(1.23));
    float luma=luminance(value);
    float contrast=camera.settings.x;
    float saturation=camera.lens.z;
    value=mix(vec3(luma),value,saturation*1.18);
    value=(value-0.435)*contrast+0.435;
    return clamp(outset*value,0.0,1.0);
}
float definition(vec2 p,float y) {
    // Operate on log lightness so that a sparkling highlight cannot
    // produce a dark outline. The range weight limits contrast reversal.
    const vec2 offsets[8]=vec2[](vec2(1,0),vec2(-1,0),vec2(0,1),vec2(0,-1),
                                 vec2(1,1),vec2(-1,1),vec2(1,-1),vec2(-1,-1));
    float v=log2(0.004+y);
    float detail=0.0,weight=1.0;
    for(int i=0;i<8;i++) {
        vec2 pixel=camera.settings.zw*offsets[i];
        float neighbour=luminance(sampleFilm(p+pixel));
        float delta=v-log2(0.004+neighbour);
        float w=exp2(-delta*delta*1.45)*(i<4?1.0:0.66);
        detail+=w*delta;
        weight+=w;
    }
    return exp2(camera.settings.y*clamp(detail/weight,-0.24,0.24));
}
void main() {
    vec3 c=sampleFilm(uv);
    if(camera.settings.y>0.0) c*=definition(uv,luminance(c));
    if(camera.lens.y>0.0) {
        vec3 glow=textureLod(bloom,uv,0.0).rgb;
        c+=camera.lens.y*glow*vec3(1.0,0.963,0.925);
    }
    vec2 pixel=gl_FragCoord.xy+camera.gate.zw;
    vec2 corner=pixel*camera.gate.xy*2.0-1.0;
    float vignette=1.0-camera.lens.w*smoothstep(0.1,2.3,dot(corner,corner));
    c*=camera.grade.rgb*(vignette*camera.lens.x);
    float y=max(0.0,luminance(c));
    c*=exp2(camera.grade.w/(1.0+7.5*y));
    c=tonemap(c*1.46);
    c+=(dither(pixel)+dither(pixel.yx+17.75))/255.0;
    outColor=vec4(c,1);
}

