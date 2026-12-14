# Requests

What was asked for, in the words it was typed.

## 2026-12-13 — v1.4.0 (working)

> ok so when i drag luftline onto a track in my DAW, it is showing up as a midi instrument that produces [audio]... remove the internal synth and drum machine

(do option A, in small batches: remove Contrail entirely; Luftlinie becomes a pure MIDI generator — VST3 Instrument
Generator / AU kAudioUnitType_Generator, no audio path. The synth lives on in git history.)

- Batch 1: `synth.render` out of processBlock (and allOff from the bypass flush), `synth.prepare` out of prepareToPlay;
  FlightTest's sim loop counts MIDI note-ons instead of measuring audio peaks.
- Batch 2: the synth fan-in in the sink lambda gone, `Contrail.h` deleted (git history keeps it), the *level* and *air*
  params and their midi-page rows removed, the voice/peak metering atomics retired.
- Batch 3: CMake — AU_MAIN_TYPE kAudioUnitType_Generator; README reworded (intro, drums); test plug-ins declare no output channels.

## 2026-12-03 — v1.0.0

> separately from neurosonde, can you make a midi instrument and midi processor matching the aesthetic and graphic
> design and motion graphics of the attached video, that instead of weather, uses analyzed and learned real time open
> source flight and airplane data to process and transform and generate midi information, make it extremely accurate
> and in depth visually and how it processes the midi, call it something and make the app and vst, make it work on mac
> windows and linux, test it, then commit it and push it. open it when you're done.

(typing slips corrected; the attached screen recording was the design reference)

## 2026-12-03 — v1.1.0

> make everything dark themed

> credit the original artist that made that post in the github somewhere

## 2026-12-03 — v1.2.0

> add features to the plugin that autechre would use and that mark fell, gabor lazar or kindohm would use, reference
> the autechre dissertation i have linked you in the past for info on that. and reference the farkmell m4l device i
> made for features as well.

> test all when done.

## 1.2.1 (2026-12-03)
- Same as 1.2.0 (lanes mode); fixes the release builds: no link-time optimisation on Linux (the link ran out of memory), and the Windows host check reads the Release plug-ins.

## 1.2.2 (2026-12-03)
- Same as 1.2.0/1.2.1; the Windows host check now reads the Release plug-ins explicitly (Visual Studio makes empty folders for every configuration).

## 1.3.0 (2026-12-03)
> can you analyze the music in this foler [Mark Fell, Multistability], i think you can figure out whats happening with the midi effects from listening, also i beleiave secodn woman uses k devices plugins https://k-devices.com/products/?filter_tool-type=midi can you take what makes sense from these two references and add them as midi effects, or implemn them somehow into the luftlinie plugin/app? then updat the pdf manual and video manual and commit and push it and build it. and test it. etc.

> look at the k devices manuals and readmes and plugn screenshots to figure out how they work, just add what makes sense not everything

> everything you add still needs to interface adn be influenced by the real time flight information like the rest of the plugin.

> make a pdf manual

- Lanes: **Warp to nearest** (DRIV's phase distortion, centred on the nearest aircraft's bearing), **Squeeze by crowd** (ESQ's Compress, as far as the knob in a crowded sky), **Durations by aircraft** (MOOR / Twistor durations 25-400 % with Length Lock, picked by the nearest aircraft's identities).
- Both plug-ins: **Memory** (TATAT's Liv-Mem), a 1-8 bar loop of what went out, renewed when a new aircraft becomes the nearest (Lotse: the focus aircraft).
- 1.3.1: the lanes page's durations row no longer runs into the memory strip; durations read as step multiples; the memory strip spreads its marks over the whole loop. (1.3.0 was tagged but never built.)
