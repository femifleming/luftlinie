<p align="center"><img src="docs/icon.png" width="128" alt="Luftlinie icon"></p>

# Luftlinie + Lotse

Live air traffic as MIDI. Neither plug-in makes any sound: they send notes, and you choose the synth that plays them.

* **Luftlinie** makes MIDI. It listens to the aircraft around a place, tracks and learns them, and turns them into notes
  and controllers.
* **Lotse** changes MIDI. The name is German for the pilot who guides ships into harbour. The notes you play go through
  the sky on their way out: transposed, harmonised, ratcheted, echoed and bent by the aircraft it is following.

## Install

Download, double-click, done. Each installer holds both products: the apps, the plug-ins and the Ableton Live devices.

| system | download |
|---|---|
| Mac | [Luftlinie-macOS.pkg](https://github.com/femifleming/luftlinie/releases/latest/download/Luftlinie-macOS.pkg) |
| Windows | [Luftlinie-Windows.exe](https://github.com/femifleming/luftlinie/releases/latest/download/Luftlinie-Windows.exe) |
| Linux (Debian, Ubuntu, Mint) | [Luftlinie-Linux.deb](https://github.com/femifleming/luftlinie/releases/latest/download/Luftlinie-Linux.deb) |

**Mac** — the installer is not registered with Apple yet, so macOS stops it the first time. Click *Done*, open *System
Settings → Privacy & Security*, scroll down and click *Open Anyway*. That is needed once, for the installer only: the
apps and plug-ins it installs open normally. The apps go to the *Applications* folder in your
home folder; Spotlight finds them.

**Windows** — if SmartScreen appears, click *More info*, then *Run anyway*.

**Homebrew** (Mac) — this one shows no warning at all:

```
brew install --cask femifleming/tap/luftlinie
```

To place the files yourself, take the `.zip` (Mac, Windows) or `.tar.gz` (Linux) from the
[release page](https://github.com/femifleming/luftlinie/releases/latest).

## App or plug-in: which one to use

Every version does the same thing: it plays aircraft as notes (Luftlinie) or changes your notes (Lotse). Pick by where
you work:

| where you work | use | where it goes |
|---|---|---|
| Ableton Live Suite, or Standard with Max for Live | Max for Live device (`.amxd`) | a MIDI track, in front of the synth |
| Logic Pro, MainStage | Audio Unit | the *MIDI FX* slot, above the instrument |
| REAPER, Bitwig, Cubase and other DAWs on macOS, Windows or Linux | VST3 | a track, as a MIDI plug-in |
| Ardour and other LV2 hosts on Linux | LV2 | in front of the synth |
| no DAW, or several programs at once | app | it has its own MIDI port |

There is no VST2 version, and none of them makes sound: without a synth after it you hear nothing.

### Ableton Live

The two `.amxd` devices exist for Live only, because Live has no place for a MIDI plug-in: it files every VST3 and Audio
Unit under instruments or audio effects, and never passes their notes on to the next device. A Max for Live device is a
real MIDI effect.

![Luftlinie and Lotse on one MIDI track in Ableton Live. The synth goes to their right.](docs/manual/img/ableton-devices.png)

1. In Live's browser open *User Library → Presets → MIDI Effects → Max MIDI Effect*.
2. Drag *Luftlinie* onto a MIDI track, in front of the synth. To change its notes, or the ones you play, put *Lotse*
   between it and the synth.
3. Press play in Live. The *MIDI out* lamp blinks with every note.
4. Click *Open window* for the full plug-in, with all its pages and settings.

The Mac and Windows installers and Homebrew put the devices there, and the VST3s they need in the plug-in folder. If your
User Library is somewhere else, drag the two `.amxd` files from the *Ableton Live* folder of the `.zip` onto a track.

**Live without Max for Live.** The VST3s work too, but need two MIDI tracks. Live lists them under instruments, and shows
an audio output that is always silent.

1. Put *Luftlinie* on the first MIDI track.
2. Put your synth on a second MIDI track.
3. On the second track set *MIDI From* to the first track, and the box below it to *Luftlinie*.
4. On the second track set *Monitor* to *In*, then press play.

### Other DAWs

There the VST3 and the Audio Unit work like any MIDI plug-in.

**Logic Pro** — make a software instrument track with your synth, then choose Luftlinie or Lotse in the channel strip's
*MIDI FX* slot, above the instrument.

**REAPER** — put Luftlinie or Lotse in the track's FX list, before the synth.

**DAWs that keep a plug-in's notes on its own track** — put the plug-in on one track, and choose it as the MIDI input of
the synth's track.

### The app

On macOS and Linux it opens a MIDI port named *Luftlinie* (or *Lotse*). Choose that port as the MIDI input
in your DAW. On Windows, choose a MIDI output in the app's *Options → Audio/MIDI Settings*; to reach a DAW on the same
computer that has to be a virtual cable such as loopMIDI. In the Lotse app, choose your keyboard as MIDI input in the
same window.

### If a plug-in is not listed

Rescan in the DAW (in Live: *Settings → Plug-Ins → Rescan*, with the VST3 folders
switched on). Before 1.5 there was a third plug-in, *Luftline MIDI*, and Luftlinie had a small synth of its own.
Luftlinie is now MIDI only, so *Luftline MIDI* is gone and can be deleted. Sets that used the old Luftlinie Audio Unit
need it added again, because an Audio Unit's type is part of its identity.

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

It is polyphonic: every aircraft can have a note of its own, so several sound at once. In *follow* and MPE that goes up
to 16 (*Follow voices* sets how many are held). In *follow*, aircraft at the same height take neighbouring notes of the
scale, so none swallows another.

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
* **lanes** — eight lanes over a 16-step cycle, for the generative rhythm of Autechre, Mark Fell, Gábor Lázár and
  Kindohm. See below.

**Lanes**

The sky becomes a step sequencer. Each of the 8 lanes is an altitude band, from the apron (lane 1) to above FL360
(lane 8). Each of the 16 steps is a bearing sector, starting at north. Sources:

* A. N. Mesker's thesis on Autechre, *Analysis and Recreation of Key Features in Selected Autechre Tracks from
  1998–2005* (Macquarie, 2007).
* Farkmell, a Max for Live sequencer in the style of Fell and Lázár.
* TidalCycles, the live-coding system Kindohm performs with.

Each lane has a *mode* and a *length*. On the lanes page, click a lane's name to change its mode (shift-click goes
back) and scroll over it to change its length.

* **sky** — Autechre's x3-perc-gen probability grid, filled by the traffic. A cell's chance of firing grows with the
  aircraft in that band and sector, nearer ones counting more. *Density* scales it.
* **grid** — Farkmell's grid. The lane fires every *length × Warp* steps, so lanes of different lengths drift against
  each other (3 against 4 against 5 against 7…).
* **table** — Farkmell's repeat table. Each step's lane comes from the squawk codes of the 16 nearest aircraft; some
  steps rest.
* **euclid** — Tidal's euclid. The hits are spread as evenly as possible over *length* steps; the number of hits is the
  number of aircraft in the band.

Across all lanes:

* *Div* and *Div^* set the steps per beat (div / div^), as in Farkmell. *Stumble* adds a random delay of up to that
  many milliseconds to each step.
* *Swing* lengthens the first step of each pair and shortens the second.
* *Spiral* speeds the cycle up toward its end (or slows it down when negative), like the spiralling tempos of Fold 4,
  Wrap 5.
* *Rate from distance* is Lázár's per-step rate table: each step lasts according to the distance of one of the 16
  nearest aircraft, so near traffic plays tight and far traffic loose. The cycle as a whole still fits the bar.
* **The phase.** Three controls bend the cycle's time the way K-Devices' sequencers (DRIV, ESQ, MOOR) drive a pattern
  with a phase ramp and distort it like an oscillator's phase. Mark Fell's *Multistability* (2010) does all three by
  ear: pulses that surge and slacken inside the bar, bursts followed by gaps, and loops of uneven step lengths. Each
  control here takes its shape from the sky:
  * *Warp to nearest* is phase distortion. The playhead runs fast at one point of the cycle and slow opposite it, so
    the steps bunch there. That point is the nearest aircraft's bearing, with north at the cycle's start, so the surge
    travels round the bar as the aircraft flies round you. Negative values slow the playhead down at that point instead.
    The lanes page marks the point with a dotted orange line, tagged *rush* or *drag* and the aircraft's callsign.
  * *Squeeze by crowd* is ESQ's Compress: the phase runs k times as fast and stops at the end, so all 16 steps play in
    the first 1/k of the cycle and the rest is silence. In a crowded sky (aircraft within 20 km) k goes as far as the
    control; in an empty sky it stays near 1. The page hatches the silence and shows the crowd.
  * *Durations by aircraft* is MOOR's and Twistor's step durations with Length Lock. Each step lasts ¼, ½, ¾, 1, 1½, 2
    or 4 steps, and the lengths are scaled so the cycle still fits the bar. Which length a step gets depends on which
    aircraft is n-th nearest, so the uneven cycle repeats for as long as the same aircraft are nearest and changes when
    the traffic does. The *dur × step* row under the table shows them; hover a value for its aircraft.
* *Restart every* N steps sends the pattern back to the step the nearest aircraft points at. This is Mesker's pattern
  restarting, after Booth's account of one sequencer re-triggering another.
* *Every* N cycles, *Every does* reverses the cycle, plays it twice as fast, rotates it a quarter further each time, or
  shuffles its quarters (Tidal's every, rev, fast, iter).
* *Degrade* drops hits at random (Tidal's degradeBy). *Off* adds a copy later by *Off*, transposed by *Off transpose*
  (Tidal's off).
* *Event types* is x3-geneventtype from the thesis. Each hit becomes one of nine events, and the aircraft behind it
  chooses which:

  | Event | What it plays | Most likely when |
  |---|---|---|
  | single | one hit | always possible |
  | 2–5 note rolls | evenly spaced repeats within the step | holding aircraft |
  | retrigger | repeats 20–80 ms apart (V-Proc's map) | taking off |
  | 1/32 delay | one echo at half velocity (Pro Radii) | cruising |
  | constrict | repeats squeezed linearly toward audio rate (Gantz Graf) | climbing |
  | bounce | each interval *Bounce ratio* × the last (the bouncing ball) | descending or landing |

  Turning and anomalous aircraft add rolls and retriggers.
* *Drums (ch 10)* sends the lanes as General MIDI drum notes on channel 10 — low lanes low: kick, low tom, snare, clap,
  closed hat, open hat, rim click and cymbal. With *Drums* off, each lane plays its aircraft's mapped note instead.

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
  the sequence entropy, the density within 20 km, or the **particle**. The particle is the thesis's gravitational
  controller: a ball pulled toward the nearest aircraft, harder the busier the sky, bouncing off the walls of its box.
  Its x and y are two smooth, swinging CC sources.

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
9. **Event types** — each note becomes a roll, retrigger, 1/32 delay, constriction or bounce, chosen by the focus
   aircraft's phase (see *Lanes* above).
10. **Degrade**, **Off** and **Stumble** work as they do in Luftlinie's lanes.

*Input plays* passes your notes through as well.

## Memory (both)

*Memory* is K-Devices TATAT's Liv-Mem, on whatever Luftlinie or Lotse sends out. Notes are recorded into a loop of
*Memory length* (1, 2, 4 or 8 bars).

* At 0 % it keeps recording, so the loop always holds the last whole window.
* Above 0 % the loop locks. Each recorded note then plays from the loop with that chance, and each live note gets
  through with the remaining chance.
* At 100 % only the loop plays, frozen.

The sky decides when a memory is over. With *Renew with traffic* on, the loop belongs to the aircraft that was nearest
when it was recorded (in Lotse, the focus aircraft). When another aircraft takes its place, the loop lets go: the live
notes play while the next whole window is recorded, then that window becomes the new loop. A window with no notes in it
never replaces a loop.

The memory strip on the lanes page shows the loop's notes, where the playhead is in it, which aircraft it is held for,
and how many times it has been renewed.

## The pages

1 **radar** — the coast and runways, range rings, the beam, aircraft with leader lines and data tags; drag to pan, wheel
to zoom, double-click to reset, click an aircraft to pick it. 2 **board** — a split-flap departure board; click a row to
pick. 3 **flight** — the picked aircraft in full: operator, route, type and every measured or derived value. 4 **tuner** —
the notes sounding, as a tuner shows them, with their Doppler shift. 5 **flows** — the learned flows, the traffic scale on
the circle of fifths, the sequence model and the learned phase model. 6 **glyphs** — the traffic as type. 7 **type** —
the picked aircraft and the phases set large. 8 **lanes** — Luftlinie: the sky as the lanes' probability grid, with
columns as wide as swing, spiral, rate, durations, squeeze and warp make them, plus the playhead, each hit with its
event type, the warp point, the squeezed silence, the repeat table and the durations. Lotse: the chain's rhythm
settings. Both: the nine event types as the focus aircraft weights them, each drawn as its hits, and the memory strip. 9 **midi** — every setting. Arrow keys or 1–9 move between pages.

## Building

`m4l/build.py` writes the two Max for Live devices, `ci/package.sh` the archives and installers.

```
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release        # -DJUCE_DIR=/path/to/JUCE, otherwise JUCE 9.0.5 is fetched
cmake --build build --target Luftlinie_All Lotse_All
```

Linux needs the usual JUCE packages plus `libcurl4-openssl-dev` (see `.github/workflows/build.yml`).

**Tests.** `CoreCheck` (geodesy, the filters, the phase model, the learners, every mode and chain setting for hanging
notes and timing), `LuftlinieTest` / `LotseTest` (parsers on recorded responses, prediction accuracy on recorded London
traffic, the simulator, the processor end to end, state, the editor; `--shots <dir>` saves every page, `--live` uses the
real network), `HostCheck <plug-in>…` (loads the built VST3/AU as a host does, plays it, and fails if any audio comes out;
`--modes` plays every mode, channel setting and Lotse effect, and counts the notes that sound together).

### Signing the Mac version

macOS opens a download without a warning only when it is signed with a *Developer ID* and notarised by Apple, which
takes a paid Apple Developer membership. The build does both for tagged releases once these repository secrets exist:

* `MACOS_CERT_P12`: one `.p12` holding the *Developer ID Application* and *Developer ID Installer* certificates, in base64
* `MACOS_CERT_PASSWORD`: the password of that file
* `APPLE_API_KEY`, `APPLE_API_KEY_ID`, `APPLE_API_ISSUER`: an App Store Connect API key (the text of the `.p8`), its ID
  and its issuer ID

## Credits

The look and motion of the interface — the flap-scrambled values, typewriter headlines, measuring overlays with
handles and pixel tags, chemical-formula subscripts, the grey/paper/ink/orange palette (here in a dark version) and the carousel of pages — are
modelled on **peregrinstudio**'s Instagram post *Systems in Systemia® 2/3*
([instagram.com/peregrinstudio](https://www.instagram.com/peregrinstudio/)). All credit for that design language goes to
them; Luftlinie is an independent project, not made or endorsed by peregrinstudio.

The lanes mode draws on A. N. Mesker's MA thesis on Autechre (Macquarie University, 2007), on the published ways of
working of Autechre, Mark Fell, Gábor Lázár and Kindohm (Mike Hodnick) with TidalCycles, and on Farkmell, a Max for Live
sequencer by this project's author. Warp, squeeze, durations and memory follow the manuals of K-Devices' DRIV, OOG series
(ESQ, MOOR, Twistor) and TATAT, as heard in Mark Fell's *Multistability*. None of them made or endorsed Luftlinie.

## Licences

Code: AGPL-3.0 (see LICENSE; JUCE is used under the AGPL). Fonts: Inter and IBM Plex Mono, SIL Open Font License (texts
in `Resources/fonts`). Coastlines and lakes: Natural Earth (public domain). Airports and runways: OurAirports (public
domain). Flight data is fetched at run time from the services above under their own terms; the recordings in
`tests/data` come from adsb.lol (ODbL), adsb.fi and the OpenSky Network and are used only as test fixtures.
