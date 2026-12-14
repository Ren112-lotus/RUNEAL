// Equal-area projection of the visible hemisphere. A star is an unresolved
// emitter. Convolve with an angular point spread function before sampling to
// keep its energy stable as image resolution or field of view changes.
vec3 stellarLayer(vec2 disc,float cells,float probability,float size,float power,uint key) {
    vec2 p=disc*cells;
    uint seed=hash(lattice(ivec3(ivec2(floor(p)),int(key))));
    float population=unit(seed);
    if(population>probability) return vec3(0);
    vec2 centre=vec2(unit(hash(seed+3u)),unit(hash(seed+19u)))*0.58f+0.21f;
    float temperature=unit(hash(seed+37u));
    float radius=size*(0.84f+unit(hash(seed+7u))*0.41f);
    float width=sqrt(sq(radius)+sq(frame.up.w*0.26f));
    vec2 delta=(fract(p)-centre)/(cells*width);
    float dist=dot(delta,delta);
    if(dist>9.0f) return vec3(0);
    float magnitude=pow5(1.0f-population/probability);
    float brightness=(0.032f+0.968f*magnitude)*power*sq(radius/width);
    vec3 colour=mix(vec3(1.0f,0.69f,0.42f),vec3(0.53f,0.703f,1.0f),temperature);
    return colour*(brightness*exp(-1.34f*dist));
}
vec3 stars(vec3 dir) {
    if(dir.y<=0.0f) return vec3(0);
    vec2 disc=vec2(dir.x,dir.z)*inversesqrt(1.0f+dir.y);
    vec3 sum=stellarLayer(disc,57.f,0.17f,0.000582f,6.8f,791u);
    sum+=stellarLayer(disc,154.f,0.237f,0.000319f,3.86f,21u);
    float galaxy=1.f-smoothstep(0.0f,0.25f,abs(dot(dir,normalize(vec3(0.78f,-0.65f,-0.08f)))));
    sum+=stellarLayer(disc,321.f,0.18f+0.57f*galaxy,0.000217f,1.81f,1564u);
    return sum*smoothstep(0.024f,0.283f,dir.y);
}

float basaltPlain(vec3 p,vec2 center,float radius) {
    vec3 c=vec3(center,sqrt(max(0.0f,1.0f-dot(center,center))));
    return length(p-c)/radius;
}

float impacts(vec3 coord,float scale) {
    vec3 p=coord*scale;
    uint seed=hash(lattice(ivec3(floor(p))));
    vec3 q=fract(p)-0.5f;
    q+=vec3(unit(seed)-0.5f,unit(hash(seed))-0.5f,unit(hash(seed+16u))-0.5f)*0.391f;
    float radius=0.034f+0.244f*pow5(unit(hash(seed+59u)));
    float d=length(q)/radius;
    float floorShade=1.0f-smoothstep(0.67f,1.0f,d);
    float lip=exp(-sq(7.0f*(d-1.0f)));
    return -0.39f*floorShade+0.59f*lip;
}

// Basaltic plains, regolith and several generations of impacts on a sphere.
// The lunar disc is evaluated along the actual camera or reflected ray.
vec3 lunarRadiance(vec3 light,vec3 v,float limb) {
    mat3 axes=basis(light);
    vec2 xy=vec2(dot(axes[0],v),dot(axes[1],v))/frame.sun.w;
    vec3 n=normalize(vec3(xy,limb));
    float maria=basaltPlain(n,vec2(-0.33f,0.39f),0.319f);
    maria=min(maria,basaltPlain(n,vec2(-0.674f,0.17f),0.244f));
    maria=min(maria,basaltPlain(n,vec2(-0.538f,-0.192f),0.186f));
    maria=min(maria,basaltPlain(n,vec2(-0.173f,-0.224f),0.208f));
    maria=min(maria,basaltPlain(n,vec2(0.241f,0.363f),0.182f));
    maria=min(maria,basaltPlain(n,vec2(0.414f,0.056f),0.197f));
    maria=min(maria,basaltPlain(n,vec2(0.624f,-0.18f),0.124f));
    maria=min(maria,basaltPlain(n,vec2(0.774f,0.297f),0.099f));
    float terrain=fractal(n*12.f,6);
    float rough=fractal(n*47.f+vec3(19,1,7),5);
    float seas=1.0f-smoothstep(0.61f,1.17f,maria+0.84f*(terrain-0.47f));
    float crater=impacts(n,8.7f)+0.72f*impacts(n,15.3f)+0.36f*impacts(n,29.79f);
    vec2 impact=xy-vec2(-0.126f,-0.713f);
    float radius=length(impact);
    float ejecta=field(vec3(impact/max(0.001f,radius),0.31f)*9.2f);
    float rays=(0.063f+0.82f*pow5(ejecta))*exp(-radius*4.17f);
    float regolith=0.61f+0.28f*terrain+0.67f*rough+crater+rays;
    float phase=sat(dot(n,normalize(vec3(0.371f,0.193f,1.f))));
    float lightness=0.073f+0.85f*sqrt(phase/max(0.29f,phase+limb));
    vec3 rock=mix(vec3(1.11f,1.02f,0.89f),vec3(0.49f,0.479f,0.51f),seas);
    return rock*(max(0.056f,regolith)*lightness*4.67f*max3(vec3(frame.sunlight)));
}

