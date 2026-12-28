#pragma once
#include <filesystem>
namespace tide {
struct CoastalSample {
    double elevation = 0., strength = 0., water = 0., mapped = 0., detail = 0.;
};
void loadCoast(const std::filesystem::path&);
CoastalSample coastalSurvey(double x, double z);
double coastalGround(double x, double z, double mean, double local);
} // namespace tide
