// Inverse FFT maps store dH/dx, dH/dz, elevation and the Laplacian.
// Fade higher frequencies at the actual ray footprint, including grazing
// angles. Low frequencies remain stable as the camera changes resolution.
vec4 spectralBand(vec2 p,uint band,float period,float footprint) {
    float lod=log2(max(1.0f,footprint*(512.0f/period)));
    return sampleBand(p/period+vec2(0.5f/512.0f),band,lod);
}
vec3 lakeWaves(vec2 p,float strength,float footprint) {
    vec3 a=vec3(spectralBand(p,0u,47.04f,footprint));
    vec3 b=vec3(spectralBand(p,1u,6.72f,footprint));
    vec3 c=vec3(spectralBand(p,2u,0.96f,footprint));
    float time=waveClock();
    float breeze=field(vec3(p*0.088f+vec2(time*0.032f,-time*0.069f),time*0.09f));
    float modulation=0.17f+0.98f*smoothstep(0.17f,0.81f,breeze);
    return strength*(0.76f*a+modulation*(b+0.86f*c));
}
