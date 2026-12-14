// Procedural relief in metres. Shared by rasterization and path tracing.
// Analytic noise gradients are projected onto the actual surface. Frequencies
// beyond the ray cone or raster footprint fade to their average.
float detailWeight(float footprint,float hz) {
    return 1.0f-smoothstep(0.19f,0.92f,footprint*hz);
}
vec3 perturbNormal(vec3 n,vec3 grad) {
    return normalize(n-(grad-n*dot(n,grad)));
}
vec3 closeGrain(vec3 p,float scale,float footprint,MUTABLE(vec3) color,float strength) {
    float fade=detailWeight(footprint,scale);
    if(fade<=0.0f) return vec3(0);
    vec4 grains=noiseGrad(p*scale);
    color*=1.0f+strength*fade*(grains.w-0.50f);
    return vec3(grains)*fade;
}

// A continuous 3D field is essential on a sculpted trunk. Cylindrical
// coordinates pinch where several branches share a single surface.
void livingBark(vec3 p,float footprint,MUTABLE(vec3) color,MUTABLE(vec3) n,MUTABLE(float) rough) {
    mat3 frame3=mat3(vec3(0.80f,0,-0.60f),vec3(0,1,0),vec3(0.60f,0,0.80f));
    vec3 point=frame3*p;
    float warp=fractal(point*vec3(3.48f,1.17f,3.62f),4)-0.45f;
    float twist=field(point*vec3(3.2f,1.73f,3.5f)+6.73f)-0.50f;
    vec3 q=point+vec3(warp*0.097f,0.043f*twist,twist*0.093f);
    q+=vec3(0.011f,0.006f,-0.015f)*field(q*vec3(29.1f,6.2f,27.4f));
    vec4 growth=noiseGrad(q*vec3(13.5f,3.1f,14.9f));
    vec4 plate=noiseGrad(q*vec3(43.86f,12.58f,47.16f));
    vec4 flake=noiseGrad(q*vec3(105.4f,52.3f,118.1f));
    float edge=growth.w-0.481f+0.23f*(plate.w-0.5f)+0.09f*(flake.w-0.5f);
    float groove=1.0f-smoothstep(0.0f,0.081f,abs(edge));
    float wide=detailWeight(footprint,16.0f);
    float small=detailWeight(footprint,46.0f);
    float fine=detailWeight(footprint,99.0f);
    float cut=(groove*wide)*smoothstep(0.08f,0.56f,plate.w+twist);
    float cracks=smoothstep(0.65f,0.89f,plate.w+0.13f*flake.w)*small;
    float ripple=0.52f+0.64f*growth.w+0.43f*warp+0.24f*twist;
    float fiber=1.0f+0.85f*(plate.w-0.5f)*small+0.82f*(flake.w-0.5f)*fine;
    vec3 base=color*max(0.12f,ripple)*max(0.08f,fiber)*(1.0f-0.72f*cut)*(1.0f-0.53f*cracks);
    // Short horizontal lenticels catch the sun on older cherry bark.
    vec4 flecks=noiseGrad((q+vec3(0,0.009f,0)*plate.w)*vec3(32.0f,231.0f,30.0f));
    float pores=detailWeight(footprint,169.0f);
    float marks=smoothstep(0.73f,0.92f,flecks.w+0.03f*flake.w)*pores;
    vec3 tan=mix(vec3(0.124f,0.078f,0.050f),vec3(0.361f,0.249f,0.144f),plate.w);
    base=mix(base,tan,marks*0.88f);
    float age=fractal(p*2.94f,5)+0.23f*twist+0.13f*n.x+0.27f*n.y;
    float lichen=smoothstep(0.569f,0.712f,age+0.26f*(plate.w-0.5f)+0.14f*(flake.w-0.5f));
    float growthCover=smoothstep(0.675f,0.84f,age+0.46f*(growth.w-0.5f)+0.122f*flake.w);
    vec3 moss=mix(vec3(0.032f,0.051f,0.008f),vec3(0.164f,0.214f,0.038f),plate.w);
    vec3 skin=mix(vec3(0.172f,0.179f,0.138f),moss,growthCover);
    color=mix(base,skin*(0.49f+0.76f*flecks.w)*(0.43f+flake.w),lichen*0.95f);
    vec3 grit=closeGrain(q,292.0f,footprint,color,0.86f);
    vec3 gradient=vec3(growth)*vec3(1.0f,0.23f,1.0f)*wide*(0.162f+0.47f*sign(edge)*cut);
    gradient+=vec3(plate)*vec3(1,0.38f,1)*small*(0.224f-0.29f*cracks);
    gradient+=vec3(flake)*fine*0.189f+vec3(flecks)*vec3(0.087f,0.47f,0.087f)*marks+grit*0.186f;
    n=perturbNormal(n,gradient*frame3);
    rough=clamp(0.76f+0.21f*plate.w+0.082f*growthCover-0.18f*marks,0.5f,0.99f);
}

