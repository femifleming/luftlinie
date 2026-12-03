# Luftlinie + Lotse

Live air traffic as MIDI. **Luftlinie** is a MIDI instrument: it listens to the aircraft around a place, tracks and
learns them, and plays them (MIDI out, plus its own small *Contrail* voice so it sounds on its own). **Lotse** — German
for the pilot who guides ships into harbour — is a MIDI processor: the notes you play go through the sky on their way
out, transposed, harmonised, ratcheted, echoed and bent by the aircraft it is following.

Both run as VST3 (macOS, Windows, Linux), Audio Unit (macOS), LV2 (Linux) and as stand-alone apps (with a virtual MIDI
output port on macOS and Linux, so any DAW or synth can listen to them).

## The sky

| source | what | notes |
|---|---|---|
| adsb.lol | community ADS-B/MLAT network | default; no key; ODbL data |
| adsb.fi | community ADS-B network | fail-over; no key |
| OpenSky Network | research network | anonymous allowance is small: polled no faster than once a minute |
| local readsb / dump1090 | your own receiver's `aircraft.json` | any URL |
| SBS-1 (BaseStation) | port 30003 of a receiver | TCP |
| replay | a `.llrec` recording made with *Record* | gzip, one batch per line |
| simulator | arrivals, departures, overflights and holds flown around the chosen airport | offline, for testing and travel |

If the chosen source fails, *Fail over* moves to the next network. Routes (from → to) come from hexdb.io when *Routes* is
on (rate-limited, cached). Nothing about you is sent anywhere: requests carry only the box of sky being looked at and a
plain `Luftlinie/1.0` user agent. The default place is London Heathrow; type any airport name, ICAO/IATA code or city on
the **midi** page (*Place*) to move.

Coastlines and lakes (Natural Earth 1:10m), 6 146 airports and 6 833 runways (OurAirports) are built in, so the radar
draws the real coast and the real runways at their true length and width.

## What it works out

* **Tracking.** Every aircraft has a constant-velocity Kalman filter (position and velocity, noise from the reported
  NACp/NACv, the process noise raised while it is turning) and a vertical filter for altitude and climb rate. Between
  reports aircraft are predicted, so the beam crosses them at the right sample, not when the next poll arrives. On
  recorded London traffic the 5–15 s prediction is within 24 m (median).
* **Flight phase.** An eight-state hidden Markov model — ground, take-off, climb, cruise, descent, approach, landing,
  holding — over ground speed, height above the field, vertical rate, acceleration and turning. Its emissions are
  learned from what it sees and pulled towards sensible priors. The posterior is drawn on the **flight** page.
* **Runways in use.** Aircraft on final and on the take-off roll vote for the runway end they line up with.
* **Flows.** On-line k-means over position, track and altitude finds the streams of traffic over a place (the arrival
  stream from the east, the departures to the north…), with a Mahalanobis anomaly score for anything that fits none.
* **Traffic scale.** The directions traffic flows in are counted in twelve sectors and laid around the circle of fifths:
  the busiest directions give the notes of the *traffic* scale, so each place, and each runway configuration, has its own
  mode.
* **Sequence model.** A variable-order (0–2) Markov chain over which flow follows which in sweep order, used by the
  *markov* mode to play the sky's own habits.
* **Movements.** Landings and take-offs per hour.

What it learns is saved per place (`~/Library/Application Support/Luftlinie/models` on macOS, the equivalent app-data
folder elsewhere; `LUFTLINIE_DIR` overrides) and comes back next time. *Forget what was learned* clears it.

## Luftlinie: playing the sky

**Modes**

* **sweep** — a radar beam turns once per *Sweep* (tempo-synced); each aircraft it crosses plays, at the exact sample.
* **board** — steps through the departure-board order (*Board order*: distance, altitude, bearing, speed…), *Max per
  step* aircraft per *Rate* step.
* **crossing** — plays when an aircraft crosses a flight level (*Level step*), a range ring (*Range ring*) or, with
  *Phase events*, changes phase (lifts off, touches down, starts a hold).
* **markov** — the learned sequence model chooses the next flow; the nearest aircraft in it plays.
* **squawk** — reads each aircraft's transponder code as four octal digits: a rhythm and a melody.
* **follow** — a held voice per aircraft (up to *Follow voices*) that bends with it: MPE pitch bend from altitude and
  Doppler, per-note pressure from distance.

**Mapping** (shared with Lotse)

* *Pitch from* altitude, distance, bearing, speed, climb/descent, flow or heading, folded into *Lowest*–*Highest note*
  and quantised to *Scale* on *Root* (*traffic* uses the learned traffic scale).
