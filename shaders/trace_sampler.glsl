// Two-dimensional (0,2) nets. Each path dimension receives an independent
// nested scramble, so successive powers of two also work for progressive AA.
#ifdef __cplusplus
uint bitfieldReverse(uint v) {
    v=(v<<16)|(v>>16);
    v=((v&0x00ff00ffu)<<8)|((v>>8)&0x00ff00ffu);
    v=((v&0x0f0f0f0fu)<<4)|((v>>4)&0x0f0f0f0fu);
    v=((v&0x33333333u)<<2)|((v>>2)&0x33333333u);
    return ((v&0x55555555u)<<1)|((v>>1)&0x55555555u);
}
#endif
uint scramble(uint v,uint key) {
    v^=v*0x3d20adeau;
    v+=key;
    v*=((key>>16)|1u);
    v^=v*0x05526c56u;
    v^=v*0x53a22864u;
    return v;
}
uint sequenceIndex,sequenceKey;
vec2 samples2D(uint dim) {
    uint key=hash(sequenceKey+dim*0x9e3779b9u);
    // Permute sample indices without moving samples out of their dyadic blocks.
    uint x=bitfieldReverse(scramble(bitfieldReverse(sequenceIndex),key));
    uint y=x;
    y^=y>>16;
    y^=(y>>8)&0x00ff00ffu;
    y^=(y>>4)&0x0f0f0f0fu;
    y^=(y>>2)&0x33333333u;
    y^=(y>>1)&0x55555555u;
    return vec2(unit(bitfieldReverse(scramble(x,hash(key+0x923da1u)))),
                unit(bitfieldReverse(scramble(y,hash(key+0x61a379u)))));
}
vec3 sampleDiskDirection(vec3 n,float radius,vec2 q) {
    return normalize(basis(n)*vec3(radius*disk(q),1.0f));
}
vec2 apertureSample(vec2 uv,float blades) {
    if(blades<3.0f) return disk(uv);
    // Equal areas of the regular iris share equal probability mass.
    float sector=uv.x*blades;
    float a0=TAU*floor(sector)/blades;
    float a1=a0+TAU/blades;
    vec2 p=mix(vec2(cos(a0),sin(a0)),vec2(cos(a1),sin(a1)),fract(sector));
    return p*sqrt(uv.y);
}
// Sample the visible GGX normal distribution (Heitz 2018).
vec3 visibleNormal(vec3 n, vec3 wo, float alpha,vec2 xi) {
    mat3 toWorld=basis(n);
    vec3 v=transpose(toWorld)*wo;
    vec3 view=normalize(vec3(alpha*v.x,alpha*v.y,max(1e-5f,v.z)));
    float m=sq(view.x)+sq(view.y);
    vec3 x=m<1e-8f?vec3(1,0,0):vec3(-view.y,view.x,0)*inversesqrt(m);
    vec3 y=cross(view,x);
    vec2 u=disk(xi);
    u.y=mix(sqrt(max(0.0f,1.0f-sq(u.x))),u.y,0.5f+0.5f*view.z);
    vec3 h=x*u.x+y*u.y+view*sqrt(max(0.0f,1.0f-dot(u,u)));
    return toWorld*normalize(vec3(alpha*h.x,alpha*h.y,max(h.z,1e-6f)));
}