void timber(vec3 p,vec2 uv,vec3 du,vec3 dv,float footprint,
            MUTABLE(vec3) color,MUTABLE(vec3) n,MUTABLE(float) rough) {
    float u=length(du),v=length(dv);
    if(min(u,v)<1e-5f) return;
    vec3 tangent=du/u;
    vec3 bitangent=dv/v;
    // Split timber along the longest edge. Project in true surface metres
    // instead of stretching a unit square across beams of different lengths.
    bool longU=u>v;
    vec3 along=longU?tangent:bitangent;
    vec3 across=longU?bitangent:tangent;
    vec2 lengths=uv*vec2(u,v);
    float x=longU?lengths.x:lengths.y;
    float y=longU?lengths.y:lengths.x;
    // The material seed remains continuous on a bent rail where the
    // differential tangent frame changes at each step along a curve.
    float board=dot(color,vec3(29.14f,42.77f,22.07f));
    vec3 wood=vec3(x,y,board);
    vec4 knot=noiseGrad(wood*vec3(1.74f,5.3f,1.2f));
    float sweep=field(wood*vec3(0.67f,2.3f,0.95f));
    // A cut wanders across the annual rings and diverts around knots.
    float swirl=smoothstep(0.56f,0.924f,knot.w);
    float grainY=y+0.028f*(knot.w-0.5f)+0.054f*(sweep-0.5f)+0.027f*swirl;
    vec4 fiber=noiseGrad(vec3(x*6.2f,grainY*177.f,board));
    vec4 stripes=noiseGrad(vec3(x*1.03f,grainY*39.1f,board*1.77f));
    float phase=grainY*380.0f+4.0f*stripes.w+1.6f*knot.w;
    float rings=sin(phase);
    float macro=detailWeight(footprint,42.0f),micro=detailWeight(footprint,178.0f);
    float grain=rings*0.238f*macro+0.57f*(stripes.w-0.5f)*macro+0.78f*(fiber.w-0.5f)*micro;
    float varnish=smoothstep(0.013f,0.18f,color.r)*sat(1.42f-4.22f*color.g/max(color.r,0.01f));
    vec3 patinaCoord=p*3.6f;
    float blotch=fractal(patinaCoord,4);
    float chips=field(wood*vec3(38.6f,89.3f,3.13f));
    float edge=min(min(lengths.x,lengths.y),min(u-lengths.x,v-lengths.y));
    float rim=1.0f-smoothstep(0.001f,0.015f+footprint,abs(edge));
    float wear=blotch*0.69f+chips*0.258f+0.153f*rim+fiber.w*0.126f*micro+0.073f*sat(n.y);
    float chipped=smoothstep(0.711f,0.81f,wear)*detailWeight(footprint,17.5f);
    vec3 raw=mix(vec3(0.053f,0.021f,0.011f),vec3(0.38f,0.218f,0.104f),knot.w);
    float paint=varnish*(1.0f-chipped);
    float stain=smoothstep(0.495f,0.83f,blotch)*0.41f;
    color=mix(color,raw,chipped*varnish);
    color*=max(0.075f,(0.54f+0.44f*sweep+0.42f*knot.w+grain*(1.0f-0.42f*paint))*
        (1.0f-stain)*(1.0f-swirl*swirl*0.475f));
    vec3 tooth=vec3(0);
    if(varnish>0.03f) {
        // Water streaks follow gravity. The finer split in the paint
        // follows the fibre, including on curved railings and posts.
        vec4 rain=noiseGrad(p*vec3(10.8f,1.183f,10.8f)+blotch*0.56f);
        float streak=smoothstep(0.493f,0.867f,rain.w+0.13f*stain);
        float faded=fractal(p*1.3f,3)+0.12f*(stripes.w-0.5f)*macro+0.069f*n.y;
        color*=mix(vec3(1),mix(vec3(0.429f,0.471f,0.396f),vec3(0.927f,1.27f,1.17f),
                                  smoothstep(0.186f,0.786f,faded)),paint);
        color*=1.0f-0.263f*streak*paint;
        if(footprint<0.029f) {
            vec4 split=noiseGrad(vec3(x*5.3f+3.417f,grainY*49.4f,board));
            float opening=abs(split.w-0.48f+0.164f*(chips-0.5f));
            float fissure=1.0f-smoothstep(0.002f,0.068f+footprint*14.0f,opening);
            fissure*=smoothstep(0.61f,0.864f,blotch+0.241f*stripes.w);
            fissure*=detailWeight(footprint,34.0f)*paint;
            color*=1.0f-0.645f*fissure;
            tooth+=across*(fissure*split.y*0.233f);
            tooth+=vec3(rain)*vec3(0.032f,0.004f,0.032f)*paint;
            rough+=0.28f*fissure;
        }
        rough-=0.147f*paint+0.172f*paint*streak;
    }
    rough=clamp(rough+0.19f*(sweep-0.5f)+0.21f*(fiber.w-0.5f)*micro,0.183f,0.97f);
    vec3 fine=closeGrain(p,292.0f,footprint,color,0.413f);
    float relief=0.089f*cos(phase)*macro+0.135f*fiber.y*micro+0.064f*stripes.y*macro;
    n=perturbNormal(n,tooth+(across*relief+along*knot.x*0.027f+fine*0.057f)*(1.0f-0.409f*paint));
}

