bool thin(uint type) {return type==LEAF || type==BLOSSOM;}
vec3 fresnel0(CONST_IN(Hit) h) {
    float reflectance=sq((h.ior-1.0f)/(h.ior+1.0f));
    return mix(vec3(thin(h.type)?0.027f:reflectance),h.base,h.metal);
}
vec3 schlick(vec3 f0,float cosine) {
    return mix(f0,vec3(1),pow5(1.0f-sat(cosine)));
}
float masking(float cosine,float a2) {
    float t=cosine*cosine;
    return (2.0f*cosine)/(cosine+sqrt(t+a2*(1.0f-t)));
}
// Diffuse reflection plus thin-sheet transmission. The split keeps the
// two lobes sharing a common energy budget even under a white sky.
vec3 scatterTint(CONST_IN(Hit) h, bool transmitted) {
    if(h.type==BLOSSOM) {
        if(transmitted) return mix(h.base,sqrt(h.base),0.42f)*0.49f;
        return h.base*0.55f;
    }
    if(h.type==LEAF) {
        if(transmitted) return sqrt(max(h.base,vec3(0)))*h.base*0.20f+h.base*0.23f;
        return h.base*0.73f;
    }
    return h.base*(1.0f-h.metal);
}
vec3 response(CONST_IN(Hit) h,vec3 wo,vec3 wi) {
    vec3 n=h.normal;
    float ndl=dot(n,wi);
    if(ndl<=0.0f) {
        if(!thin(h.type)) return vec3(0);
        return scatterTint(h,true)*(-ndl/PI)*(1.0f+0.69f*pow5(sat(dot(-wo,wi))));
    }
    float ndv=max(0.001f,dot(n,wo));
    vec3 halfway=safeNormal(wo+wi,n);
    float ndh=sat(dot(n,halfway)),vdh=sat(dot(wo,halfway));
    vec3 f=schlick(fresnel0(h),vdh);
    float a2=sq(sq(h.rough));
    float d=a2/(PI*sq(sq(ndh)*(a2-1.0f)+1.0f));
    float geometry=masking(ndv,a2)*masking(ndl,a2);
    vec3 spec=f*(d*geometry/(4.0f*ndv));
    float edge=2.0f*sq(vdh)*h.rough-0.5f;
    float diffuse=(1.0f+edge*pow5(1.0f-ndl))*(1.0f+edge*pow5(1.0f-ndv));
    return scatterTint(h,false)*((1.0f-f)*ndl*(diffuse/PI))+spec;
}
vec3 offsetPoint(CONST_IN(Hit) h, vec3 wi) {
    return h.p+h.geometric*(dot(wi,h.geometric)>=0.0f?epsilon(h.p):-epsilon(h.p));
}
vec3 directLight(CONST_IN(Hit) h,vec3 wo,vec3 wi,float distance,vec3 irradiance) {
    bool sheet=thin(h.type);
    if(!sheet && (dot(wi,h.normal)<=0.0f || dot(wi,h.geometric)<=0.0f)) return vec3(0);
    if(blocked(offsetPoint(h,wi),wi,distance)) return vec3(0);
    return response(h,wo,wi)*irradiance*shadowTint;
}
// One-sample importance resampling of local area lights. Draw only from
// emitters in range, with probabilities proportional to incident irradiance.
vec3 localLight(CONST_IN(Hit) h,vec3 wo) {
    float sum=0.0f;
    uint choice=0u;
    for(uint i=0u;i<frame.settings.y;i++) {
        vec4 light=frame.lights[i].positionRadius;
        vec3 delta=vec3(light)-h.p;
        float d2=dot(delta,delta);
        if(d2>=sq(light.w) || d2<0.0001f) continue;
        float weight=frame.lights[i].colorPower.w*sq(1.0f-d2/sq(light.w))/(d2+0.14f);
        sum+=weight;
        if(random()*sum<weight) choice=i;
    }
    if(sum<=0.0f) return vec3(0);
    Lamp lamp=frame.lights[choice];
    vec3 delta=vec3(lamp.positionRadius)-h.p;
    float radius=min(0.15f,lamp.positionRadius.w*0.035f);
    delta+=basis(normalize(delta))*vec3(disk(pairSample())*radius,0.0f);
    float dist=length(delta);
    return directLight(h,wo,delta/dist,max(0.001f,dist-radius),vec3(lamp.colorPower)*sum);
}

bool scatter(CONST_IN(Hit) h,vec3 wo,vec2 xi,OUTPUT(vec3) wi,
             MUTABLE(vec3) throughput,MUTABLE(float) cone) {
    vec3 n=h.normal;
    vec3 f0=fresnel0(h);
    float cosine=sat(dot(n,wo));
    float pSpec=1.0f;
    if(h.metal<0.9999f) {
        float a=luminance(schlick(f0,cosine));
        float b=luminance(h.base)*(1.0f-h.metal);
        pSpec=clamp(a/max(a+b,1e-5f),0.08f,0.91f);
    }
    if(random()<pSpec) {
        float alpha=sq(h.rough);
        vec3 micro=visibleNormal(n,wo,alpha,xi);
        wi=reflect(-wo,micro);
        if(dot(wi,n)<=0.0f || dot(wi,h.geometric)<=0.0f) return false;
        throughput*=schlick(f0,dot(wo,micro))*(masking(dot(n,wi),sq(alpha))/pSpec);
        cone+=0.075f*alpha;
    } else {
        float pTransmit=h.type==BLOSSOM?0.48f:(h.type==LEAF?0.32f:0.0f);
        bool transmitted=pTransmit>0.0f && random()<pTransmit;
        wi=cosineDir(transmitted?-n:n,xi);
        if(!thin(h.type) && dot(wi,h.geometric)<=0.0f) return false;
        float probability=(1.0f-pSpec)*(transmitted?pTransmit:(1.0f-pTransmit));
        throughput*=scatterTint(h,transmitted)*((1.0f-0.04f)/probability);
        cone=max(cone,0.09f);
    }
    return max3(throughput)>0.00001f;
}

