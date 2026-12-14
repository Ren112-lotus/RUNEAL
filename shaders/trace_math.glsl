// Compiles unchanged in the Vulkan compute shader and in the optional
// Embree reference integrator. Keep dimensions in metres and linear light.
#ifdef __cplusplus
#define MUTABLE(T) T&
#define OUTPUT(T) T&
#define CONST_IN(T) const T&
#define FIXED static constexpr
#else
#define MUTABLE(T) inout T
#define OUTPUT(T) out T
#define CONST_IN(T) T
#define FIXED const
#endif

FIXED float PI=3.141592653589793f;
FIXED float TAU=2.0f*PI;
FIXED uint LEAF=1u, ROCK=2u, WOOD=3u, GROUND=4u, SNOW=5u, TILE=6u, UNLIT=7u, PAPER=8u, BARK=9u, BLOSSOM=10u;
FIXED uint BRONZE=11u, GRANITE=12u, MOSS=13u;
FIXED uint PRIMARY=1u, SHADOW=2u, REFLECTION=4u;

struct Hit {
    vec3 p,geometric,normal,base,emission;
    float distance,rough,metal,ao;
    uint type;
    float ior,transmission,thickness;
    vec3 extinction;
};
vec3 shadowTint;
float sat(float f) {return clamp(f,0.0f,1.0f);}
float sq(float f) {return f*f;}
float pow5(float f) {return f*sq(sq(f));}
float luminance(vec3 v) {return dot(v,vec3(0.2126f,0.7152f,0.0722f));}
float max3(vec3 v) {return max(v.r,max(v.g,v.b));}
vec3 linearize(vec3 c) {
    return mix(pow((c+0.055f)/1.055f,vec3(2.4f)),c/12.92f,lessThan(c,vec3(0.04045f)));
}
vec3 safeNormal(vec3 v,vec3 fallback) {
    float m=dot(v,v);
    return m>1e-16f?v*inversesqrt(m):fallback;
}
uint hash(uint v) {
    v^=v>>16; v*=0x7feb352du;
    v^=v>>15; v*=0x846ca68bu;
    return v^(v>>16);
}
float unit(uint x) {return float(x>>8)*(1.0f/16777216.0f);}
uint rng;
float random() {rng=rng*747796405u+2891336453u; return unit(hash(rng));}
vec2 pairSample() {float x=random(); return vec2(x,random());}
vec2 disk(vec2 q) {float a=q.x*TAU; return sqrt(q.y)*vec2(cos(a),sin(a));}
mat3 basis(vec3 n) {
    float signZ=n.z>=0.0f?1.0f:-1.0f;
    float a=-1.0f/(signZ+n.z);
    float b=n.x*n.y*a;
    return mat3(vec3(1.0f+signZ*n.x*n.x*a,signZ*b,-signZ*n.x),
                vec3(b,signZ+n.y*n.y*a,-n.y),n);
}
vec3 cosineDir(vec3 n,vec2 xi) {
    return basis(n)*vec3(disk(xi),sqrt(1.0f-xi.y));
}
vec3 bary(vec2 p) {return vec3(1.0f-p.x-p.y,p.x,p.y);}
float epsilon(vec3 p) {return max(0.00008f,0.000002f*max3(abs(p)));}

