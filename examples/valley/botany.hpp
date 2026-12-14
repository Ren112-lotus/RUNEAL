#pragma once
#include "valley.hpp"

namespace valley::flora {
// Terminal shoots are authored in local +Y. Each woody stalk, bud and
// flower is an indexed mesh, shared by many whorls with different poses.
struct Shoot {
    Model stem,crown;
};
struct FoliageKit {
    std::vector<Shoot> sprays;
    bool evergreen;
    FoliageKit(World& world,bool evergreen);
    void cluster(std::vector<Instance>& list,vec3 joint,Random& random) const;
};
void forest(World& world);
void waterGarden(World& world);
// A settled cherry petal. The normal is the supporting surface normal.
void fallen(Geometry& g,vec3 center,vec3 normal,float yaw,float length,vec3 tint);

struct BlossomKit {
    std::vector<Shoot> sprays;
    explicit BlossomKit(World& world);
    void cluster(std::vector<Instance>& out,vec3 joint,Random& random,bool large) const;
};

} // namespace valley::flora

