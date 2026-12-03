# ProVoc · PV-66 Vocal Laboratory

A vocal multi-effects processor plug-in (AU / VST3) and standalone app for Mac and Windows.
Its feature set follows the Hotone VOCLAS (firmware 1.0.3 manual, effect list and MIDI list).
The interface is an original 1960s skeuomorphic design.

## Signal flow
```
MIC ─ Mic Gain/+20dB ─ Gate ─ Anti-FB ─ De-Esser ─ Vocal Pre-EQ ─ EQ ─ COMP ─ MORPH ─ HARMONY ─ BOOST ─ DOUBLE ─ FX ─ DELAY ─┐
INST ─ Gain/Type ─ Gate ─ Anti-FB ─ Inst EQ ─ INST (amp/acoustic) ─ INST FX ─────────────────────────────────────────────────┤
                                                                     RVB BUS (shared, Vocal RVB / Inst RVB sends) ───────────┤
                                                       Output routing ─ LOOPER (90 s) ─ Global EQ ─ Preset Volume ─ OUT
```

## Modules and algorithms
| Module | Algorithms |
|---|---|
| EQ | Para EQ, Graphic EQ (10-band) |
| COMP | Basic Compressor, Comprosso, Squeezer, 76 Comp, 2A Comp |
| MORPH | AT-Tune (Scale / Shift / Fix Note), MIDI Vocal, Vocoder, Talkbox, Vocal Synth, Sample Synth (8 instruments), Khoomei, Robot, Monster |
| HARMONY | 3 voices (Scale / Shift / Fixed), interval, formant, pan, low, high, level, mix, humanize, 16 harmony presets |
| BOOST | Satisfaction, Forest Boost, Beefy Boost, Grand Driver, Super Drive, Bend Fuzz, Plustortion |
| DOUBLE | Stereolizer, Modern Stereolizer, Aozora Chorus, REEL, 80s Detune |
| FX | Liquid, 3D Chorus, Pulser, Grand Vibrato, Flanger, 90 Phaser, Custom Trem, Rotary, Minivibe, Helicopter, Vocal Wah, Path Filter 4/8, Pattern Filter, LFO Filter, Telephone, Bit Krusher, Mic Lab |
| DELAY | Pure, Analog, Tape S, Tape M, Ping-Pong, BBD S, Multitap Echo, Tremolo, Ambience 1/2, Infidelay 1/2, Lo-Fi, Sweep, 2290 Ducker, Glitch, Icy, Ring, Stutter (with Trail) |
| RVB BUS | Room, Studio, Hall, Plate, Spring, Church, Shimmer, Velvet Verb, Swell (with Trail) |
| INST | Acoustic Refiner, Clean, Crunch, Overdrive, Hi-Gain, Bass amp (auto cab), Keys/Line |
| INST FX | All FX algorithms; Vocal Wah follows the singer's voice |

Key Control: **Scale** (Major, Minor, Melodic Minor, Pentatonic, Blues, Chromatic × 12 keys), **Auto** (key detection), **INST** (chord detection from the instrument), **MIDI** (chords from MIDI notes).
Also included: SNAP (second set of module switches), Preset/Control footswitch modes, tap tempo, host tempo sync, tuner/talk mode, 90-second looper with overdub undo/redo, mixer page, EXP pedal with 4 targets, 8-band Global EQ, 100 factory presets (F001–F100), 200 user presets (U001–U200), 100 song lists, and the device's MIDI CC map.

## Using it
* **Logic / Ableton / Reaper:** insert ProVoc on a vocal track. Send a guitar or keys track into the side-chain to use it as the instrument (vocoder/talkbox carrier, INST key mode). Send MIDI to it for MIDI Vocal or MIDI harmony.
* **Standalone:** input 1 = microphone, input 2 = instrument (SETUP › I/O › Input Routing).
* Pitch processing adds 21 ms of latency (11 ms in Low Latency mode). The latency is reported to the host for compensation.

## Building
GitHub Actions builds the Mac `.dmg` (AU + VST3 + app, universal) and the Windows installer `.exe` (VST3 + app) on every push.
To build locally: `git clone --branch 8.0.15 https://github.com/juce-framework/JUCE` into `JUCE/`, then run `cmake -B build && cmake --build build --config Release`.
