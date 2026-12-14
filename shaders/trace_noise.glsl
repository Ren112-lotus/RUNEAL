// Lattice noise with analytic partial derivatives. Use its gradient for
// continuous bump normals instead of three extra finite-difference lookups.
uint lattice(ivec3 p) {
    return uint(p.x)*0xa341316cu+uint(p.y)*0xc8013ea5u+uint(p.z)*0xad90777du;
}
vec4 noiseGrad(vec3 p) {
    uint base=lattice(ivec3(floor(p)));
    vec3 f=fract(p);
    vec3 u=f*f*f*(f*(f*6.0f-15.0f)+10.0f);
    vec3 d=30.0f*f*f*(f-1.0f)*(f-1.0f);
    uint a=base,b=base+0xc8013ea5u,c=base+0xad90777du,e=c+0xc8013ea5u;
    vec4 l=vec4(unit(hash(a)),unit(hash(b)),unit(hash(c)),unit(hash(e)));
    vec4 r=vec4(unit(hash(a+0xa341316cu)),unit(hash(b+0xa341316cu)),
                unit(hash(c+0xa341316cu)),unit(hash(e+0xa341316cu)));
    vec4 x=mix(l,r,u.x);
    vec4 dx=r-l;
    float y0=mix(x.x,x.y,u.y), y1=mix(x.z,x.w,u.y);
    return vec4(d.x*mix(mix(dx.x,dx.y,u.y),mix(dx.z,dx.w,u.y),u.z),
                d.y*mix(x.y-x.x,x.w-x.z,u.z),
                d.z*(y1-y0),mix(y0,y1,u.z));
}
float field(vec3 p) {return noiseGrad(p).w;}
float fractal(vec3 p,int octaves) {
    float f=0.0f,weight=0.53f;
    for(int i=0;i<octaves;i++) {
        f+=weight*field(p);
        weight*=0.5f;
        p=vec3(p.z+p.y*0.75f, p.x, p.y-p.z*0.75f)*vec3(1.632f,2.04f,1.632f)+vec3(9.31f,5.9f,2.3f);
    }
    return f;
}

