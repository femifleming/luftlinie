// Memory, after K-Devices TATAT's Liv-Mem: what goes out is recorded into a loop of 1-8 bars. At memory 0 it keeps
// recording (the loop always holds the last whole window); above 0 the loop locks and each note is played from the
// loop with that chance, and each live note is let through with the rest; at 100 % only the loop plays, frozen.
// The sky decides when a memory is over: with "renew" on, the loop belongs to the aircraft that was nearest (Lotse:
// the focus aircraft) when it was recorded; when another one takes its place, the loop lets go, records the next
// whole window of live notes, and locks again. Works on both Luftlinie's and Lotse's output, in front of the emitter.
#pragma once
#include "Music.h"
#include "Rhythm.h"
#include <atomic>

namespace ll
{
struct Memory
{
    struct Note { double on = 0, len = -1; uint8_t ch = 0, note = 0, vel = 0; uint32_t icao = 0; float pan = 0; };
    static constexpr int kMax = 1024;

    // what the page shows (written on the audio thread)
    std::atomic<int> state { 0 };            // 0 recording, 1 looping, 2 renewing (re-recording for a new aircraft)
    std::atomic<int> notes { 0 }, renewals { 0 };
    std::atomic<uint32_t> owner { 0 };       // the aircraft the loop belongs to
    std::atomic<double> windowBeats { 4 }, phase { 0 };   // phase: 0..1 position in the window
    std::array<std::atomic<float>, 64> marks {};          // where the loop's notes are (0..1), for the page

    void reset()
    {
        nRec = nBuf = 0; recWin = INT64_MIN; full = false; heldFor = 0; lastB1 = -1e30;
        dropped.fill (0); open.fill (-1);
        state.store (0); notes.store (0);
    }

    // once per block, before the queue is emitted: roll the recording window, renew, schedule the loop's notes
    template <typename SampleAt>
    void begin (double b0, double b1, double amount, int bars, bool renew, uint32_t key, SampleAt&& sampleAt, EventQueue& q)
    {
        const double L = 4.0 * std::clamp (bars, 1, 8);
        if (std::abs (L - len) > 1e-9) { const int r = renewals.load(); reset(); renewals.store (r); len = L; }
        else if (b0 < lastB1 - 1e-6) { nRec = 0; recWin = INT64_MIN; open.fill (-1); }   // the host looped: keep the loop
        lastB1 = b1;
        windowBeats.store (L);
        phase.store (std::fmod (std::max (0.0, b0), L) / L);
        // the sky lets go of the memory: a different aircraft is now the one it belonged to
        if (amount > 0 && full && renew && key != 0 && heldFor != 0 && key != heldFor)
        {
            full = false; nRec = 0; recWin = INT64_MIN; open.fill (-1);
            renewals.store (renewals.load() + 1);
        }
        const int64_t w = (int64_t) std::floor (b0 / L);
        if (recWin != INT64_MIN && w > recWin) roll (w, key);   // a whole window went by: it becomes the loop
        if (! recording (amount)) recWin = INT64_MIN;           // locked: the next recording starts on a boundary
        else if (recWin == INT64_MIN) recWin = (b0 - (double) w * L) < 1e-9 ? w : w + 1;
        state.store (! full ? (renewals.load() > 0 && amount > 0 ? 2 : 0) : (amount > 0 ? 1 : 0));
        if (! (amount > 0 && full)) return;
        // play the loop: every note whose place in its window falls in this block, with chance `amount`
        for (int64_t w = (int64_t) std::floor (b0 / L); (double) w * L < b1; ++w)
            for (int i = 0; i < nBuf; ++i)
            {
                const auto& n = buf[(size_t) i];
                const double b = (double) w * L + n.on;
                if (b < b0 || b >= b1) continue;
                if (amount < 1 && rhash ((uint32_t) w * 7919u + (uint32_t) i, 0x3E3u) >= amount) continue;
                if (q.size() + 2 >= q.q.capacity()) return;
                const int64_t t = sampleAt (b), off = std::max (t + 16, sampleAt (b + std::max (0.01, n.len)));
                Ev on { t, (uint8_t) (0x90 | n.ch), n.note, n.vel, n.icao, n.pan, 0 }; on.mem = 1;
                Ev of { off, (uint8_t) (0x80 | n.ch), n.note, 0, n.icao, n.pan, 0 }; of.mem = 1;
                q.push (on); q.push (of);
            }
    }

    // every event on its way out (beat = where it plays): record it, and decide whether a live one is let through
    bool pass (const Ev& e, double beat, double amount, uint32_t key)
    {
        if (e.mem) return true;
        const uint8_t st = e.status & 0xF0, ch = e.status & 0x0F;
        const size_t k = (size_t) ch * 128 + e.d1;
        const bool on = st == 0x90 && e.d2 > 0, off = st == 0x80 || (st == 0x90 && e.d2 == 0);
        if (! on && ! off) return true;
        if (recording (amount) && recWin != INT64_MIN)
        {
            if (beat >= (double) (recWin + 1) * len) roll ((int64_t) std::floor (beat / len), key);
            const double w0 = (double) recWin * len;
            if (on && beat >= w0 && nRec < kMax)
            {
                rec[(size_t) nRec] = { beat - w0, -1, ch, e.d1, e.d2, e.icao, e.pan };
                open[k] = (int16_t) nRec++;
            }
            else if (off && open[k] >= 0)
            {
                auto& n = rec[(size_t) open[k]];
                n.len = beat - (w0 + n.on);
                open[k] = -1;
            }
        }
        if (off && dropped[k] > 0) { --dropped[k]; return false; }   // the live note it ends was not let through
        if (on && amount > 0 && full && (amount >= 1 || rhash ((uint32_t) std::llround (beat * 960.0), 0x11Eu + e.d1) < amount))
        {
            if (dropped[k] < 255) ++dropped[k];
            return false;
        }
        return true;
    }

private:
    std::array<Note, kMax> rec {}, buf {};
    int nRec = 0, nBuf = 0;
    int64_t recWin = INT64_MIN;
    bool full = false;
    uint32_t heldFor = 0;
    double len = 16, lastB1 = -1e30;
    std::array<uint8_t, 16 * 128> dropped {};
    std::array<int16_t, 16 * 128> open {};

    bool recording (double amount) const { return amount <= 0 || ! full; }

    // the window being recorded is complete: it becomes the loop
    void roll (int64_t w, uint32_t key)
    {
        for (int i = 0; i < nRec; ++i)
            if (rec[(size_t) i].len < 0) rec[(size_t) i].len = std::min (1.0, len - rec[(size_t) i].on);   // still held
        // a window recorded with no notes at all keeps the old loop (an empty sky does not erase the memory)
        if (nRec > 0 || ! full)
        {
            nBuf = nRec;
            std::copy (rec.begin(), rec.begin() + nRec, buf.begin());
            full = nRec > 0;
            heldFor = key;
            owner.store (key);
            notes.store (nBuf);
            const size_t nm = std::min (marks.size(), (size_t) nBuf);   // spread over the whole loop when it holds more
            for (size_t i = 0; i < marks.size(); ++i) marks[i].store (i < nm ? (float) (buf[i * (size_t) nBuf / nm].on / len) : -1.0f);
        }
        nRec = 0; open.fill (-1);
        recWin = w;
    }
};
}
