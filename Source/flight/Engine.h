// The flight engine: one background thread per instance that polls an open ADS-B source, runs every report
// through the trackers and the learners, and publishes Sky pictures. Sources:
//   adsb.lol      https://api.adsb.lol/v2/point/{lat}/{lon}/{nm}               (ODbL, community feeders)
//   adsb.fi       https://opendata.adsb.fi/api/v2/lat/{lat}/lon/{lon}/dist/{nm} (open data, 1 req/s)
//   OpenSky       https://opensky-network.org/api/states/all?lamin..           (anonymous: 400 credits/day)
//   local readsb  http://<host>/data/aircraft.json                              (your own receiver)
//   SBS-1         BaseStation TCP stream, port 30003                            (dump1090 / readsb)
//   replay        a recorded session (.llrec), looped, mapped onto the clock
//   simulator     synthetic traffic around the reference airport (offline, tests)
// Routes (origin-destination) come from hexdb.io by callsign, cached, at most one request every 1.5 s.
#pragma once
#include <juce_core/juce_core.h>
#include "Geography.h"
#include "Sky.h"
#include "Tracker.h"
#include <atomic>
#include <map>
#include <mutex>
#include <unordered_map>

namespace ll
{
struct EngineSettings
{
    Source source = Source::AdsbLol;
    double lat = 51.47075, lon = -0.45991, elevFt = 83;
    std::string refName = "London Heathrow Airport", refCode = "EGLL";
    double radiusKm = 60;
    double pollSec = 5;
    bool failover = true;
    bool routes = true;
    bool record = false;
    bool learn = true;
    std::string localUrl = "http://127.0.0.1:8080/data/aircraft.json";
    std::string sbsHost = "127.0.0.1"; int sbsPort = 30003;
    std::string replayFile;
    uint32_t simSeed = 1;
    int simCount = 28;
};

juce::File appDataDir();           // ~/Library/Application Support/Luftlinie etc. (LUFTLINIE_DIR overrides)
juce::SharedResourcePointer<Geography>& geography();

// parsers (also used by the tests)
Batch parseReadsb (const juce::String& json, Source src, double localNow);
Batch parseOpenSky (const juce::String& json, double localNow);
bool parseSbsLine (const juce::String& line, std::map<uint32_t, Report>& state, double localNow);

class Simulator
{
public:
    void reset (const EngineSettings& s, const Geography& g);
    Batch step (double now);
private:
    struct Sim { Report r; double x, y, z, hdg, spd, vz, targetAlt, turn; int kind, stage; double stageT; };
    std::vector<Sim> sims;
    geo::Enu enu;
    double rwyHdg = 270, t = 0, elev = 0;
    std::mt19937 rng;
    void spawn (Sim& s, int kind, double now);
};

// one web request at a time that another thread can end, so that closing a plug-in never waits for a slow server
class WebGet
{
public:
    juce::String get (const juce::String& url, int& code, int timeoutMs);
    void cancel();             // ends the running request (get returns what it has)
    void close();              // the same, and every later get returns at once
private:
    std::mutex m;
    juce::WebInputStream* running = nullptr;
    bool closed = false;
};

class RouteService : private juce::Thread
{
public:
    RouteService();
    ~RouteService() override;
    void want (const std::string& callsign, bool airborne = true);
    std::string get (const std::string& callsign);   // "EGLL-RJTT", "" unknown, "?" pending
    void setEnabled (bool e) { enabled = e; }
private:
    void run() override;
    std::mutex m;
    std::unordered_map<std::string, std::pair<std::string, double>> cache;
    std::deque<std::string> queue;
    std::atomic<bool> enabled { true };
    WebGet web;
};

class Engine : private juce::Thread
{
public:
    Engine();
    ~Engine() override;

    void start();
    void stop();
    void configure (const EngineSettings& s);       // takes effect at the next poll
    EngineSettings settings() const;
    SkyPtr sky() const;                              // latest picture (never null after construction)
    void pollNow() { wake.signal(); }
    void resetLearning();
    juce::File recordingsDir() const;

    // offline / test use: integrate a batch synchronously on the calling thread (engine not started)
    void ingest (const Batch& b, double localNow);

    std::atomic<int> fetchesTotal { 0 };

private:
    void run() override;
    Batch fetch (const EngineSettings& s, double localNow);
    void integrate (const Batch& b, const EngineSettings& s, double localNow);
    void publish (const EngineSettings& s, double localNow);
    void saveModel (const EngineSettings& s);
    void loadModel (const EngineSettings& s);
    void writeRecord (const juce::String& body, Source src, double localNow);

    mutable std::mutex settingsLock;
    EngineSettings cfg;
    std::atomic<bool> cfgChanged { true };
    mutable juce::SpinLock skyLock;
    SkyPtr current;
    std::deque<SkyPtr> keepAlive;                   // old pictures die here, not on the audio thread

    juce::WaitableEvent wake;
    std::unordered_map<uint32_t, Track> tracks;
    Tracker tracker;
    Fleet fleet;
    geo::Enu enu;
    std::vector<int> localAirports;
    double clockOffset = 0;
    double lastData = 0;
    std::string lastError, status;
    Source activeSource = Source::AdsbLol;
    int fetchMs = 0, fetches = 0, failures = 0;
    double lastFetch = 0, lastSave = 0;
    uint64_t serial = 0;
    std::unique_ptr<Simulator> sim;
    std::unique_ptr<juce::StreamingSocket> sbs;
    std::map<uint32_t, Report> sbsState;
    juce::String sbsPartial;
    std::unique_ptr<juce::FileOutputStream> recordOut;
    juce::File recordFile;
    struct ReplayLine { double t; Source src; juce::String body; };
    std::vector<ReplayLine> replay;
    size_t replayPos = 0; double replayBase = 0, replayStart = 0;
    std::string replayLoaded;
    RouteService routes;
    WebGet web;
    std::string modelKey;
};
}
