#include "trace_surface.glsl"
bool acceptHit(CONST_IN(Vertex) a, CONST_IN(Vertex) b, CONST_IN(Vertex) c,
               CONST_IN(RayMaterial) m, vec4 tint, vec3 w,bool shadow) {
    float opacity=tint.a*m.base.a*dot(w,vec3(a.color.a,b.color.a,c.color.a));
    vec2 uv=(w.x*a.uv+w.y*b.uv+w.z*c.uv)*m.params.w;
    vec4 tex=m.maps.x==0u?vec4(1):texel(m.maps.x,uv,0.0f);
    opacity*=tex.a;
    if(opacity<m.emission.a || (m.surface.w>=0.5f && opacity<=random())) return false;
    if(shadow && m.optics.y>0.0f) {
        // For explicit connections to finite lights, integrate a thin slab
        // along the straight shadow segment. Each face of a closed shell
        // contributes half of the specified thickness. Camera and bounce
        // rays instead follow refracted paths and use their actual lengths.
        float tr=m.optics.y*(1.0f-m.params.y);
        if(m.extra.y!=0u) tr*=texel(m.extra.y,uv,0.0f).r;
        if(tr<=0.0f) return true;
        float d=m.optics.z;
        if(m.extra.z!=0u) d*=texel(m.extra.z,uv,0.0f).g;
        vec3 dye=vec3(w.x*a.color+w.y*b.color+w.z*c.color)*vec3(m.base)*vec3(tint);
        dye=clamp(dye*linearize(vec3(tex)),vec3(0),vec3(1));
        float fresnel=sq((m.optics.x-1.0f)/(m.optics.x+1.0f));
        vec3 visibility=dye*tr*sq(1.0f-fresnel)*exp(-vec3(m.extinction)*d);
        shadowTint*=d>0.0f?sqrt(visibility):visibility;
        return max3(shadowTint)<1.e-5f;
    }
    return true;
}

void shadeHit(CONST_IN(Vertex) a,CONST_IN(Vertex) b,CONST_IN(Vertex) c,
              CONST_IN(RayMaterial) m,vec4 tint,vec3 w,mat3 transform,mat3 normalMatrix,
              vec3 origin,vec3 dir,float t,float cone,OUTPUT(Hit) hit) {
    vec3 e1=transform*(b.position-a.position),e2=transform*(c.position-a.position);
    vec3 normal=normalMatrix*(w.x*a.normal+w.y*b.normal+w.z*c.normal);
    bool leaving=dot(normal,dir)>0.0f;
    vec3 crossProduct=cross(e1,e2);
    vec3 geo=safeNormal(crossProduct,-dir);
    if(dot(dir,geo)>0.0f) geo=-geo;
    normal=safeNormal(normal,geo);
    if(dot(normal,geo)<0.0f) normal=-normal;
    vec2 uv=(w.x*a.uv+w.y*b.uv+w.z*c.uv)*m.params.w;
    vec2 uv1=(b.uv-a.uv)*m.params.w,uv2=(c.uv-a.uv)*m.params.w;
    float det=uv1.x*uv2.y-uv1.y*uv2.x;
    float footprint=t*cone*sqrt(abs(det)/max(1e-15f,length(crossProduct)));
    vec3 color=vec3(w.x*a.color+w.y*b.color+w.z*c.color)*vec3(m.base)*vec3(tint);
    if(m.maps.x!=0u) color*=linearize(vec3(texel(m.maps.x,uv,footprint)));
    if(m.maps.y!=0u && abs(det)>1e-10f) {
        vec3 tangent=(uv2.y*e1-uv1.y*e2)/det;
        tangent=safeNormal(tangent-normal*dot(normal,tangent),basis(normal)[0]);
        vec3 bi=cross(normal,tangent);
        bi*=sign(dot(bi,(uv1.x*e2-uv2.x*e1)/det));
        vec3 perturb=vec3(texel(m.maps.y,uv,footprint))*2.0f-1.0f;
        normal=safeNormal(normal*perturb.z+(tangent*perturb.x+bi*perturb.y)*m.params.z,normal);
    }
    vec2 mr=vec2(m.params);
    if(m.maps.z!=0u) {
        vec4 map=texel(m.maps.z,uv,footprint);
        mr*=vec2(map.g,map.b);
    }
    vec3 emission=vec3(m.emission);
    if(m.maps.w!=0u) emission*=linearize(vec3(texel(m.maps.w,uv,footprint)));
    float ao=dot(w,vec3(a.detail.x,b.detail.x,c.detail.x));
    if(m.extra.x!=0u) ao*=mix(1.0f,texel(m.extra.x,uv,footprint).r,m.surface.z);
    float transmission=m.optics.y*(1.0f-sat(mr.y));
    float thickness=m.optics.z;
    if(m.extra.y!=0u) transmission*=texel(m.extra.y,uv,footprint).r;
    if(m.extra.z!=0u) thickness*=texel(m.extra.z,uv,footprint).g;
    hit=Hit(origin+dir*t,geo,normal,color,emission,t,clamp(mr.x,0.045f,1.0f),sat(mr.y),ao,uint(m.surface.x),
            m.optics.x,transmission,leaving?-thickness:thickness,vec3(m.extinction));
    vec3 du=vec3(0),dv=vec3(0);
    if(hit.type==WOOD && abs(det)>1e-10f) {
        du=(uv2.y*e1-uv1.y*e2)/det;
        dv=(uv1.x*e2-uv2.x*e1)/det;
    }
    surfaceDetail(hit,uv,dir,cone*t,du,dv);
    if(dot(hit.normal,dir)>-0.015f)
        hit.normal=safeNormal(hit.normal-dir*(dot(hit.normal,dir)+0.025f),geo);
}

