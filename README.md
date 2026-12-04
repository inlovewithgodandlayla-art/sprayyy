# SPRAY – gun-triggered VOCAL STUTTER (VST3, Windows / FL Studio)

The gun is a visual controller only. SPRAY never generates any audio of its own:
everything you hear is your incoming vocal, chopped, repeated, reversed, pitched and effected.

## Get the plugin (no compiler needed)
1. Upload everything in this folder to your GitHub repo (replace the old files; keep the hidden `.github` folder).
2. Actions tab -> "Build SPRAY VST3" runs automatically -> download artifact **SPRAY-VST3-Windows**, unzip.

## Install
1. Copy the whole `SPRAY.vst3` folder to `C:\Program Files\Common Files\VST3\` (replace the old one; close FL first).
2. FL Studio: Options > Manage plugins > Find installed plugins.
3. Load SPRAY on the mixer insert that carries your vocal (stereo).

## How it works
Hold **TRIGGER** (or hold any MIDI note sent to the plugin, or automate the "Trigger" parameter) and SPRAY:
captures the last slice of your vocal -> repeats it in time with the FL tempo -> each retrigger is a new chop.
Release and it crossfades (~3 ms) back to your untouched vocal. With nothing firing the output is bit-identical to the input.

**FIRE MODE**
- AUTOMATIC – steady tempo-locked chops, fresh vocal grabbed every 4th step.
- RAPID – half-length slices, retriggers twice as fast, grabs fresh vocal every 2nd step.
- RANDOM – random musical step lengths (1/2x ... 2x of the rate), random repeats and reversals.
- FULL SPIN – slices shrink, reversals and pitch variation grow over ~2.5 s while held; gun spins continuously.

**TRIGGER RATE** 1/4 ... 1/64 (host tempo). **CHAOS** = random fresh grabs, grab-point jitter, reverse probability,
saturation drive and echo feedback. **MIX** 0% = untouched vocal, 100% = fully processed.

**Effect modes** (shape the chopped vocal while firing; Ricochet echoes ring out after release)
- SATURATION – tanh distortion on the chops, drive follows CHAOS.
- AUTO PAN – tempo-synced L/R sweep; pan rate 1/1..1/16, DEPTH, SMOOTH or HARD shape.
- RICOCHET – ping-pong echoes of the chopped vocal; time 1/32..1/4 (tempo-synced), decay follows CHAOS.
- PITCH DROP – every repeated slice drops ~1.2-2.5 semitones further (up to 2 octaves). Tape-style varispeed pitch.

Click the gun display for a visual full-spin. All controls are automatable parameters.

## Offline DSP tests
`Tests/test_engine.cpp` tests the engine with synthetic vocals (68 checks):
`cd Tests && g++ -std=c++17 -O2 -I../Source test_engine.cpp -o test_engine && ./test_engine`