void mineral(uint type,vec3 p,float footprint,MUTABLE(vec3) color,MUTABLE(vec3) n,MUTABLE(float) rough) {
    bool snow=type==SNOW,ground=type==GROUND;
    vec3 q=p*(snow?0.059f:1.0f);
    float cover=field(q*0.947f);
    vec3 layerPos=q*vec3(2.32f,6.7f,2.41f);
    layerPos.y+=q.x*1.3f+q.z*0.61f;
    vec4 layer=noiseGrad(layerPos+cover*2.02f);
    float size=snow?footprint*0.059f:footprint;
    float mottle=fractal(q*3.3f+layer.w,4);
    vec4 chip=noiseGrad(q*17.5f+vec3(layer.w*1.13f));
    float seam=layer.w+0.33f*(chip.w-0.5f)-0.5f;
    float vein=1.0f-smoothstep(0.002f,0.023f+size*1.3f,abs(seam));
    float cracks=vein*(0.21f+0.61f*cover)*detailWeight(size,8.91f);
    float strata=0.82f+(mottle-0.4f)*0.91f+(layer.w-0.42f)*0.65f;
    float ice=snow?smoothstep(0.36f,0.85f,color.b):0.0f;
    float green=smoothstep(0.006f,0.091f,color.g-color.r*0.87f);
    float growth=(0.35f+0.65f*sat(n.y))*(green+0.13f);
    color*=mix(max(0.19f,strata*(1.0f-cracks)),0.93f+0.13f*cover,ice);
    if(!ground && !snow) {
        float calcite=smoothstep(0.635f,0.77f,mottle+0.18f*cover)*(1.0f-green);
        color=mix(color,vec3(0.36f,0.32f,0.257f),0.33f*calcite*vein);
        float moss=smoothstep(0.62f,0.88f,mottle+0.22f*n.y+0.151f*chip.w);
        moss*=sat(growth*2.3f);
        color=mix(color,mix(vec3(0.021f,0.045f,0.009f),vec3(0.19f,0.229f,0.044f),chip.w),moss);
    }
    vec3 bump=vec3(layer)*(0.105f+0.31f*sign(seam)*cracks)*detailWeight(size,5.2f)
             +vec3(chip)*(ground?0.18f:0.27f)*detailWeight(size,17.5f);
    if(size<0.03f) {
        vec4 mineral=noiseGrad(q*66.17f);
        float fine=detailWeight(size,66.17f);
        color*=1.0f+fine*(mineral.w-0.5f)*(0.85f-ice*0.52f);
        vec3 grains=closeGrain(q,216.1f,size,color,0.74f-ice*0.58f);
        bump+=vec3(mineral)*fine*0.19f+grains*0.145f;
    }
    rough=clamp(rough+0.18f*(mottle-0.52f)-0.12f*ice,0.25f,0.98f);
    n=perturbNormal(n,bump*(1.0f-0.67f*ice));
}

