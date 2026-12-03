// The bundled world: Natural Earth 1:10m land + lakes (public domain), OurAirports airports + runways (public domain).
#pragma once
#include <juce_core/juce_core.h>
#include "Geo.h"
#include <string>
#include <vector>

namespace ll
{
struct Ring
{
    std::vector<float> lon, lat;   // degrees
    float minLon = 0, maxLon = 0, minLat = 0, maxLat = 0;
    bool lake = false;
};

struct Airport
{
    std::string icao, iata, name, city, country;
    char size = 'M';               // L large, M medium, S small with scheduled service
    double lat = 0, lon = 0, elevFt = 0;
};

struct Runway
{
    int airport = -1;
    std::string le, he;            // runway designators at each end ("09L", "27R")
    double laLe = 0, loLe = 0, laHe = 0, loHe = 0, lengthFt = 0, widthFt = 0;
    double headingLe() const { return geo::bearing (laLe, loLe, laHe, loHe); }
};

class Geography
{
public:
    Geography();   // decodes the bundled data (about 40 ms)

    const std::vector<Ring>& rings() const { return ringsV; }
    const std::vector<Airport>& airports() const { return airportsV; }
    const std::vector<Runway>& runways() const { return runwaysV; }

    int findAirport (const std::string& code) const;                 // ICAO or IATA, case-insensitive
    std::vector<int> search (const juce::String& text, int max) const; // by code, name or city
    std::vector<int> airportsNear (double lat, double lon, double radiusM) const;
    std::vector<int> runwaysOf (int airport) const;

private:
    std::vector<Ring> ringsV;
    std::vector<Airport> airportsV;
    std::vector<Runway> runwaysV;
};
}
