#pragma once
#include <runeal/lighting.hpp>
#include <runeal/tracing.hpp>

namespace runeal::exr {
Panorama decode(std::span<const uint8_t> buffer);
void save(const std::filesystem::path& path,const Panorama& sky);
void save(const std::filesystem::path& path,const Film& film,std::span<const vec3> colour);
} // namespace runeal::exr

