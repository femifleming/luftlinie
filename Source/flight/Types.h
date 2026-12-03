// ICAO aircraft type designators (Doc 8643) with manufacturer dimensions. Seats are a typical two/three-class
// airline layout and vary by operator; 0 = not an airliner. Sources: manufacturers' airport-planning documents.
#pragma once
#include <cstring>
#include <string>

namespace ll
{
struct TypeInfo
{
    const char* icao;
    const char* name;
    float length, span;   // metres
    int seats;            // typical
    int engines;
    char wake;            // L M H J (ICAO wake turbulence category)
    char engine;          // J jet, T turboprop, P piston, H helicopter
};

inline const TypeInfo kTypes[] = {
    { "A19N", "Airbus A319neo",        33.84f, 35.80f, 140, 2, 'M', 'J' },
    { "A20N", "Airbus A320neo",        37.57f, 35.80f, 180, 2, 'M', 'J' },
    { "A21N", "Airbus A321neo",        44.51f, 35.80f, 220, 2, 'M', 'J' },
    { "A318", "Airbus A318",           31.44f, 34.10f, 107, 2, 'M', 'J' },
    { "A319", "Airbus A319",           33.84f, 34.10f, 140, 2, 'M', 'J' },
    { "A320", "Airbus A320",           37.57f, 34.10f, 180, 2, 'M', 'J' },
    { "A321", "Airbus A321",           44.51f, 34.10f, 200, 2, 'M', 'J' },
    { "A332", "Airbus A330-200",       58.82f, 60.30f, 247, 2, 'H', 'J' },
    { "A333", "Airbus A330-300",       63.66f, 60.30f, 277, 2, 'H', 'J' },
    { "A337", "Airbus BelugaXL",       63.10f, 60.30f,   0, 2, 'H', 'J' },
    { "A338", "Airbus A330-800",       58.82f, 64.00f, 257, 2, 'H', 'J' },
    { "A339", "Airbus A330-900",       63.66f, 64.00f, 287, 2, 'H', 'J' },
    { "A343", "Airbus A340-300",       63.69f, 60.30f, 277, 4, 'H', 'J' },
    { "A346", "Airbus A340-600",       75.36f, 63.45f, 326, 4, 'H', 'J' },
    { "A359", "Airbus A350-900",       66.80f, 64.75f, 315, 2, 'H', 'J' },
    { "A35K", "Airbus A350-1000",      73.79f, 64.75f, 369, 2, 'H', 'J' },
    { "A388", "Airbus A380-800",       72.72f, 79.75f, 525, 4, 'J', 'J' },
    { "A306", "Airbus A300-600",       54.08f, 44.84f,   0, 2, 'H', 'J' },
    { "A400", "Airbus A400M",          45.10f, 42.40f,   0, 4, 'H', 'T' },
    { "BCS1", "Airbus A220-100",       35.00f, 35.10f, 120, 2, 'M', 'J' },
    { "BCS3", "Airbus A220-300",       38.70f, 35.10f, 140, 2, 'M', 'J' },
    { "B712", "Boeing 717-200",        37.80f, 28.45f, 110, 2, 'M', 'J' },
    { "B733", "Boeing 737-300",        33.40f, 28.88f, 140, 2, 'M', 'J' },
    { "B734", "Boeing 737-400",        36.40f, 28.88f, 160, 2, 'M', 'J' },
    { "B735", "Boeing 737-500",        31.00f, 28.88f, 120, 2, 'M', 'J' },
    { "B736", "Boeing 737-600",        31.20f, 34.30f, 120, 2, 'M', 'J' },
    { "B737", "Boeing 737-700",        33.60f, 34.30f, 140, 2, 'M', 'J' },
    { "B738", "Boeing 737-800",        39.50f, 35.80f, 175, 2, 'M', 'J' },
    { "B739", "Boeing 737-900",        42.10f, 35.80f, 180, 2, 'M', 'J' },
    { "B37M", "Boeing 737 MAX 7",      35.56f, 35.92f, 150, 2, 'M', 'J' },
    { "B38M", "Boeing 737 MAX 8",      39.52f, 35.92f, 178, 2, 'M', 'J' },
    { "B39M", "Boeing 737 MAX 9",      42.16f, 35.92f, 193, 2, 'M', 'J' },
    { "B3XM", "Boeing 737 MAX 10",     43.80f, 35.92f, 204, 2, 'M', 'J' },
    { "B744", "Boeing 747-400",        70.66f, 64.44f, 416, 4, 'H', 'J' },
    { "B748", "Boeing 747-8",          76.30f, 68.40f, 410, 4, 'H', 'J' },
    { "B752", "Boeing 757-200",        47.32f, 38.05f, 200, 2, 'M', 'J' },
    { "B753", "Boeing 757-300",        54.47f, 38.05f, 243, 2, 'M', 'J' },
    { "B762", "Boeing 767-200",        48.51f, 47.57f, 214, 2, 'H', 'J' },
    { "B763", "Boeing 767-300",        54.94f, 47.57f, 261, 2, 'H', 'J' },
    { "B764", "Boeing 767-400",        61.37f, 51.92f, 296, 2, 'H', 'J' },
    { "B772", "Boeing 777-200",        63.73f, 60.93f, 314, 2, 'H', 'J' },
    { "B77L", "Boeing 777-200LR",      63.73f, 64.80f, 317, 2, 'H', 'J' },
    { "B773", "Boeing 777-300",        73.86f, 60.93f, 368, 2, 'H', 'J' },
    { "B77W", "Boeing 777-300ER",      73.86f, 64.80f, 396, 2, 'H', 'J' },
    { "B778", "Boeing 777-8",          70.86f, 71.75f, 384, 2, 'H', 'J' },
    { "B779", "Boeing 777-9",          76.72f, 71.75f, 426, 2, 'H', 'J' },
    { "B788", "Boeing 787-8",          56.72f, 60.12f, 248, 2, 'H', 'J' },
    { "B789", "Boeing 787-9",          62.81f, 60.12f, 296, 2, 'H', 'J' },
    { "B78X", "Boeing 787-10",         68.28f, 60.12f, 336, 2, 'H', 'J' },
    { "MD11", "McDonnell Douglas MD-11", 61.60f, 51.97f,  0, 3, 'H', 'J' },
    { "E170", "Embraer 170",           29.90f, 26.00f,  72, 2, 'M', 'J' },
    { "E175", "Embraer 175",           31.68f, 26.00f,  78, 2, 'M', 'J' },
    { "E190", "Embraer 190",           36.24f, 28.72f, 100, 2, 'M', 'J' },
    { "E195", "Embraer 195",           38.65f, 28.72f, 118, 2, 'M', 'J' },
    { "E290", "Embraer E190-E2",       36.25f, 33.72f, 106, 2, 'M', 'J' },
    { "E295", "Embraer E195-E2",       41.51f, 35.12f, 132, 2, 'M', 'J' },
    { "E35L", "Embraer Legacy 600",    26.33f, 21.17f,   0, 2, 'M', 'J' },
    { "E55P", "Embraer Phenom 300",    15.64f, 16.20f,   0, 2, 'L', 'J' },
    { "E50P", "Embraer Phenom 100",    12.82f, 12.30f,   0, 2, 'L', 'J' },
    { "CRJ2", "Bombardier CRJ200",     26.77f, 21.21f,  50, 2, 'M', 'J' },
    { "CRJ7", "Bombardier CRJ700",     32.51f, 23.24f,  70, 2, 'M', 'J' },
    { "CRJ9", "Bombardier CRJ900",     36.40f, 24.85f,  90, 2, 'M', 'J' },
    { "CRJX", "Bombardier CRJ1000",    39.13f, 26.18f, 100, 2, 'M', 'J' },
    { "AT43", "ATR 42-300",            22.67f, 24.57f,  48, 2, 'M', 'T' },
    { "AT45", "ATR 42-500",            22.67f, 24.57f,  48, 2, 'M', 'T' },
    { "AT72", "ATR 72-200",            27.17f, 27.05f,  70, 2, 'M', 'T' },
    { "AT75", "ATR 72-500",            27.17f, 27.05f,  70, 2, 'M', 'T' },
    { "AT76", "ATR 72-600",            27.17f, 27.05f,  72, 2, 'M', 'T' },
    { "DH8A", "De Havilland Dash 8-100", 22.25f, 25.91f, 37, 2, 'M', 'T' },
    { "DH8C", "De Havilland Dash 8-300", 25.68f, 27.43f, 50, 2, 'M', 'T' },
    { "DH8D", "De Havilland Dash 8-400", 32.81f, 28.42f, 78, 2, 'M', 'T' },
    { "SF34", "Saab 340",              19.73f, 21.44f,  34, 2, 'M', 'T' },
    { "JS41", "BAe Jetstream 41",      19.25f, 18.29f,  29, 2, 'M', 'T' },
    { "DHC6", "DHC-6 Twin Otter",      15.77f, 19.81f,  19, 2, 'L', 'T' },
    { "BN2P", "Britten-Norman Islander", 10.86f, 14.94f,  9, 2, 'L', 'P' },
    { "B350", "Beechcraft King Air 350", 14.22f, 17.65f,  0, 2, 'L', 'T' },
    { "BE20", "Beechcraft King Air 200", 13.36f, 16.61f,  0, 2, 'L', 'T' },
    { "PC12", "Pilatus PC-12",         14.40f, 16.28f,   0, 1, 'L', 'T' },
    { "PC24", "Pilatus PC-24",         16.85f, 17.00f,   0, 2, 'M', 'J' },
    { "C172", "Cessna 172 Skyhawk",     8.28f, 11.00f,   0, 1, 'L', 'P' },
    { "C152", "Cessna 152",             7.34f, 10.11f,   0, 1, 'L', 'P' },
    { "C182", "Cessna 182 Skylane",     8.84f, 10.97f,   0, 1, 'L', 'P' },
    { "C208", "Cessna 208 Caravan",    11.46f, 15.88f,   0, 1, 'L', 'T' },
    { "C25A", "Cessna Citation CJ2",   14.53f, 15.10f,   0, 2, 'L', 'J' },
    { "C25B", "Cessna Citation CJ3",   15.59f, 16.26f,   0, 2, 'L', 'J' },
    { "C56X", "Cessna Citation Excel", 15.79f, 16.98f,   0, 2, 'M', 'J' },
    { "C68A", "Cessna Citation Latitude", 18.97f, 22.05f, 0, 2, 'M', 'J' },
    { "C700", "Cessna Citation Longitude", 22.30f, 20.70f, 0, 2, 'M', 'J' },
    { "SR22", "Cirrus SR22",            7.92f, 11.68f,   0, 1, 'L', 'P' },
    { "SF50", "Cirrus Vision Jet",      9.42f, 11.79f,   0, 1, 'L', 'J' },
    { "PA28", "Piper PA-28 Cherokee",   7.25f, 10.67f,   0, 1, 'L', 'P' },
    { "P28A", "Piper PA-28 Cherokee",   7.25f, 10.67f,   0, 1, 'L', 'P' },
    { "DA40", "Diamond DA40",           8.06f, 11.94f,   0, 1, 'L', 'P' },
    { "DA42", "Diamond DA42",           8.56f, 13.55f,   0, 2, 'L', 'P' },
    { "GLF4", "Gulfstream IV",         26.92f, 23.72f,   0, 2, 'M', 'J' },
    { "GLF5", "Gulfstream V",          29.40f, 28.50f,   0, 2, 'M', 'J' },
    { "GLF6", "Gulfstream G650",       30.41f, 30.36f,   0, 2, 'M', 'J' },
    { "GL5T", "Bombardier Global 5000", 29.50f, 28.65f,  0, 2, 'M', 'J' },
    { "GLEX", "Bombardier Global Express", 30.30f, 28.65f, 0, 2, 'M', 'J' },
    { "GA7C", "Gulfstream G700",       33.48f, 31.39f,   0, 2, 'M', 'J' },
    { "CL35", "Bombardier Challenger 350", 20.92f, 21.00f, 0, 2, 'M', 'J' },
    { "CL60", "Bombardier Challenger 600", 20.85f, 19.61f, 0, 2, 'M', 'J' },
    { "F2TH", "Dassault Falcon 2000",  20.23f, 19.33f,   0, 2, 'M', 'J' },
    { "FA7X", "Dassault Falcon 7X",    23.38f, 26.21f,   0, 3, 'M', 'J' },
    { "FA8X", "Dassault Falcon 8X",    24.46f, 26.29f,   0, 3, 'M', 'J' },
    { "LJ45", "Learjet 45",            17.68f, 14.58f,   0, 2, 'M', 'J' },
    { "H25B", "Hawker 800",            15.60f, 15.66f,   0, 2, 'M', 'J' },
    { "C130", "Lockheed C-130 Hercules", 29.79f, 40.41f, 0, 4, 'H', 'T' },
    { "C17",  "Boeing C-17 Globemaster III", 53.04f, 51.74f, 0, 4, 'H', 'J' },
    { "K35R", "Boeing KC-135R",        41.53f, 39.88f,   0, 4, 'H', 'J' },
    { "A139", "Leonardo AW139",        16.66f, 13.80f,   0, 2, 'M', 'H' },
    { "A169", "Leonardo AW169",        14.65f, 12.12f,   0, 2, 'L', 'H' },
    { "EC35", "Airbus H135",           12.16f, 10.20f,   0, 2, 'L', 'H' },
    { "EC45", "Airbus H145",           13.64f, 11.00f,   0, 2, 'L', 'H' },
    { "EC30", "Airbus H130",           12.64f, 10.69f,   0, 1, 'L', 'H' },
    { "AS50", "Airbus AS350",          12.94f, 10.69f,   0, 1, 'L', 'H' },
    { "S92",  "Sikorsky S-92",         20.88f, 17.17f,   0, 2, 'M', 'H' },
    { "R44",  "Robinson R44",          11.66f, 10.06f,   0, 1, 'L', 'H' },
    { "B06",  "Bell 206",              11.82f, 10.16f,   0, 1, 'L', 'H' },
    { "C919", "COMAC C919",            38.90f, 35.80f, 158, 2, 'M', 'J' },
    { "SU95", "Sukhoi Superjet 100",   29.94f, 27.80f,  98, 2, 'M', 'J' },
    { "B463", "BAe 146-300 / Avro RJ100", 31.00f, 26.21f, 100, 4, 'M', 'J' },
    { "A124", "Antonov An-124",        68.96f, 73.30f,   0, 4, 'H', 'J' },
};

inline const TypeInfo* lookupType (const std::string& t)
{
    if (t.empty()) return nullptr;
    for (const auto& ti : kTypes)
        if (t == ti.icao) return &ti;
    return nullptr;
}

// ADS-B emitter category (DO-260B): A1 light < 7 t, A2 small < 34 t, A3 large < 136 t, A4 B757 (high vortex),
// A5 heavy, A6 high performance, A7 rotorcraft, B1 glider, B2 lighter-than-air, B4 ultralight, B6 UAV, C1/C2 surface
inline const char* categoryName (const std::string& c)
{
    if (c == "A1") return "light";     if (c == "A2") return "small";   if (c == "A3") return "large";
    if (c == "A4") return "B757";      if (c == "A5") return "heavy";   if (c == "A6") return "high perf";
    if (c == "A7") return "rotorcraft"; if (c == "B1") return "glider"; if (c == "B2") return "balloon";
    if (c == "B4") return "ultralight"; if (c == "B6") return "drone";  if (c == "C1") return "emergency veh";
    if (c == "C2") return "service veh";
    return "unknown";
}
inline int categoryIndex (const std::string& c)   // 0..7 for channel / voice mappings
{
    if (c == "A1") return 0; if (c == "A2") return 1; if (c == "A3") return 2; if (c == "A4") return 3;
    if (c == "A5") return 4; if (c == "A6") return 5; if (c == "A7") return 6;
    return 7;
}
}
