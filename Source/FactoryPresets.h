// 100 factory presets (F001-F100) written in a tiny text format:
//   Name|module=Model{Param=value,...}|...|key=Mode:Key:Scale|tempo=bpm|snap=mod,mod
// Listed modules are switched on, all others off. Values are real units / choice labels.
#pragma once
#include <juce_core/juce_core.h>

namespace provoc
{
inline const juce::StringArray& factoryPresetSpecs()
{
    static const juce::StringArray s {
        // ---- natural & studio vocals --------------------------------------------------------
        "Studio Lead|eq=Para EQ{Band 1=220,Gain 1=-2.5,Band 3=3200,Gain 3=2,Hi Gain=2}|comp=2A Comp{Threshold=50,PostGain=5}|morph=AT-Tune{Speed=55,Freedom=25}|delay=Pure Delay{Mix=12,Sync=1/4,Feedback=20}|rvb=Plate{Level=22,Decay=1600}|snap=delay,rvb",
        "Warm Ballad|eq=Para EQ{Band 1=180,Gain 1=2,Band 4=9000,Gain 4=-2}|comp=2A Comp{Threshold=55}|delay=Analog Delay{Mix=15,Sync=1/4.}|rvb=Hall{Level=32,Decay=2800}",
        "Pop Shine|eq=Para EQ{Band 3=4000,Gain 3=3,Hi Gain=4}|comp=76 Comp{PreGain=22}|morph=AT-Tune{Speed=30,Freedom=15}|double=Modern Stereolizer{Width=40}|delay=Ping-Pong{Mix=14,Sync=1/8}|rvb=Plate{Level=25}",
        "Intimate|eq=Para EQ{Band 1=150,Gain 1=-3}|comp=Basic Compressor{Threshold=-26,Ratio=3}|rvb=Room{Level=18,Decay=700}",
        "Radio Ready|eq=Graphic EQ{125Hz=-2,2kHz=2,4kHz=3,8kHz=2}|comp=76 Comp{PreGain=26,Ratio=8:1}|boost=Satisfaction{Saturation=25}|rvb=Studio{Level=15}",
        "Live Rock Vox|eq=Para EQ{Band 2=900,Gain 2=2}|comp=Squeezer{Threshold=-22}|delay=Tape Delay S{Mix=18,Sync=1/8.}|rvb=Room{Level=20}",
        "Acoustic Set|comp=2A Comp|delay=Analog Delay{Mix=12,Sync=1/4}|rvb=Hall{Level=28}|inst=Acoustic Refiner|key=INST:C:Major",
        "Jazz Club|eq=Para EQ{Hi Gain=-3}|comp=2A Comp{Threshold=40}|rvb=Room{Level=24,Decay=1100}",
        "Soul Singer|eq=Para EQ{Band 1=300,Gain 1=1.5}|comp=Comprosso{Sustain=45}|delay=Analog Delay{Mix=16,Sync=1/4.}|rvb=Plate{Level=30,Decay=2200}",
        "Gospel Hall|comp=2A Comp|harm=Gospel Wide{Mix=45}|rvb=Church{Level=35,Decay=4200}",
        "Podcast Voice|eq=Para EQ{Band 1=120,Gain 1=-4,Band 3=3000,Gain 3=2}|comp=Basic Compressor{Threshold=-28,Ratio=4,Output=6}",
        "Vintage 50s|fx=Mic Lab{Mic Type=Ribbon 44}|comp=2A Comp|delay=Tape Delay S{Mix=25,Time=110,Feedback=15}|rvb=Spring{Level=25}",
        "Breathy Pop|eq=Para EQ{Hi Gain=5}|comp=76 Comp|double=Aozora Chorus{Depth=25}|rvb=Plate{Level=35,Decay=3000}",
        "Big Chorus Vox|comp=76 Comp|double=Stereolizer{Width=55}|harm=3rd + 5th Above{Mix=40}|delay=Ping-Pong{Mix=15,Sync=1/8}|rvb=Hall{Level=30}|snap=harm,double",

        // ---- pitch correction & electronic ---------------------------------------------------
        "Hard Tune|comp=76 Comp|morph=AT-Tune{Speed=0,Freedom=0}|delay=Pure Delay{Mix=15,Sync=1/8}|rvb=Plate{Level=22}|key=Scale:A:Minor",
        "Soft Tune|comp=2A Comp|morph=AT-Tune{Speed=60,Freedom=30}|rvb=Plate{Level=20}",
        "Trap Melodic|comp=76 Comp|morph=AT-Tune{Speed=5,Freedom=5}|double=Stereolizer{Width=40}|delay=Ping-Pong{Mix=22,Sync=1/8.}|rvb=Hall{Level=25}|key=Scale:C#:Minor",
        "Afro Tune|morph=AT-Tune{Speed=12,Freedom=10}|fx=Liquid{Mode=II}|delay=Pure Delay{Mix=18,Sync=1/8}|rvb=Plate{Level=20}|key=Scale:F:Major",
        "Robot Pop|morph=AT-Tune{Speed=0,Freedom=0,Formant=20}|fx=Bit Krusher{Mix=25,Krush=20,Bit=10}|delay=Pure Delay{Mix=20,Sync=1/16}",
        "Octave Drop|morph=AT-Tune{Mode=Shift,Shift=-12}|comp=Basic Compressor|rvb=Room{Level=15}",
        "Chipmunk|morph=AT-Tune{Mode=Shift,Shift=12,Formant=60}",
        "Deep Formant|morph=AT-Tune{Mode=Shift,Shift=0,Formant=-70}|rvb=Room{Level=15}",
        "Fixed Drone|morph=AT-Tune{Mode=Fix Note,Note=A,Octave=3,Speed=0}|rvb=Hall{Level=35}",
        "Auto Key Tune|morph=AT-Tune{Speed=15}|rvb=Plate{Level=20}|key=Auto:C:Major",
        "Blues Tune|morph=AT-Tune{Speed=25,Freedom=35}|boost=Grand Driver{Gain=20}|rvb=Spring{Level=25}|key=Scale:E:Blues",
        "Pentatonic Hook|morph=AT-Tune{Speed=8}|delay=Ping-Pong{Mix=25,Sync=1/8}|key=Scale:G:Pentatonic",
        "Electro Glide|morph=AT-Tune{Speed=40,Freedom=0}|fx=Path Filter 8{Sync=1/16}|delay=Pure Delay{Mix=20,Sync=1/8}|rvb=Hall{Level=20}",
        "Formant Flip|morph=AT-Tune{Mode=Shift,Shift=-5,Formant=50}|double=REEL",

        // ---- harmony ------------------------------------------------------------------------
        "3rd Up Harmony|comp=2A Comp|harm=3rd Above{Mix=45}|rvb=Plate{Level=25}",
        "3rd Down Harmony|comp=2A Comp|harm=3rd Below{Mix=45}|rvb=Plate{Level=25}",
        "5th Up Harmony|harm=5th Above{Mix=40}|rvb=Plate{Level=25}",
        "Duet 3+5|comp=2A Comp|harm=3rd + 5th Above{Mix=50}|rvb=Hall{Level=25}",
        "Around The Lead|harm=3rd Above + Below{Mix=50}|rvb=Hall{Level=25}",
        "Triad Stack|morph=AT-Tune{Speed=40}|harm=Triad Stack{Mix=55}|rvb=Hall{Level=28}",
        "Low Triad|harm=Low Triad{Mix=50}|rvb=Hall{Level=28}",
        "Octave Choir|harm=Octaves{Mix=45}|double=Aozora Chorus{Depth=30}|rvb=Church{Level=30}",
        "Unison Thick|harm=Unison Choir{Mix=40,Humanize=70}|rvb=Plate{Level=20}",
        "Gospel Wide|harm=Gospel Wide{Mix=55,Humanize=40}|rvb=Church{Level=32}",
        "Full Choir|harm=Full Choir{Mix=60,Humanize=55}|rvb=Church{Level=40,Decay=5000}",
        "Power Fifths|harm=Power 5ths{Mix=45}|boost=Grand Driver{Gain=30}|rvb=Room{Level=20}",
        "Guitar Harmony|harm=3rd + 5th Above{Mix=45}|rvb=Plate{Level=25}|inst=Clean Amp|ifx=Liquid|key=INST:C:Major",
        "Guitar Choir|harm=Triad Stack{Mix=50}|rvb=Hall{Level=30}|inst=Acoustic Refiner|key=INST:C:Major",
        "MIDI Harmony|harm=Triad Stack{Mix=55}|rvb=Plate{Level=25}|key=MIDI:C:Major",
        "4ths & Octave|harm=4th + Oct{Mix=45}|rvb=Hall{Level=25}",
        "6th Sweet|harm=6th Above{Mix=40}|rvb=Plate{Level=25}",
        "Doo-Wop|fx=Mic Lab{Mic Type=Tube 47}|harm=Low Triad{Mix=50}|delay=Tape Delay S{Mix=18,Time=120}|rvb=Spring{Level=25}",
        "Ethereal Stack|morph=AT-Tune{Speed=50}|harm=Full Choir{Mix=50}|rvb=Shimmer{Level=40,Shimmer=40}",
        "Harmony Snap|comp=2A Comp|harm=3rd Above{Mix=45}|rvb=Plate{Level=25}|snap=comp,rvb",

        // ---- morph / creative -----------------------------------------------------------------
        "Vocoder Classic|morph=Vocoder{Mode=Classic,Carrier=INST}|rvb=Plate{Level=20}|inst=Keys / Line",
        "Vocoder Internal|morph=Vocoder{Mode=Classic,Carrier=Internal}|delay=Pure Delay{Mix=15,Sync=1/8}|rvb=Plate{Level=20}",
        "Vocoder Choir|morph=Vocoder{Mode=Choir,Carrier=Internal}|double=Aozora Chorus|rvb=Hall{Level=30}",
        "MIDI Vocoder|morph=Vocoder{Mode=Bright,Carrier=MIDI}|rvb=Plate{Level=25}",
        "Talkbox Funk|morph=Talkbox{Carrier=Internal,Clarity=70}|boost=Grand Driver{Gain=25}|rvb=Room{Level=15}",
        "Talkbox Guitar|morph=Talkbox{Carrier=INST}|inst=Crunch Amp",
        "MIDI Vocal Pad|morph=MIDI Vocal{Mix=100,Width=80,Speed=30}|rvb=Hall{Level=35}",
        "MIDI Vocal Lead|morph=MIDI Vocal{Mix=100,Monophony=ON,Speed=15}|delay=Ping-Pong{Mix=20}|rvb=Plate{Level=20}",
        "Saw Singer|morph=Vocal Synth{Osc=Saw,FC=1800}|delay=Ping-Pong{Mix=20,Sync=1/8}|rvb=Plate{Level=20}",
        "Square Bass Voice|morph=Vocal Synth{Osc=Square,Octave=-1,FC=900}",
        "SuperSaw Hook|morph=Vocal Synth{Osc=SuperSaw,FC=4000,Q=20}|double=Stereolizer|rvb=Hall{Level=25}",
        "Strings Voice|morph=Sample Synth{Type=Strings}|rvb=Hall{Level=35}",
        "Brass Voice|morph=Sample Synth{Type=Brass}|rvb=Room{Level=20}",
        "Flute Voice|morph=Sample Synth{Type=Flute,Octave=1}|rvb=Hall{Level=30}",
        "Organ Voice|morph=Sample Synth{Type=Organ}|fx=Rotary|rvb=Room{Level=20}",
        "Choir Voice|morph=Sample Synth{Type=Choir}|rvb=Church{Level=35}",
        "E.Piano Voice|morph=Sample Synth{Type=E.Piano}|fx=Custom Trem{Depth=40,Rate=4}|rvb=Room{Level=20}",
        "Bass Voice|morph=Sample Synth{Type=Bass,Octave=-1}",
        "Bell Voice|morph=Sample Synth{Type=Bell,Octave=1}|delay=Ping-Pong{Mix=30}|rvb=Shimmer{Level=35}",
        "Khoomei|morph=Khoomei|rvb=Hall{Level=30}",
        "Robot Voice|morph=Robot{Note=C,Octave=3,Metal=50}|fx=Bit Krusher{Mix=20}",
        "Monster|morph=Monster{Pitch=-10,Formant=-60,Growl=50}|rvb=Room{Level=15}",

        // ---- effects & lo-fi -----------------------------------------------------------------
        "Telephone Line|fx=Telephone{Noise=25,Shake=20}|delay=Lo-Fi Delay{Mix=15}",
        "Megaphone|boost=Plustortion{Gain=30}|fx=Mic Lab{Mic Type=Bullet}",
        "Lo-Fi Bedroom|fx=Bit Krusher{Mix=40,Krush=30,Bit=9}|delay=Lo-Fi Delay{Mix=20}|rvb=Room{Level=20}",
        "Dub Echo|delay=Tape Delay M{Mix=35,Sync=1/4.,Feedback=60}|rvb=Spring{Level=25}",
        "Slapback|delay=Tape Delay S{Mix=30,Time=110,Feedback=10}|rvb=Spring{Level=15}",
        "Ambient Wash|delay=Ambience 1{Mix=35,Feedback=55}|rvb=Shimmer{Level=45,Decay=6000,Shimmer=55}",
        "Infinite Space|delay=Ambience 2{Mix=35,Feedback=60}|rvb=Swell{Level=50,Decay=8000}",
        "Icy Echoes|delay=Icy Delay{Mix=35,Feedback=45}|rvb=Hall{Level=30}",
        "Glitchy|delay=Glitch Delay{Mix=40,Latch=70,Cut=40}|fx=Bit Krusher{Mix=20}",
        "Stutter Gate|delay=Stutter{Stut=OFF,Gate=ON,GateRate=1/16}",
        "Tape Stop|delay=Stutter{Stut=OFF,Stop=ON,StopTime=800}",
        "Psychedelic|fx=90 Phaser{Rate=0.4}|delay=Tape Delay S{Mix=25,Sync=1/4.}|rvb=Spring{Level=30}",
        "Leslie Vox|fx=Rotary{Bass Speed=0.8,Horn Speed=6.5}|rvb=Room{Level=15}",
        "Wah Voice|fx=Vocal Wah{Sense=70}|delay=Pure Delay{Mix=15}",
        "Filter Sequence|fx=Path Filter 4{Sync=1/8}|delay=Ping-Pong{Mix=20,Sync=1/8}",
        "Ring Mod Echo|delay=Ring Delay{Mix=30,Ring Freq=400}",
        "Ducking Delay|delay=2290 Ducker{Mix=35,Sync=1/4,Feedback=40}|rvb=Plate{Level=20}",
        "Fuzz Vox|boost=Bend Fuzz{Fuzz=55}|delay=Analog Delay{Mix=20}",
        "Overdrive Vox|boost=Super Drive{Gain=45}|rvb=Room{Level=20}",

        // ---- singer-songwriter / instrument ---------------------------------------------------
        "Strum & Sing|comp=2A Comp|rvb=Hall{Level=25}|inst=Acoustic Refiner{Body=55}|key=INST:C:Major",
        "Clean Guitar Duo|comp=2A Comp|rvb=Plate{Level=22}|inst=Clean Amp|ifx=Liquid{Mode=I}",
        "Crunch Band|comp=76 Comp|rvb=Room{Level=20}|inst=Crunch Amp|ifx=Custom Trem{Depth=0}",
        "Rock Guitar Vox|comp=Squeezer|delay=Tape Delay S{Mix=15}|rvb=Room{Level=20}|inst=Overdrive Amp",
        "Hi-Gain Rig|comp=76 Comp|rvb=Room{Level=15}|inst=Hi-Gain Amp",
        "Voice Wah Guitar|comp=2A Comp|rvb=Plate{Level=20}|inst=Crunch Amp|ifx=Vocal Wah{Sense=60}",
        "Bass & Voice|comp=2A Comp|rvb=Room{Level=18}|inst=Bass Amp",
        "Keys & Voice|comp=2A Comp|rvb=Hall{Level=25}|inst=Keys / Line|ifx=3D Chorus{Mix=30}",
        "Busker|comp=Comprosso{Sustain=40}|harm=3rd Above{Mix=35}|rvb=Room{Level=22}|inst=Acoustic Refiner|key=INST:C:Major|snap=harm",
        "Loop Builder|comp=2A Comp|delay=Pure Delay{Mix=10}|rvb=Plate{Level=20}|inst=Clean Amp",
        "Dry Check|",
    };
    return s;
}
} // namespace provoc
