#include "Geography.h"
#include "BinaryData.h"
#include <unordered_map>
#include <cstring>

namespace ll
{
static juce::MemoryBlock gunzip (const void* data, int size)
{
    juce::MemoryInputStream raw (data, (size_t) size, false);
    juce::GZIPDecompressorInputStream gz (&raw, false, juce::GZIPDecompressorInputStream::gzipFormat);
    juce::MemoryBlock out;
    gz.readIntoMemoryBlock (out);
    return out;
}

Geography::Geography()
{
    {
        const auto mb = gunzip (BinaryData::land_bin_gz, BinaryData::land_bin_gzSize);
        const auto* p = static_cast<const uint8_t*> (mb.getData());
        const auto* end = p + mb.getSize();
        auto u32 = [&] { uint32_t v = 0; for (int i = 0; i < 4 && p < end; ++i) v |= (uint32_t) (*p++) << (8 * i); return v; };
        auto var = [&] {
            uint64_t v = 0; int sh = 0;
            while (p < end) { const uint8_t b = *p++; v |= (uint64_t) (b & 0x7f) << sh; sh += 7; if (! (b & 0x80)) break; }
            return (int64_t) (v >> 1) ^ -(int64_t) (v & 1);
        };
        if (mb.getSize() > 12 && std::memcmp (p, "LFLN", 4) == 0)
        {
            p += 4; u32();
            const uint32_t n = u32();
            ringsV.reserve (n);
            for (uint32_t r = 0; r < n && p < end; ++r)
            {
                Ring ring;
                ring.lake = *p++ != 0;
                const uint32_t cnt = u32();
                int64_t x = (int32_t) u32(), y = (int32_t) u32();
                ring.lon.reserve (cnt); ring.lat.reserve (cnt);
                ring.lon.push_back ((float) (x * 1e-5)); ring.lat.push_back ((float) (y * 1e-5));
                for (uint32_t i = 1; i < cnt; ++i)
                {
                    x += var(); y += var();
                    ring.lon.push_back ((float) (x * 1e-5)); ring.lat.push_back ((float) (y * 1e-5));
                }
                ring.minLon = *std::min_element (ring.lon.begin(), ring.lon.end());
                ring.maxLon = *std::max_element (ring.lon.begin(), ring.lon.end());
                ring.minLat = *std::min_element (ring.lat.begin(), ring.lat.end());
                ring.maxLat = *std::max_element (ring.lat.begin(), ring.lat.end());
                ringsV.push_back (std::move (ring));
            }
        }
    }
    {
        const auto mb = gunzip (BinaryData::airports_tsv_gz, BinaryData::airports_tsv_gzSize);
        juce::StringArray lines;
        lines.addLines (mb.toString());
        airportsV.reserve ((size_t) lines.size());
        for (auto& l : lines)
        {
            juce::StringArray f;
            f.addTokens (l, "\t", "");
            if (f.size() < 9) continue;
            Airport a;
            a.icao = f[0].toStdString(); a.iata = f[1].toStdString();
            a.size = f[2].isNotEmpty() ? (char) f[2][0] : 'M';
            a.name = f[3].toStdString(); a.city = f[4].toStdString(); a.country = f[5].toStdString();
            a.lat = f[6].getDoubleValue(); a.lon = f[7].getDoubleValue(); a.elevFt = f[8].getDoubleValue();
            airportsV.push_back (std::move (a));
        }
    }
    {
        std::unordered_map<std::string, int> index;
        for (int i = 0; i < (int) airportsV.size(); ++i) index[airportsV[(size_t) i].icao] = i;
        const auto mb = gunzip (BinaryData::runways_tsv_gz, BinaryData::runways_tsv_gzSize);
        juce::StringArray lines;
        lines.addLines (mb.toString());
        for (auto& l : lines)
        {
            juce::StringArray f;
            f.addTokens (l, "\t", "");
            if (f.size() < 9) continue;
            auto it = index.find (f[0].toStdString());
            if (it == index.end()) continue;
            Runway r;
            r.airport = it->second; r.le = f[1].toStdString(); r.he = f[2].toStdString();
            r.laLe = f[3].getDoubleValue(); r.loLe = f[4].getDoubleValue();
            r.laHe = f[5].getDoubleValue(); r.loHe = f[6].getDoubleValue();
            r.lengthFt = f[7].getDoubleValue(); r.widthFt = f[8].getDoubleValue();
            runwaysV.push_back (std::move (r));
        }
    }
}

int Geography::findAirport (const std::string& code) const
{
    const auto c = juce::String (code).trim().toUpperCase().toStdString();
    if (c.empty()) return -1;
    for (int i = 0; i < (int) airportsV.size(); ++i)
        if (airportsV[(size_t) i].icao == c) return i;
    for (int i = 0; i < (int) airportsV.size(); ++i)
        if (airportsV[(size_t) i].iata == c) return i;
    return -1;
}

std::vector<int> Geography::search (const juce::String& text, int max) const
{
    std::vector<std::pair<int, int>> scored;   // (score, index)
    const auto q = text.trim().toLowerCase();
    if (q.isEmpty()) return {};
    for (int i = 0; i < (int) airportsV.size(); ++i)
    {
        const auto& a = airportsV[(size_t) i];
        int s = 0;
        const auto icao = juce::String (a.icao).toLowerCase(), iata = juce::String (a.iata).toLowerCase();
        const auto name = juce::String (a.name).toLowerCase(), city = juce::String (a.city).toLowerCase();
        if (icao == q || iata == q) s = 1000;
        else if (city.startsWith (q)) s = 500;
        else if (name.startsWith (q)) s = 400;
        else if (name.contains (q) || city.contains (q)) s = 200;
        if (s == 0) continue;
        s += a.size == 'L' ? 50 : (a.size == 'M' ? 20 : 0);
        scored.push_back ({ s, i });
    }
    std::stable_sort (scored.begin(), scored.end(), [] (auto& x, auto& y) { return x.first > y.first; });
    std::vector<int> out;
    for (auto& s : scored) { out.push_back (s.second); if ((int) out.size() >= max) break; }
    return out;
}

std::vector<int> Geography::airportsNear (double lat, double lon, double radiusM) const
{
    std::vector<std::pair<double, int>> v;
    const double dLat = radiusM / 111000.0;
    for (int i = 0; i < (int) airportsV.size(); ++i)
    {
        const auto& a = airportsV[(size_t) i];
        if (std::abs (a.lat - lat) > dLat) continue;
        const double d = geo::distance (lat, lon, a.lat, a.lon);
        if (d <= radiusM) v.push_back ({ d, i });
    }
    std::sort (v.begin(), v.end());
    std::vector<int> out;
    for (auto& p : v) out.push_back (p.second);
    return out;
}

std::vector<int> Geography::runwaysOf (int airport) const
{
    std::vector<int> out;
    for (int i = 0; i < (int) runwaysV.size(); ++i)
        if (runwaysV[(size_t) i].airport == airport) out.push_back (i);
    return out;
}
}
