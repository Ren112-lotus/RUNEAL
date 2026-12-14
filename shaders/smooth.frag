#version 460
// Smooth surfaces have the same BRDF, transmission and normal mapping,
// without the procedural relief code or its register pressure.
layout(early_fragment_tests) in;
#define RUNEAL_SMOOTH
#include "shade.glsl"