* *Velocity from* distance, signal, size (wake category), anomaly, closing speed or fixed, between *Velocity min/max*.
* *Channels*: fixed, by category (light, medium, heavy, rotor…), by flow, by phase, or MPE (one channel per note).
* *Doppler*: a moving aircraft bends its note by the true Doppler shift of its radial speed,
  1200·log2(343 / (343 + v·amount)) cents, within *Bend range*.
* *Length from* speed, distance or altitude; *Probability* thins the notes.
* *Clock*: host transport, host tempo free-running, or internal (*Internal tempo*).
* **CC lanes**: four lanes send controllers from aircraft count, mean altitude, the nearest aircraft's distance, altitude,
  climb, speed or radial speed, the beam bearing, wind, outside air temperature, landings per hour, the largest anomaly,
  the sequence entropy or the density within 20 km.

## Lotse: notes through the sky

The chain, in order, for each note you play; *Focus* chooses the aircraft that shapes it (nearest, the one under the
beam, the highest, the most anomalous, or the one you picked on the radar or the board):

1. **Gate** — notes are dropped with a probability that follows traffic density: a quiet sky plays sparsely (*Gate*
   sets how strongly).
2. **Quantise** to the scale (the learned traffic scale by default).
3. **Transpose** by the focus aircraft's altitude, one scale step per *Altitude band*, within *Transpose range*.
4. **Harmony** — up to four added notes, one per aircraft near the focus's bearing (within *Sector*), each a scale
   interval set by its height above or below the focus (one step per 2 000 ft), quieter with distance.
5. **Radar arp** — held notes are not played directly: the beam plays them as it crosses aircraft (k-th aircraft,
   k-th note).
6. **Ratchet** — each note repeats by the focus aircraft's squawk digit, cycling through its four digits.
7. **Echo** — repeats spaced by the time sound takes from each aircraft in range (scaled by *Echo time scale*, up to
   *Echo repeats*), each quieter by its distance.
8. **Velocity by distance**, **length by speed** (fast = short), **Doppler bend** from the focus's radial speed.

*Input plays* passes your notes through as well.

## The pages

1 **radar** — the coast and runways, range rings, the beam, aircraft with leader lines and data tags; drag to pan, wheel
to zoom, double-click to reset, click an aircraft to pick it. 2 **board** — a split-flap departure board; click a row to
pick. 3 **flight** — the picked aircraft in full: operator, route, type and every measured or derived value. 4 **tuner** —
the notes sounding, as a tuner shows them, with their Doppler shift. 5 **flows** — the learned flows, the traffic scale on
the circle of fifths, the sequence model and the learned phase model. 6 **glyphs** — the traffic as type. 7 **type** —
the picked aircraft and the phases set large. 8 **midi** — every setting. Arrow keys or 1–8 move between pages.

## Building

```
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release        # -DJUCE_DIR=/path/to/JUCE, otherwise JUCE 9.0.5 is fetched
cmake --build build --target Luftlinie_All Lotse_All
```

Linux needs the usual JUCE packages plus `libcurl4-openssl-dev` (see `.github/workflows/build.yml`).

**Tests.** `CoreCheck` (geodesy, the filters, the phase model, the learners, every mode and chain setting for hanging
notes and timing), `LuftlinieTest` / `LotseTest` (parsers on recorded responses, prediction accuracy on recorded London
traffic, the simulator, the processor end to end, state, the editor; `--shots <dir>` saves every page, `--live` uses the
real network), `HostCheck <plug-in>…` (loads the built VST3/AU as a host does and plays it for a minute).

## Credits

The look and motion of the interface — the flap-scrambled values, typewriter headlines, measuring overlays with
handles and pixel tags, chemical-formula subscripts, the grey/paper/ink/orange palette (here in a dark version) and the carousel of pages — are
modelled on **peregrinstudio**'s Instagram post *Systems in Systemia® 2/3*
([instagram.com/peregrinstudio](https://www.instagram.com/peregrinstudio/)). All credit for that design language goes to
them; Luftlinie is an independent project, not made or endorsed by peregrinstudio.

## Licences

Code: AGPL-3.0 (see LICENSE; JUCE is used under the AGPL). Fonts: Inter and IBM Plex Mono, SIL Open Font License (texts
in `Resources/fonts`). Coastlines and lakes: Natural Earth (public domain). Airports and runways: OurAirports (public
domain). Flight data is fetched at run time from the services above under their own terms; the recordings in
`tests/data` come from adsb.lol (ODbL), adsb.fi and the OpenSky Network and are used only as test fixtures.