// Rotated coordinates keep weathering from aligning with axis-aligned
// masonry. For noise gradients the inverse rotation is the transpose.
mat3 mineralAxes() {
    return mat3(vec3(0.0f,0.8f,0.6f),vec3(-0.8f,0.36f,-0.48f),vec3(-0.6f,-0.48f,0.64f));
}
void weatheredMetal(vec3 p,float footprint,MUTABLE(vec3) color,MUTABLE(vec3) n,
                    MUTABLE(float) rough,MUTABLE(float) metal) {
    vec3 q=mineralAxes()*p;
    float patina=fractal(q*10.81f,4);
    vec4 pitting=noiseGrad(q*105.4f);
    float fine=detailWeight(footprint,95.0f);
    float oxidation=patina+0.31f*(pitting.w-0.43f)*fine+0.113f*n.y;
    float tarnish=smoothstep(0.43f,0.77f,oxidation);
    float oxide=smoothstep(0.686f,0.805f,oxidation);
    float copper=smoothstep(0.005f,0.115f,color.r-color.b);
    vec3 rust=mix(vec3(0.081f,0.032f,0.014f),vec3(0.033f,0.141f,0.117f),copper);
    color=mix(color*(1.03f-tarnish*0.49f),rust*(0.7f+pitting.w),oxide);
    rough=clamp(rough+0.184f*tarnish+0.12f*fine*(pitting.w-0.45f)+oxide*0.21f,0.15f,0.94f);
    metal*=1.0f-oxide*0.84f;
    vec3 grain=closeGrain(p,421.0f,footprint,color,0.41f);
    vec3 marks=vec3(pitting)*mineralAxes();
    n=perturbNormal(n,marks*(0.031f+0.092f*tarnish)*fine+grain*0.037f);
}
void cutStone(vec3 p,float footprint,MUTABLE(vec3) color,MUTABLE(vec3) n,MUTABLE(float) rough) {
    vec3 q=mineralAxes()*p;
    float weather=fractal(p*2.51f,5);
    vec4 chips=noiseGrad(q*21.06f);
    vec4 pits=noiseGrad(q*72.3f);
    float coarse=detailWeight(footprint,24.0f),medium=detailWeight(footprint,72.0f);
    float cavity=(1.0f-smoothstep(0.05f,0.31f,pits.w))*medium;
    float wet=field(p*vec3(7.5f,0.87f,8.71f)+chips.w*0.53f);
    float age=weather*0.74f+0.16f*wet+0.2f*chips.w+0.13f*(pits.w-0.4f)*medium;
    float lichen=smoothstep(0.55f,0.64f,age+0.061f*n.y);
    float growth=smoothstep(0.66f,0.75f,age+0.17f*n.y);
    vec3 crust=mix(vec3(0.235f,0.239f,0.167f),vec3(0.071f,0.09f,0.024f),growth);
    color=mix(color,crust*(0.5f+chips.w),lichen*0.81f);
    color*=0.54f+weather*0.85f+(chips.w-0.5f)*0.36f*coarse;
    color*=1.08f-0.22f*wet-0.52f*cavity+(pits.w-0.5f)*0.55f*medium;
    vec3 bump=vec3(chips)*0.107f*coarse+vec3(pits)*medium*(0.188f+0.172f*cavity);
    if(footprint<0.012f) {
        vec4 crystals=noiseGrad(q*217.74f);
        float scale=detailWeight(footprint,200.0f);
        float dark=1.0f-smoothstep(0.21f,0.46f,crystals.w);
        float bright=smoothstep(0.61f,0.81f,crystals.w);
        color*=1.0f+scale*(0.46f*bright-0.57f*dark)*(1.0f-growth);
        vec3 grit=closeGrain(q,473.f,footprint,color,0.73f);
        bump+=vec3(crystals)*0.23f*scale+0.181f*grit;
        rough-=scale*bright*0.28f;
    }
    n=perturbNormal(n,bump*mineralAxes());
    rough=clamp(rough+0.21f*(chips.w-0.63f)+cavity*0.16f,0.36f,1.0f);
}
void relief(uint type,vec3 p,vec2 uv,vec3 du,vec3 dv,float footprint,
            MUTABLE(vec3) color,MUTABLE(vec3) n,MUTABLE(float) rough,MUTABLE(float) metal) {
    if(type==BRONZE) weatheredMetal(p,footprint,color,n,rough,metal);
    if(type==GRANITE) cutStone(p,footprint,color,n,rough);
    if(type==MOSS) {
        float growth=fractal(p*9.7f,4);
        vec3 q=mineralAxes()*p;
        vec3 puff=closeGrain(q,84.f,footprint,color,0.85f);
        vec3 fuzz=closeGrain(q,296.f,footprint,color,1.01f);
        color*=vec3(0.24f+1.58f*growth,0.43f+1.24f*growth,0.31f+0.99f*growth);
        n=perturbNormal(n,(0.281f*puff+0.27f*fuzz)*mineralAxes());
    }
    if(type==BARK) livingBark(p,footprint,color,n,rough);
    if(type==WOOD) timber(p,uv,du,dv,footprint,color,n,rough);
    if(type==ROCK || type==SNOW || type==GROUND) mineral(type,p,footprint,color,n,rough);
    if(type==TILE) {
        vec4 glaze=noiseGrad(p*14.4f);
        float deposit=field(p*2.1f);
        color*=0.73f+0.35f*glaze.w+0.21f*deposit;
        rough=clamp(0.74f*rough+0.19f*(deposit-0.36f)+0.13f*(glaze.w-0.5f),0.14f,0.83f);
        n=perturbNormal(n,vec3(glaze)*0.073f*detailWeight(footprint,18.0f));
    }
    if((type==ROCK || type==GROUND || type==GRANITE || type==BRONZE || type==WOOD) &&
       frame.water.w>0.5f && p.y<frame.water.x+0.58f) {
        float film=field(p*6.4f);
        float wet=1.0f-smoothstep(0.015f,0.245f,p.y-frame.water.x+0.19f*(film-0.5f));
        float line=p.y-frame.water.x+0.128f*(film-0.5f);
        float moss=(1.0f-smoothstep(0.06f,0.371f,abs(line)))*smoothstep(0.32f,0.82f,film);
        if(type==BRONZE) {
            color=mix(color,vec3(0.023f,0.052f,0.035f),0.58f*moss);
            metal*=1.0f-0.59f*moss;
        }
        color*=1.0f-wet*0.47f;
        rough=mix(rough,0.11f+0.101f*film,wet);
    }
    color=clamp(color,vec3(0),vec3(1));
}


