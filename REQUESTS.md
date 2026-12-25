# Requests

What was asked for, in the words it was typed.

## 2026-12-25 — v1.5.1

> i see that you made luftline.amxd but the luftline vst that shows up in ableton still shows up as an audio generator or
> midi insttumrnt and does not send midi information on that track, fix that

> luftline should have nothing to do with max at all, i want it to be just a vst/vst3 and au that i can place on a track
> in any daw and it just generates midi out. delete and dont worry about the amxd device.

> okay, you can keep the max for live device just for ableton, and make sure you add the documentation for it on the
> github when you push it, and test and make sure it works in ableton before committing and pushing. you were righjt, it
> seems like jsut for ableton the amxd is a good idea, but make sure it sends midi in the other daws in the way that a
> normal midi plugin would.

> when you are finished, commit, push, update the pdf manual, update the readme, update the github page with the
> documentation etc, then release.

> make sure the plugin is polyphonic as well. i beleive it is already.

> test the different midi modes the plugin has as well.

- The Max for Live devices stay, for Ableton Live only. Everywhere else the VST3 and Audio Unit are the MIDI plug-ins.
- Tested in Live 12.4.17: Luftlinie, and Luftlinie into Lotse, on one track; the VST3 feeding a second track.
- *follow* was not polyphonic when aircraft flew at the same height: they shared one note. Now each has its own.
- Closing a plug-in no longer waits for a slow flight-data server (it could take 8 seconds), and a saved set asks for
  its own place first instead of London.
- `HostCheck --modes` plays every mode, channel setting and Lotse effect on the real plug-ins, also in the build.
- README and manual: Ableton Live step by step, with and without Max for Live, and the other DAWs.

## 2026-12-25 — v1.5.0

> right now its confusing how the app/vst/vst3/au wwork. I want luftline by itself to be an app that does not generate
> any audio at all, and just sends midi information. lotse is the app that processes midi information. right now there
> are issues with ableton and other apps even showing luftline on their vst/au list, and when it does and a drag it onto
> a track it is saying its an audio instrument that sends audio out of it, i only want it to send midi. plan out a todo
> on how you will fix this. fix this, test, commit and push.

> ists still showing up as an audio generator and not a midi generator in ableton.

> both need to be midi generators/processors.

> can you make sure it is extreemly easy to install and the app doesnt need ermission from mac to open, make sure mac
> doesnt think that its malware. i want the installation process to be as easy as possible for people finding my githib,
> aside from the homebrew installation i dont want anyone to have to paste anything else in terminal.

- Max for Live devices for both: Live files every VST3 as an instrument or audio effect, so these are the way to be a
  MIDI effect there. `m4l/build.py` writes them.
- Installers for Mac, Windows and Linux; the Mac and Windows ones also put the devices in Live's User Library.
- Developer ID signing and notarisation are ready in the build, waiting for the certificates. Until then macOS wants one
  approval, for the installer.
- The Contrail voice is gone from the code (the 1.4.0 batches below had not been carried out), with *level* and *air*.
- Luftline MIDI is gone: Luftlinie is that now. Two products, Luftlinie and Lotse, both without audio.
- VST3 category `Instrument` on both, because Live lists nothing else; a silent stereo output only inside Live, which
  won't load a VST3 without one. AU type MIDI effect.
- HostCheck fails on any audio, and runs a second time as a host named Live.
- README and manual: which version to use, and how, in Live, Logic, REAPER and as an app.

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
