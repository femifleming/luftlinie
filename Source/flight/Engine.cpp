#include "Engine.h"
#include <random>

namespace ll
{
double Sky::now() const { return juce::Time::currentTimeMillis() / 1000.0 + clockOffset; }

juce::File appDataDir()
{
    const auto env = juce::SystemStats::getEnvironmentVariable ("LUFTLINIE_DIR", {});
    juce::File d = env.isNotEmpty() ? juce::File (env)
                                    : juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
#if JUCE_MAC
                                          .getChildFile ("Application Support")
#endif
                                          .getChildFile ("Luftlinie");
    d.createDirectory();
    return d;
}

juce::SharedResourcePointer<Geography>& geography()
{
    static juce::SharedResourcePointer<Geography> g;
    return g;
}

// ---------------------------------------------------------------------------------------------------- parsers
static double num (const juce::var& v)
{
    if (v.isDouble() || v.isInt() || v.isInt64()) return (double) v;
    return kNaN;
}
static std::string str (const juce::var& v) { return v.isString() ? v.toString().trim().toStdString() : std::string(); }

Batch parseReadsb (const juce::String& json, Source src, double localNow)
{
    Batch b; b.source = src;
    const auto root = juce::JSON::parse (json);
    if (! root.isObject()) { b.error = "not JSON"; return b; }
    double now = num (root["now"]);
    if (has (now) && now > 1e11) now /= 1000.0;   // adsb.lol sends milliseconds, readsb / adsb.fi seconds
    if (! has (now)) now = localNow;
    b.t = now;
    auto list = root["ac"];
    if (! list.isArray()) list = root["aircraft"];
    if (! list.isArray()) { b.error = root["msg"].toString().toStdString(); if (b.error.empty()) b.error = "no aircraft list"; return b; }
    for (const auto& a : *list.getArray())
    {
        Report r; r.source = src;
        const auto hex = a["hex"].toString();
        r.icao = (uint32_t) hex.trimCharactersAtStart ("~").getHexValue32() | (hex.startsWith ("~") ? 0x1000000u : 0u);
        r.lat = num (a["lat"]); r.lon = num (a["lon"]);
        if (! has (r.lat) || ! has (r.lon)) continue;   // position-less (Mode S only): nothing to place
        r.callsign = str (a["flight"]);
        if (r.callsign.find ('@') != std::string::npos) r.callsign.clear();   // readsb: "@@@@@@@@" = no callsign
        r.reg = str (a["r"]); r.type = str (a["t"]); r.desc = str (a["desc"]);
        r.category = str (a["category"]); r.squawk = str (a["squawk"]); r.emergency = str (a["emergency"]);
        r.operatorCode = str (a["ownOp"]);
        const auto ab = a["alt_baro"];
        if (ab.isString() && ab.toString() == "ground") r.onGround = true; else r.altBaro = num (ab);
        r.altGeom = num (a["alt_geom"]);
        r.gs = num (a["gs"]); r.track = num (a["track"]); r.trackRate = num (a["track_rate"]); r.roll = num (a["roll"]);
        r.baroRate = num (a["baro_rate"]); r.geomRate = num (a["geom_rate"]);
        r.ias = num (a["ias"]); r.tas = num (a["tas"]); r.mach = num (a["mach"]);
        r.heading = num (a["true_heading"]); if (! has (r.heading)) r.heading = num (a["mag_heading"]);
        r.navAlt = num (a["nav_altitude_mcp"]); if (! has (r.navAlt)) r.navAlt = num (a["nav_altitude_fms"]);
        r.navHeading = num (a["nav_heading"]);
        r.windDir = num (a["wd"]); r.windSpeed = num (a["ws"]); r.oat = num (a["oat"]);
        r.rssi = num (a["rssi"]);
        r.nacP = a.hasProperty ("nac_p") ? (int) a["nac_p"] : -1;
        r.nacV = a.hasProperty ("nac_v") ? (int) a["nac_v"] : -1;
        r.nic = a.hasProperty ("nic") ? (int) a["nic"] : -1;
        r.messages = (uint32_t) (juce::int64) a["messages"];
        if (auto* m = a["mlat"].getArray()) r.mlat = m->contains ("lat");
        if (! has (r.track) && has (r.heading)) r.track = r.heading;
        const double seenPos = has (num (a["seen_pos"])) ? num (a["seen_pos"]) : (has (num (a["seen"])) ? num (a["seen"]) : 0);
        r.t = now - seenPos;
        b.reports.push_back (std::move (r));
    }
    return b;
}

Batch parseOpenSky (const juce::String& json, double localNow)
{
    Batch b; b.source = Source::OpenSky;
    const auto root = juce::JSON::parse (json);
    if (! root.isObject()) { b.error = json.substring (0, 80).toStdString(); if (b.error.empty()) b.error = "not JSON"; return b; }
    b.t = has (num (root["time"])) ? num (root["time"]) : localNow;
    auto* st = root["states"].getArray();
    if (st == nullptr) return b;   // "states": null = empty sky
    for (const auto& s : *st)
    {
        auto* f = s.getArray();
        if (f == nullptr || f->size() < 17) continue;
        Report r; r.source = Source::OpenSky;
        r.icao = (uint32_t) (*f)[0].toString().getHexValue32();
        r.callsign = (*f)[1].toString().trim().toStdString();
        r.lon = num ((*f)[5]); r.lat = num ((*f)[6]);
        if (! has (r.lat) || ! has (r.lon)) continue;
        const double baro = num ((*f)[7]);
        r.onGround = (bool) (*f)[8];
        if (has (baro)) r.altBaro = baro / geo::kFt;
        const double v = num ((*f)[9]); if (has (v)) r.gs = v / geo::kKt;
        r.track = num ((*f)[10]);
        const double vr = num ((*f)[11]); if (has (vr)) r.baroRate = vr / geo::kFpm;
        const double ga = num ((*f)[13]); if (has (ga)) r.altGeom = ga / geo::kFt;
        r.squawk = (*f)[14].isString() ? (*f)[14].toString().toStdString() : "";
        r.mlat = (int) (*f)[16] == 2;
        if (f->size() > 17)
        {
            static const char* cats[] = { "", "", "A1", "A2", "A3", "A4", "A5", "A6", "A7", "B1", "B2", "B3", "B4", "B6", "B7", "C1", "C2", "C3" };
            const int c = (int) (*f)[17];
            if (c >= 0 && c < 18) r.category = cats[c];
        }
        const double tp = num ((*f)[3]);
        r.t = has (tp) ? tp : b.t;
        b.reports.push_back (std::move (r));
    }
    return b;
}

bool parseSbsLine (const juce::String& line, std::map<uint32_t, Report>& state, double localNow)
{
    juce::StringArray f;
    f.addTokens (line.trim(), ",", "");
    if (f.size() < 11 || f[0] != "MSG") return false;
    const uint32_t icao = (uint32_t) f[4].getHexValue32();
    if (icao == 0) return false;
    auto& r = state[icao];
    r.icao = icao; r.source = Source::Sbs;
    auto d = [&] (int i) { return (i < f.size() && f[i].isNotEmpty()) ? f[i].getDoubleValue() : kNaN; };
    if (f.size() > 10 && f[10].trim().isNotEmpty()) r.callsign = f[10].trim().toStdString();
    if (has (d (11))) r.altBaro = d (11);
    if (has (d (12))) r.gs = d (12);
    if (has (d (13))) r.track = d (13);
    if (has (d (14)) && has (d (15))) { r.lat = d (14); r.lon = d (15); r.t = localNow; }
    if (has (d (16))) r.baroRate = d (16);
    if (f.size() > 17 && f[17].isNotEmpty()) r.squawk = f[17].toStdString();
    if (f.size() > 21 && f[21].isNotEmpty()) r.onGround = f[21] == "-1" || f[21] == "1";
    return true;
}

// ---------------------------------------------------------------------------------------------------- simulator
void Simulator::reset (const EngineSettings& s, const Geography& g)
{
    enu.set ({ s.lat, s.lon, s.elevFt * geo::kFt });
    elev = s.elevFt;
    rng.seed (s.simSeed);
    rwyHdg = 270;
    const int ap = g.findAirport (s.refCode);
    if (ap >= 0)
        for (int ri : g.runwaysOf (ap)) { rwyHdg = geo::wrap360 (g.runways()[(size_t) ri].headingLe() + 180); break; }
    sims.assign ((size_t) std::max (1, s.simCount), {});
    t = 0;
    for (size_t i = 0; i < sims.size(); ++i)
    {
        sims[i].r.icao = 0xf00000u + (uint32_t) i * 37u;
        spawn (sims[i], (int) (i % 4), 0);
        // spread them along their paths
        sims[i].stageT = -std::uniform_real_distribution<double> (0, 600) (rng);
    }
}

void Simulator::spawn (Sim& s, int kind, double now)
{
    std::uniform_real_distribution<double> U (0, 1);
    static const char* ops[] = { "SIM", "TST", "LFT", "DMO" };
    static const char* types[] = { "A320", "B738", "A35K", "B77W", "A20N", "E190", "B789", "AT76", "A388", "DH8D" };
    s.kind = kind; s.stage = 0; s.stageT = now;
    s.r.onGround = false;
    s.r.callsign = std::string (ops[kind]) + std::to_string (100 + (int) (U (rng) * 899));
    s.r.type = types[(int) (U (rng) * 10) % 10];
    s.r.category = (s.r.type == "A35K" || s.r.type == "B77W" || s.r.type == "A388" || s.r.type == "B789") ? "A5" : "A3";
    s.r.squawk = std::to_string ((int) (U (rng) * 7) + 1) + std::to_string ((int) (U (rng) * 8)) + std::to_string ((int) (U (rng) * 8)) + std::to_string ((int) (U (rng) * 8));
    s.r.source = Source::Synthetic;
    s.r.nacP = 9; s.r.nacV = 2;
    const double R = 70000;
    if (kind == 0)   // arrival: from far out toward the final approach fix
    {
        const double a = geo::rad (rwyHdg + 180 + (U (rng) - 0.5) * 120);
        s.x = R * std::sin (a); s.y = R * std::cos (a); s.z = (9000 + U (rng) * 6000) * geo::kFt;
        s.spd = 140; s.hdg = geo::wrap360 (geo::deg (a) + 180); s.vz = 0; s.targetAlt = 3000 * geo::kFt;
    }
    else if (kind == 1)   // departure: rolling from the runway threshold
    {
        const double back = geo::rad (rwyHdg + 180);
        s.x = 1700 * std::sin (back); s.y = 1700 * std::cos (back); s.z = elev * geo::kFt;
        s.spd = 0; s.hdg = rwyHdg; s.vz = 0; s.targetAlt = (24000 + U (rng) * 12000) * geo::kFt;
        s.r.onGround = true;
    }
    else if (kind == 2)   // overflight
    {
        const double a = U (rng) * 2 * geo::kPi;
        s.x = R * std::sin (a); s.y = R * std::cos (a); s.z = (31000 + 2000 * std::floor (U (rng) * 5)) * geo::kFt;
        s.spd = 235; s.hdg = geo::wrap360 (geo::deg (a) + 180 + (U (rng) - 0.5) * 60); s.vz = 0; s.targetAlt = s.z;
    }
    else   // holding at a stack 25 km out
    {
        const double a = geo::rad (rwyHdg + 180 + (U (rng) > 0.5 ? 50 : -50));
        s.x = 25000 * std::sin (a); s.y = 25000 * std::cos (a); s.z = (8000 + 1000 * std::floor (U (rng) * 6)) * geo::kFt;
        s.spd = 115; s.hdg = U (rng) * 360; s.vz = 0; s.targetAlt = s.z;
    }
    s.turn = 0;
}

Batch Simulator::step (double now)
{
    Batch b; b.source = Source::Synthetic; b.t = now;
    const double dt = t > 0 ? std::clamp (now - t, 0.0, 10.0) : 0.0;
    t = now;
    std::uniform_real_distribution<double> U (0, 1);
    std::normal_distribution<double> N (0, 1);
    const double rr = geo::rad (rwyHdg);
    const double thrX = -1700 * std::sin (rr), thrY = -1700 * std::cos (rr);   // landing threshold
    for (auto& s : sims)
    {
        if (now - s.stageT < 0) { s.stageT -= dt; }
        double tgtHdg = s.hdg;
        switch (s.kind)
        {
            case 0:
            {
                // fly to a point 18 km out on the extended centreline, then follow it down a 3 degree glideslope
                const double fx = thrX - 18000 * std::sin (rr), fy = thrY - 18000 * std::cos (rr);
                if (s.stage == 0)
                {
                    tgtHdg = geo::wrap360 (geo::deg (std::atan2 (fx - s.x, fy - s.y)));
                    s.vz = std::clamp ((s.targetAlt - s.z) / 120.0, -9.0, 0.0);
                    s.spd += std::clamp (110 - s.spd, -0.6, 0.6) * dt;
                    if (std::hypot (fx - s.x, fy - s.y) < 4000) s.stage = 1;   // capture (a rate-one turn is ~2 km wide)
                }
                else if (s.stage == 1)
                {
                    const double along = (s.x - thrX) * std::sin (rr) + (s.y - thrY) * std::cos (rr);   // negative before threshold
                    const double cross = (s.x - thrX) * std::cos (rr) - (s.y - thrY) * std::sin (rr);
                    tgtHdg = geo::wrap360 (rwyHdg - std::clamp (cross / 60.0, -25.0, 25.0));   // steer back onto the centreline
                    const double gsAlt = elev * geo::kFt + std::max (0.0, -along) * std::tan (geo::rad (3.0)) + 15 + std::min (600.0, std::abs (cross) * 0.3);
                    s.vz = std::clamp ((gsAlt - s.z) / 6.0, -8.0, 2.0);
                    s.spd += std::clamp (72 - s.spd, -0.5, 0.5) * dt;
                    if (along > 0 && s.z <= elev * geo::kFt + 20) { s.stage = 2; s.r.onGround = true; s.z = elev * geo::kFt; s.vz = 0; }
                }
                else
                {
                    tgtHdg = rwyHdg;
                    s.spd = std::max (8.0, s.spd - 2.5 * dt);
                    if (s.spd <= 8.0 && ++s.stage > 40) spawn (s, 0, now);
                }
                break;
            }
            case 1:
            {
                if (s.stage == 0)
                {
                    s.spd += 2.2 * dt;
                    if (s.spd > 80) { s.stage = 1; s.r.onGround = false; }
                }
                else
                {
                    s.spd += std::clamp (230 - s.spd, -1.0, 1.0) * dt * 0.5;
                    s.vz = s.z < s.targetAlt ? 12.0 : 0.0;
                    if (s.z > 4000 * geo::kFt && s.stage == 1) { s.stage = 2; s.turn = (U (rng) - 0.5) * 160; }
                    tgtHdg = geo::wrap360 (rwyHdg + (s.stage == 2 ? s.turn : 0));
                }
                break;
            }
            case 2: break;
            case 3:
            {
                // racetrack: one minute legs, rate-one turns (3 deg/s)
                const double phase = std::fmod (now - s.stageT, 240.0);
                tgtHdg = phase < 60 ? s.hdg : (phase < 120 ? s.hdg + 3 * dt * 10 : (phase < 180 ? s.hdg : s.hdg + 3 * dt * 10));
                if (now - s.stageT > 900) { spawn (s, 0, now); s.z = s.targetAlt; }
                break;
            }
        }
        const double dh = std::clamp (geo::wrap180 (tgtHdg - s.hdg), -3.0 * dt, 3.0 * dt);
        s.hdg = geo::wrap360 (s.hdg + dh);
        const double h = geo::rad (s.hdg);
        s.x += s.spd * std::sin (h) * dt; s.y += s.spd * std::cos (h) * dt; s.z += s.vz * dt;
        if (std::hypot (s.x, s.y) > 95000) spawn (s, s.kind, now);
        // report with ADS-B-like noise and quantisation
        const auto lla = enu.inv ({ s.x + N (rng) * 8, s.y + N (rng) * 8, s.z });
        s.r.lat = lla.lat; s.r.lon = lla.lon;
        s.r.altBaro = s.r.onGround ? kNaN : std::round (s.z / geo::kFt / 25.0) * 25.0;
        s.r.gs = std::round (s.spd / geo::kKt * 10) / 10;
        s.r.track = s.hdg;
        s.r.trackRate = dt > 0 ? dh / dt : 0;
        s.r.baroRate = std::round (s.vz / geo::kFpm / 64.0) * 64.0;
        s.r.t = now - U (rng) * 0.8;
        s.r.rssi = -10 - std::hypot (s.x, s.y) / 4000.0;
        b.reports.push_back (s.r);
    }
    return b;
}

// ---------------------------------------------------------------------------------------------------- routes
RouteService::RouteService() : juce::Thread ("Luftlinie routes") { startThread (juce::Thread::Priority::low); }
RouteService::~RouteService() { signalThreadShouldExit(); web.close(); stopThread (4000); }

void RouteService::want (const std::string& cs, bool airborne)
{
    // airline flights only (letters then a number: "BAW72J"); ground vehicles ("TWR", "AOPS") and registrations never have a route
    if (cs.size() < 4 || ! enabled || ! std::isdigit ((unsigned char) cs[3]) || ! std::isalpha ((unsigned char) cs[0])) return;
    std::lock_guard<std::mutex> l (m);
    auto it = cache.find (cs);
    const double now = juce::Time::currentTimeMillis() / 1000.0;
    if (it != cache.end() && now - it->second.second < (it->second.first == "?" ? 60 : 1800)) return;
    if (std::find (queue.begin(), queue.end(), cs) != queue.end()) return;
    if (queue.size() > 200) queue.pop_back();
    cache[cs] = { "?", now };
    if (airborne) queue.push_front (cs); else queue.push_back (cs);   // what is flying first: parked aircraft can wait
}

std::string RouteService::get (const std::string& cs)
{
    std::lock_guard<std::mutex> l (m);
    auto it = cache.find (cs);
    return it == cache.end() ? std::string() : it->second.first;
}

juce::String WebGet::get (const juce::String& url, int& code, int timeoutMs)
{
    code = 0;
    juce::WebInputStream in (juce::URL (url), false);
    in.withExtraHeaders ("User-Agent: Luftlinie/1.0\r\nAccept: application/json, text/plain").withConnectionTimeout (timeoutMs);
    {
        std::lock_guard<std::mutex> l (m);
        if (closed) return {};
        running = &in;
    }
    juce::String body;
    if (in.connect (nullptr) && ! in.isError()) { code = in.getStatusCode(); body = in.readEntireStreamAsString(); }
    std::lock_guard<std::mutex> l (m);
    running = nullptr;
    return body;
}
void WebGet::cancel() { std::lock_guard<std::mutex> l (m); if (running != nullptr) running->cancel(); }
void WebGet::close()  { std::lock_guard<std::mutex> l (m); closed = true; if (running != nullptr) running->cancel(); }

void RouteService::run()
{
    while (! threadShouldExit())
    {
        std::string cs;
        {
            std::lock_guard<std::mutex> l (m);
            if (! queue.empty()) { cs = queue.front(); queue.pop_front(); }
        }
        if (cs.empty() || ! enabled) { wait (500); continue; }
        int code = 0;
        const auto body = web.get ("https://hexdb.io/callsign-route?callsign=" + juce::URL::addEscapeChars (cs, true), code, 6000).trim();
        if (threadShouldExit()) return;
        std::string route;
        // expected "EGLL-RJTT" (sometimes with stops "EGLL-OMDB-YSSY"); anything else = unknown
        if (code == 200 && body.length() >= 9 && body.length() < 40 && body.containsOnly ("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-"))
            route = body.toStdString();
        {
            std::lock_guard<std::mutex> l (m);
            cache[cs] = { route, juce::Time::currentTimeMillis() / 1000.0 };
            if (cache.size() > 5000) cache.clear();
        }
        wait (1500);
    }
}

// ---------------------------------------------------------------------------------------------------- engine
Engine::Engine() : juce::Thread ("Luftlinie flight")
{
    auto s = std::make_shared<Sky>();
    s->ref = { cfg.lat, cfg.lon, cfg.elevFt * geo::kFt };
    s->refName = cfg.refName; s->refCode = cfg.refCode;
    s->status = "starting";
    current = s;
    enu.set (s->ref);
}

Engine::~Engine() { stop(); }

void Engine::start() { if (! isThreadRunning()) startThread (juce::Thread::Priority::normal); }
void Engine::stop()
{
    signalThreadShouldExit(); web.close(); wake.signal(); stopThread (8000);
    std::lock_guard<std::mutex> l (settingsLock);
    if (cfg.learn) saveModel (cfg);
    recordOut.reset();
}

void Engine::configure (const EngineSettings& s)
{
    bool elsewhere = false;   // the running request, if any, asks for something no longer wanted
    {
        std::lock_guard<std::mutex> l (settingsLock);
        elsewhere = s.source != cfg.source || ! juce::exactlyEqual (s.lat, cfg.lat) || ! juce::exactlyEqual (s.lon, cfg.lon)
                 || ! juce::exactlyEqual (s.radiusKm, cfg.radiusKm) || s.localUrl != cfg.localUrl;
        cfg = s;
        cfgChanged = true;
    }
    if (elsewhere) web.cancel();
    wake.signal();
}
EngineSettings Engine::settings() const { std::lock_guard<std::mutex> l (settingsLock); return cfg; }

SkyPtr Engine::sky() const
{
    const juce::SpinLock::ScopedLockType l (skyLock);
    return current;
}

void Engine::resetLearning()
{
    std::lock_guard<std::mutex> l (settingsLock);
    fleet = Fleet();
    tracker.model = PhaseModel();
    appDataDir().getChildFile ("models").getChildFile (cfg.refCode + ".llm").deleteFile();
}

juce::File Engine::recordingsDir() const { auto d = appDataDir().getChildFile ("recordings"); d.createDirectory(); return d; }

Batch Engine::fetch (const EngineSettings& s, double localNow)
{
    const double nm = std::clamp (s.radiusKm * 1000.0 / geo::kNm, 1.0, 250.0);
    auto netFetch = [&] (Source src) -> Batch {
        juce::String u;
        switch (src)
        {
            case Source::AdsbLol: u = "https://api.adsb.lol/v2/point/" + juce::String (s.lat, 4) + "/" + juce::String (s.lon, 4) + "/" + juce::String (juce::roundToInt (nm)); break;
            case Source::AdsbFi:  u = "https://opendata.adsb.fi/api/v2/lat/" + juce::String (s.lat, 4) + "/lon/" + juce::String (s.lon, 4) + "/dist/" + juce::String (juce::roundToInt (nm)); break;
            case Source::OpenSky:
            {
                const double dLat = s.radiusKm / 111.0, dLon = s.radiusKm / (111.0 * std::max (0.1, std::cos (geo::rad (s.lat))));
                u = "https://opensky-network.org/api/states/all?extended=1&lamin=" + juce::String (s.lat - dLat, 4) + "&lomin=" + juce::String (s.lon - dLon, 4)
                  + "&lamax=" + juce::String (s.lat + dLat, 4) + "&lomax=" + juce::String (s.lon + dLon, 4);
                break;
            }
            case Source::LocalReadsb: u = s.localUrl; break;
            default: break;
        }
        int code = 0, ms = 0;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        const auto body = web.get (u, code, 9000);
        ms = (int) (juce::Time::getMillisecondCounterHiRes() - t0);
        Batch b;
        if (code != 200 || body.isEmpty())
        {
            b.source = src; b.error = code == 429 ? "rate limited (429)" : (code == 0 ? "no connection" : "HTTP " + std::to_string (code));
        }
        else
        {
            b = src == Source::OpenSky ? parseOpenSky (body, localNow) : parseReadsb (body, src, localNow);
            if (s.record && b.error.empty()) writeRecord (body, src, localNow);
        }
        b.httpMs = ms;
        return b;
    };

    switch (s.source)
    {
        case Source::AdsbLol: case Source::AdsbFi: case Source::OpenSky:
        {
            Batch b = netFetch (s.source);
            if (! b.error.empty() && s.failover)
            {
                const Source order[] = { Source::AdsbLol, Source::AdsbFi, Source::OpenSky };
                for (auto alt : order)
                {
                    if (alt == s.source) continue;
                    if (threadShouldExit() || cfgChanged) break;
                    Batch c = netFetch (alt);
                    if (c.error.empty()) { c.error.clear(); return c; }
                }
            }
            return b;
        }
        case Source::LocalReadsb: return netFetch (Source::LocalReadsb);
        case Source::Sbs:
        {
            Batch b; b.source = Source::Sbs; b.t = localNow;
            if (sbs == nullptr || ! sbs->isConnected())
            {
                sbs = std::make_unique<juce::StreamingSocket>();
                if (! sbs->connect (s.sbsHost, s.sbsPort, 3000)) { sbs.reset(); b.error = "SBS: cannot connect to " + s.sbsHost + ":" + std::to_string (s.sbsPort); return b; }
            }
            char buf[16384];
            const double until = juce::Time::getMillisecondCounterHiRes() + 400;
            while (juce::Time::getMillisecondCounterHiRes() < until)
            {
                if (sbs->waitUntilReady (true, 100) != 1) continue;
                const int n = sbs->read (buf, sizeof buf - 1, false);
                if (n <= 0) { sbs.reset(); b.error = "SBS: connection closed"; break; }
                sbsPartial += juce::String::fromUTF8 (buf, n);
                int nl;
                while ((nl = sbsPartial.indexOfChar ('\n')) >= 0)
                {
                    parseSbsLine (sbsPartial.substring (0, nl), sbsState, localNow);
                    sbsPartial = sbsPartial.substring (nl + 1);
                }
            }
            for (auto it = sbsState.begin(); it != sbsState.end();)
            {
                if (localNow - it->second.t > 60) { it = sbsState.erase (it); continue; }
                if (has (it->second.lat)) b.reports.push_back (it->second);
                ++it;
            }
            return b;
        }
        case Source::Replay:
        {
            Batch b; b.source = Source::Replay;
            if (replayLoaded != s.replayFile)
            {
                replay.clear(); replayPos = 0; replayLoaded = s.replayFile;
                juce::File f (s.replayFile);
                juce::FileInputStream fin (f);
                if (fin.openedOk())
                {
                    juce::GZIPDecompressorInputStream gz (&fin, false, juce::GZIPDecompressorInputStream::gzipFormat);
                    while (! gz.isExhausted())
                    {
                        const auto line = gz.readNextLine();
                        const int a = line.indexOfChar ('\t'), c = line.indexOfChar (a + 1, '\t');
                        if (a < 0 || c < 0) continue;
                        replay.push_back ({ line.substring (0, a).getDoubleValue(), (Source) line.substring (a + 1, c).getIntValue(), line.substring (c + 1) });
                    }
                }
                replayStart = localNow; replayBase = replay.empty() ? 0 : replay.front().t;
            }
            if (replay.empty()) { b.error = "replay: nothing recorded in " + juce::File (s.replayFile).getFileName().toStdString(); return b; }
            const double span = replay.back().t - replayBase + s.pollSec;
            const double want = replayBase + std::fmod (localNow - replayStart, std::max (1.0, span));
            size_t i = 0;
            while (i + 1 < replay.size() && replay[i + 1].t <= want) ++i;
            if (i < replayPos) { tracks.clear(); }   // looped: start the trackers again
            replayPos = i;
            const auto& L = replay[i];
            b = L.src == Source::OpenSky ? parseOpenSky (L.body, L.t) : parseReadsb (L.body, L.src, L.t);
            // map recorded time onto now
            const double shift = localNow - want;
            b.t += shift;
            for (auto& r : b.reports) r.t += shift;
            b.source = Source::Replay;
            return b;
        }
        case Source::Synthetic:
        {
            if (sim == nullptr || cfgChanged) { sim = std::make_unique<Simulator>(); sim->reset (s, *geography()); }
            return sim->step (localNow);
        }
    }
    return {};
}

void Engine::writeRecord (const juce::String& body, Source src, double localNow)
{
    if (recordOut == nullptr)
    {
        recordFile = recordingsDir().getChildFile (juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S") + " " + cfg.refCode + ".llrec");
        recordOut = std::make_unique<juce::FileOutputStream> (recordFile);
        if (! recordOut->openedOk()) { recordOut.reset(); return; }
    }
    // one line per poll: time \t source \t JSON (newlines are JSON whitespace)
    auto line = juce::String (localNow, 3) + "\t" + juce::String ((int) src) + "\t" + body.replaceCharacters ("\r\n", "  ") + "\n";
    juce::MemoryOutputStream mo;
    {
        juce::GZIPCompressorOutputStream gz (mo, 6);   // gzip members concatenate into one valid stream
        gz.writeString (line);
    }
    recordOut->write (mo.getData(), mo.getDataSize());
    recordOut->flush();
}

void Engine::ingest (const Batch& b, double localNow)
{
    const auto s = settings();
    if (cfgChanged.exchange (false))
    {
        enu.set ({ s.lat, s.lon, s.elevFt * geo::kFt });
        localAirports = geography()->airportsNear (s.lat, s.lon, s.radiusKm * 1000 + 40000);
    }
    integrate (b, s, localNow);
    publish (s, localNow);
}

void Engine::integrate (const Batch& b, const EngineSettings& s, double localNow)
{
    if (! b.error.empty()) { lastError = b.error; ++failures; return; }
    lastError.clear();
    activeSource = b.source;
    ++fetches; ++fetchesTotal;
    fetchMs = b.httpMs;
    lastFetch = localNow;
    if (b.t > 0) clockOffset += (b.t - localNow - clockOffset) * (fetches <= 1 ? 1.0 : 0.2);
    const auto& geoD = *geography();
    const double radius = s.radiusKm * 1000.0;
    for (const auto& r : b.reports)
    {
        if (! has (r.lat) || ! has (r.lon)) continue;
        if (geo::distance (s.lat, s.lon, r.lat, r.lon) > radius * 1.15) continue;
        auto& tr = tracks[r.icao];
        if (tr.updates > 0 && r.t <= tr.lastUpdate + 0.05) { tr.last.messages = r.messages; continue; }   // nothing new
        // nearest airfield (for height above ground and the ground phases)
        double best = 1e30; int bi = -1;
        for (int ai : localAirports)
        {
            const auto& a = geoD.airports()[(size_t) ai];
            const double d = geo::distance (r.lat, r.lon, a.lat, a.lon);
            if (d < best) { best = d; bi = ai; }
        }
        tr.nearestAirport = bi;
        const double elev = bi >= 0 ? geoD.airports()[(size_t) bi].elevFt : s.elevFt;
        const int prevPhase = tr.updates > 0 ? tr.phase : -1;
        tracker.update (tr, r, enu, elev);
        if (prevPhase >= 0 && prevPhase != tr.phase)
        {
            if (tr.phase == kLanding || (prevPhase == kApproach && tr.phase == kGround)) fleet.movement (true, r.t);
            if (tr.phase == kTakeoff || (prevPhase == kGround && tr.phase == kClimb)) fleet.movement (false, r.t);
        }
        const auto f = Fleet::feature (tr.h.s[0], tr.h.s[2], tr.trackDeg(), tr.v.z / geo::kFt);
        if (tr.speed() > 20 && ! r.onGround) tr.flow = fleet.observe (f, tr.phase, r.t, tr.anomaly, s.learn);
        else { tr.flow = -1; tr.anomaly = 0; }
        if (s.routes && ! r.callsign.empty()) routes.want (r.callsign, ! r.onGround);
    }
    // drop the gone
    const double dataNow = localNow + clockOffset;
    for (auto it = tracks.begin(); it != tracks.end();)
    {
        if (dataNow - it->second.lastUpdate > 75) it = tracks.erase (it);
        else ++it;
    }
    if (s.learn) fleet.prune (dataNow);
}

void Engine::publish (const EngineSettings& s, double localNow)
{
    auto sky = std::make_shared<Sky>();
    const auto& geoD = *geography();
    sky->t0 = localNow + clockOffset;
    sky->clockOffset = clockOffset;
    sky->ref = { s.lat, s.lon, s.elevFt * geo::kFt };
    sky->refName = s.refName; sky->refCode = s.refCode;
    sky->radiusM = s.radiusKm * 1000.0;
    sky->source = activeSource;
    sky->error = lastError;
    sky->lastFetch = lastFetch + clockOffset;
    sky->fetchMs = fetchMs; sky->fetches = fetches; sky->failures = failures;
    sky->recording = s.record && recordOut != nullptr;
    sky->serial = ++serial;
    sky->planes.reserve (tracks.size());
    double altSum = 0, gsSum = 0, wx = 0, wy = 0, oatSum = 0; int altN = 0, wN = 0, oatN = 0;
    for (auto& [icao, tr] : tracks)
    {
        if (tr.updates < 1) continue;
        Plane p;
        const auto& r = tr.last;
        p.icao = icao; p.callsign = r.callsign; p.reg = r.reg; p.type = r.type; p.desc = r.desc; p.category = r.category;
        p.info = lookupType (r.type);
        p.t0 = tr.h.t;
        p.x = tr.h.s[0]; p.vx = tr.h.s[1]; p.y = tr.h.s[2]; p.vy = tr.h.s[3]; p.z = tr.v.z; p.vz = r.onGround ? 0 : tr.v.vz;
        const double w = geo::rad (std::clamp (tr.turnRate, -6.0, 6.0));
        p.ax = w * p.vy; p.ay = -w * p.vx;
        const auto lla = enu.inv ({ p.x, p.y, p.z });
        p.lat = lla.lat; p.lon = lla.lon;
        p.altFt = r.onGround ? (tr.nearestAirport >= 0 ? geoD.airports()[(size_t) tr.nearestAirport].elevFt : s.elevFt) : (has (r.altBaro) ? tr.v.z / geo::kFt : r.altGeom);
        p.gsKt = tr.speed() / geo::kKt; p.track = tr.trackDeg(); p.vrateFpm = p.vz / geo::kFpm; p.turnRate = tr.turnRate;
        p.mach = r.mach; p.ias = r.ias; p.tas = r.tas; p.windDir = r.windDir; p.windKt = r.windSpeed; p.oat = r.oat;
        p.navAlt = r.navAlt; p.roll = r.roll; p.rssi = r.rssi;
        p.posSigma = tr.posSigma(); p.nis = tr.nis; p.aglFt = tr.aglFt;
        p.squawkStr = r.squawk; p.squawk = r.squawk.empty() ? -1 : juce::String (r.squawk).getIntValue();
        p.emergency = (r.emergency == "none") ? std::string() : r.emergency;
        if (p.squawkStr == "7700") p.emergency = "general"; else if (p.squawkStr == "7600") p.emergency = "nordo"; else if (p.squawkStr == "7500") p.emergency = "unlawful";
        p.phase = tr.phase; p.phaseConf = tr.phaseP[(size_t) tr.phase]; p.phaseSince = tr.phaseSince;
        p.flow = tr.flow; p.anomaly = tr.anomaly;
        p.category7 = categoryIndex (r.category);
        p.onGround = r.onGround; p.mlat = r.mlat;
        p.firstSeen = tr.firstSeen; p.age = sky->t0 - tr.lastUpdate;
        p.trail.assign (tr.trail.begin(), tr.trail.end());
        if (! r.callsign.empty() && s.routes)
        {
            const auto rt = routes.get (r.callsign);
            if (rt.size() >= 9 && rt != "?")
            {
                const auto a = geoD.findAirport (rt.substr (0, 4)), d = geoD.findAirport (rt.substr (rt.size() - 4));
                if (a >= 0 && d >= 0)
                {
                    const auto& A = geoD.airports()[(size_t) a]; const auto& D = geoD.airports()[(size_t) d];
                    // plausibility: the aircraft should sit near the great circle (or near either end)
                    const double dAD = geo::distance (A.lat, A.lon, D.lat, D.lon);
                    const double dAP = geo::distance (A.lat, A.lon, p.lat, p.lon), dPD = geo::distance (p.lat, p.lon, D.lat, D.lon);
                    const bool plausible = dAP + dPD < dAD * 1.25 + 150000;
                    p.route = rt + (plausible ? "" : "?");
                    p.from = A.iata.empty() ? A.icao : A.iata; p.to = D.iata.empty() ? D.icao : D.iata;
                    p.fromCity = A.city.empty() ? A.name : A.city; p.toCity = D.city.empty() ? D.name : D.city;
                    p.routeFrac = geo::alongFraction (A.lat, A.lon, D.lat, D.lon, p.lat, p.lon);
                }
            }
        }
        if (has (p.altFt) && ! p.onGround) { altSum += p.altFt; ++altN; }
        gsSum += p.gsKt;
        if (has (p.windKt) && has (p.windDir)) { wx += p.windKt * std::sin (geo::rad (p.windDir)); wy += p.windKt * std::cos (geo::rad (p.windDir)); ++wN; }
        if (has (p.oat)) { oatSum += p.oat; ++oatN; }
        sky->phaseCount[p.phase]++;
        sky->planes.push_back (std::move (p));
    }
    std::sort (sky->planes.begin(), sky->planes.end(), [] (const Plane& a, const Plane& b) { return a.x * a.x + a.y * a.y < b.x * b.x + b.y * b.y; });
    const int n = (int) sky->planes.size();
    sky->meanAltFt = altN ? altSum / altN : 0;
    sky->meanGsKt = n ? gsSum / n : 0;
    if (wN) { sky->meanWindKt = std::hypot (wx, wy) / wN; sky->meanWindDir = geo::wrap360 (geo::deg (std::atan2 (wx, wy))); }
    sky->meanOat = oatN ? oatSum / oatN : kNaN;

    // the sweep sequence: flows in bearing order, fed to the Markov model
    {
        std::vector<std::pair<double, int>> order;
        for (auto& p : sky->planes) order.push_back ({ geo::wrap360 (geo::deg (std::atan2 (p.x, p.y))), p.flow });
        std::sort (order.begin(), order.end());
        for (auto& o : order) sky->sweepFlows.push_back (o.second);
        if (s.learn && ! sky->sweepFlows.empty() && lastData != lastFetch) fleet.learnSequence (sky->sweepFlows);
        lastData = lastFetch;
    }
    // runways in use: aligned arrivals / departures near each runway end of the airfields in range
    {
        std::map<std::string, RunwayUse> votes;
        for (int ai : localAirports)
        {
            const auto& A = geoD.airports()[(size_t) ai];
            if (A.size == 'S') continue;
            for (int ri : geoD.runwaysOf (ai))
            {
                const auto& R = geoD.runways()[(size_t) ri];
                for (int end = 0; end < 2; ++end)
                {
                    // landing on end "le" means flying the le->he heading, touching down near le
                    const double hdg = end == 0 ? R.headingLe() : geo::wrap360 (R.headingLe() + 180);
                    const double thLa = end == 0 ? R.laLe : R.laHe, thLo = end == 0 ? R.loLe : R.loHe;
                    const double deLa = end == 0 ? R.laHe : R.laLe, deLo = end == 0 ? R.loHe : R.loLe;
                    const std::string name = end == 0 ? R.le : R.he;
                    for (auto& p : sky->planes)
                    {
                        if (std::abs (geo::wrap180 (p.track - hdg)) > 15) continue;
                        if ((p.phase == kApproach || p.phase == kLanding) && has (p.aglFt) && p.aglFt < 4500)
                        {
                            const double d = geo::distance (p.lat, p.lon, thLa, thLo);
                            const double brg = geo::bearing (p.lat, p.lon, thLa, thLo);
                            if (d < 25000 && (std::abs (geo::wrap180 (brg - hdg)) < 12 || d < 1500))
                            {
                                auto& v = votes[A.icao + name + "A"]; v.airport = A.iata.empty() ? A.icao : A.iata; v.runway = name; v.arrivals = true; v.heading = hdg; v.votes++;
                            }
                        }
                        if ((p.phase == kTakeoff || p.phase == kClimb) && has (p.aglFt) && p.aglFt < 5000)
                        {
                            const double d = geo::distance (deLa, deLo, p.lat, p.lon);
                            const double brg = geo::bearing (thLa, thLo, p.lat, p.lon);
                            if (d < 15000 && std::abs (geo::wrap180 (brg - hdg)) < 20)
                            {
                                auto& v = votes[A.icao + name + "D"]; v.airport = A.iata.empty() ? A.icao : A.iata; v.runway = name; v.arrivals = false; v.heading = hdg; v.votes++;
                            }
                        }
                    }
                }
            }
        }
        for (auto& [k, v] : votes) sky->runways.push_back (v);
        std::sort (sky->runways.begin(), sky->runways.end(), [] (auto& a, auto& b) { return a.votes > b.votes; });
    }
    sky->takeoffsPerHour = Fleet::perHour (fleet.takeoffs, sky->t0);
    sky->landingsPerHour = Fleet::perHour (fleet.landings, sky->t0);
    sky->landingInterval = Fleet::meanInterval (fleet.landings);
    sky->fleet = fleet;
    sky->phaseModel = tracker.model;
    sky->scaleMask = fleet.trafficScale();
    if (! lastError.empty()) sky->status = lastError;
    else sky->status = std::string (sourceName (activeSource)) + "  " + std::to_string (n) + " aircraft";

    SkyPtr ptr = sky;
    {
        const juce::SpinLock::ScopedLockType l (skyLock);
        std::swap (current, ptr);
    }
    keepAlive.push_back (std::move (ptr));
    while (keepAlive.size() > 6) keepAlive.pop_front();
}

void Engine::saveModel (const EngineSettings& s)
{
    auto dir = appDataDir().getChildFile ("models");
    dir.createDirectory();
    juce::MemoryOutputStream o;
    o.writeString ("LLM1");
    for (auto& f : fleet.flows)
    {
        o.writeBool (f.alive); o.writeDouble (f.n); o.writeDouble (f.lastWin);
        for (double v : f.m) o.writeDouble (v);
        for (double v : f.var) o.writeDouble (v);
        for (int v : f.phaseVotes) o.writeInt (v);
    }
    for (double v : fleet.sector) o.writeDouble (v);
    for (auto v : fleet.c0) o.writeDouble (v);
    for (auto& r : fleet.c1) for (auto v : r) o.writeDouble (v);
    for (auto& p : fleet.c2) for (auto& r : p) for (auto v : r) o.writeDouble (v);
    o.writeDouble (fleet.observations);
    for (auto& g : tracker.model.g) { for (double v : g.m) o.writeDouble (v); for (double v : g.sd) o.writeDouble (v); o.writeDouble (g.n); }
    dir.getChildFile (s.refCode + ".llm").replaceWithData (o.getData(), o.getDataSize());
}

void Engine::loadModel (const EngineSettings& s)
{
    fleet = Fleet();
    tracker.model = PhaseModel();
    juce::MemoryBlock mb;
    if (! appDataDir().getChildFile ("models").getChildFile (s.refCode + ".llm").loadFileAsData (mb)) return;
    juce::MemoryInputStream in (mb, false);
    if (in.readString() != "LLM1") return;
    Fleet f;
    for (auto& fl : f.flows)
    {
        fl.alive = in.readBool(); fl.n = in.readDouble(); fl.lastWin = in.readDouble();
        for (double& v : fl.m) v = in.readDouble();
        for (double& v : fl.var) v = in.readDouble();
        for (int& v : fl.phaseVotes) v = in.readInt();
        // flows from an older session: keep them, but they must win again within 40 minutes of now
        fl.lastWin = std::max (fl.lastWin, juce::Time::currentTimeMillis() / 1000.0 - 1200);
    }
    for (double& v : f.sector) v = in.readDouble();
    for (auto& v : f.c0) v = in.readDouble();
    for (auto& r : f.c1) for (auto& v : r) v = in.readDouble();
    for (auto& p : f.c2) for (auto& r : p) for (auto& v : r) v = in.readDouble();
    f.observations = in.readDouble();
    PhaseModel pm;
    for (auto& g : pm.g) { for (double& v : g.m) v = in.readDouble(); for (double& v : g.sd) v = in.readDouble(); g.n = in.readDouble(); }
    if (in.isExhausted() || in.getPosition() == in.getTotalLength()) { fleet = f; tracker.model = pm; }
}

void Engine::run()
{
    double nextPoll = 0;
    wait (250);   // a host hands over the saved settings right after loading: ask for the saved place first, not the default
    while (! threadShouldExit())
    {
        const double localNow = juce::Time::currentTimeMillis() / 1000.0;
        const bool changed = cfgChanged.exchange (false);   // before reading them, so that no change is missed
        EngineSettings s = settings();
        if (changed)
        {
            if (! modelKey.empty() && modelKey != s.refCode && s.learn)
            {
                EngineSettings old = s; old.refCode = modelKey; saveModel (old);
            }
            if (modelKey != s.refCode) { loadModel (s); tracks.clear(); modelKey = s.refCode; }
            enu.set ({ s.lat, s.lon, s.elevFt * geo::kFt });
            localAirports = geography()->airportsNear (s.lat, s.lon, s.radiusKm * 1000 + 40000);
            if (s.source != Source::Synthetic) sim.reset();
            if (s.source != Source::Sbs) sbs.reset();
            if (! s.record) recordOut.reset();
            routes.setEnabled (s.routes);
            nextPoll = 0;
            if (s.source == Source::Synthetic) { sim = std::make_unique<Simulator>(); sim->reset (s, *geography()); }
        }
        if (localNow >= nextPoll)
        {
            // OpenSky's anonymous allowance is 400 requests a day: never poll it faster than once a minute
            double interval = std::max (1.0, s.pollSec);
            if (s.source == Source::OpenSky) interval = std::max (60.0, interval);
            if (s.source == Source::Synthetic || s.source == Source::Replay) interval = std::min (interval, 1.0);
            const Batch b = fetch (s, localNow);
            if (threadShouldExit()) break;
            if (cfgChanged) continue;   // the settings changed during the request: ask again with the new ones
            integrate (b, s, juce::Time::currentTimeMillis() / 1000.0);
            publish (s, juce::Time::currentTimeMillis() / 1000.0);
            nextPoll = localNow + (b.error.empty() ? interval : std::min (30.0, interval * (1 + failures % 4)));
            if (s.learn && localNow - lastSave > 120) { saveModel (s); lastSave = localNow; }
        }
        else if (s.routes)
        {
            // route answers arrive between polls: republish so names appear without waiting
            static thread_local double lastRe = 0;
            if (localNow - lastRe > 2) { publish (s, localNow); lastRe = localNow; }
        }
        wake.wait ((int) std::clamp ((nextPoll - localNow) * 1000.0, 20.0, 500.0));
    }
}
}