// Washi with a five-petal crest. The integral offset on U keeps the
// repeating texture address intact. Chochin start at 2, shoji at -5.
void lanternPaper(vec3 point,vec2 uv,float facing,float footprint,
                  MUTABLE(vec3) color,MUTABLE(vec3) glow) {
    float v=sat(uv.y);
    float warmth=0.66f+0.34f*sin(PI*v);
    float fibres=1.0f+(field(point*169.0f)-0.5f)*0.29f*detailWeight(footprint,154.0f);
    float border=1.0f;
    float ink=0.0f;
    if(uv.x<-3.9f) {
        float thickness=fractal(point*vec3(21.3f,37.8f,20.12f),4);
        float grain=field(point*vec3(96.0f,302.0f,95.0f));
        fibres*=1.0f+0.48f*(thickness-0.5f)*detailWeight(footprint,27.0f);
        fibres*=1.0f+0.34f*(grain-0.5f)*detailWeight(footprint,223.0f);
        warmth=1.0f;
        color*=vec3(0.78f,0.81f,0.86f);
    } else if(uv.x>=1.9f) {
        float ribs=abs(fract(v*20.0f+0.5f)-0.5f);
        float band=1.0f-smoothstep(0.017f,0.036f+footprint*6.3f,ribs);
        border=1.0f-band*0.69f*detailWeight(footprint,30.0f);
        float u=fract(3.0f*(uv.x-2.0f)+0.04f)-0.5f;
        vec2 q=vec2(u*4.26f,(v-0.51f)*5.44f);
        float r=length(q);
        float blur=0.013f+footprint*7.8f;
        ink=1.0f-smoothstep(0.019f,0.019f+blur,abs(r-0.88f));
        ink+=1.0f-smoothstep(0.052f,0.052f+blur,abs(r-1.03f));
        float petal=9.0f;
        for(int i=0;i<5;i++) {
            float angle=float(i)*(2.0f*PI/5.0f);
            vec2 d=vec2(sin(angle),cos(angle));
            vec2 p=vec2(dot(q,d)-0.465f,dot(q,vec2(-d.y,d.x)));
            petal=min(petal,length(p*vec2(0.755f,1.0f))-0.21f);
        }
        ink+=1.0f-smoothstep(-blur,blur,petal);
        ink+=1.0f-smoothstep(0.067f,0.067f+blur,r);
        ink=sat(ink)*detailWeight(footprint,12.1f);
        warmth=0.31f+0.86f*sin(PI*v);
    } else {
        vec2 d=uv-vec2(0.5f,0.47f);
        warmth=0.21f+1.32f/(1.0f+dot(d,d)*5.9f);
        fibres*=0.9f+0.22f*field(point*43.0f);
    }
    vec3 pigment=mix(vec3(1),vec3(0.37f,0.084f,0.031f),ink);
    float light=border*fibres*warmth*(0.61f+0.39f*facing);
    color*=border*fibres*pigment;
    glow*=light*vec3(1.0f,0.59f+0.41f*warmth,0.23f+0.77f*warmth)*pigment;
}
