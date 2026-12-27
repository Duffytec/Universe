#pragma once
#include "World.h"
namespace tide {
constexpr int columns = 2048, angles = 512;
std::vector<float> opticalTable();
std::vector<uint8_t> celestial(const Catalog& catalog, int side, int w, int h);
std::vector<uint8_t> waves(int w);
} // namespace tide
