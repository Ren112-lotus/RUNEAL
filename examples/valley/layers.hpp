#pragma once
#include "valley.hpp"
#include "workers.hpp"

namespace valley {

// Each layer holds three orthogonal projections of the same piece of
// geometry. The vertex stage selects a projection for the eye or the sun.
struct AtlasPlan {
    unsigned edge,slices;
    float cutoff;
};
struct LayerAtlas {
    Image colour,normals;
    std::vector<Mesh> proxies;
    Material material;
};
LayerAtlas makeAtlas(const Scene& scene,std::span<const Model> models,AtlasPlan plan);
void trimLayers(const Scene& scene,std::span<const Model> models,AtlasPlan plan,LayerAtlas& atlas);
void bakeLayers(const Scene& scene,std::span<const Model> models,AtlasPlan plan,LayerAtlas& output,
                runeal::detail::Workers& workers);

} // namespace valley
