#pragma once
#include "Basis.h"

namespace tide {
// Radians, positive east and north. The local terrain plane uses an
// azimuthal equidistant projection centred on the starting harbour.
struct Geo {
    double lon, lat;
    V normal() const { return {cos(lon) * cos(lat), sin(lat), sin(lon) * cos(lat)}; }
};
constexpr double sphereM = 6371008.8;
constexpr Geo harbour{122. * pi / 180., 31. * pi / 180.};
constexpr Geo valleyGeo{100.18 * pi / 180., 27.26 * pi / 180.};
Geo geography(V local);
V groundPoint(Geo place);
V valleyOrigin();
double valleyDatum();
double gridNorth(V local);
double flightDistance(Geo a, Geo b);
enum class GroundData { Terrain, Streets, CourtSurvey, Full, RuralSurvey, ParkSurvey };
void loadRelief(const std::filesystem::path& directory, GroundData data = GroundData::Full);
double relief(Geo place);
// Immutable after loadRelief, row 0 is the northernmost latitude.
const unsigned char* elevationData(int& width, int& height);
// MODIS IGBP class at the nearest 2024 GIBS sample. 0 water, 18 unavailable.
int landClass(Geo place);
// Beck et al. (2023), 1991-2020 GeoTIFF legend. Zero is unclassified.
// For development on an island, allow a nearby land cell if requested.
int climateClass(Geo place, bool coast = false);
struct Region {
    double mean, roughness, snow, dryness;
    double forest = .47, crops = .42, urban = .0, conifer = .49, east = .0, south = .0;
    // Preserve the original terrain and road cuts. Only shade and ground cover change.
    double soil = .0;
    double surfaceDryness() const { return std::max(dryness, soil); }
};
Region regionAt(double x, double z);
double frontier(double x, double z);
} // namespace tide
