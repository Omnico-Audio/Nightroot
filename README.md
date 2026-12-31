# Nightroot 0.5

A kick and bass groove instrument for dark psytrance and hypnotic 4/4 techno. It makes nothing else.

## Build it on a Mac
1. Install Xcode (App Store) and open it once. Install CMake (cmake.org, or `brew install cmake`).
2. Double-click `build-mac.command`. If macOS refuses, open Terminal, type `bash `, drag the file in and press Return.
3. Rescan plug-ins in your DAW. Nightroot appears as an instrument (VST3 and AU).

The first build downloads JUCE 9.0.7 from GitHub and takes several minutes.
No Mac at hand: push this folder to a GitHub repository and run the "macOS plugin" action.

**Download:** a ready-made Mac build (VST3 and AU, Apple Silicon and Intel) is on the Releases page. It is not notarised, so macOS blocks it until you clear the quarantine flag: `xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Nightroot.vst3` (same for `Components/Nightroot.component`).

**Windows:** a 64-bit VST3 is on the same page. Unzip it and copy the `Nightroot.vst3` folder to `C:\Program Files\Common Files\VST3`, then rescan plug-ins. It is not code-signed.

**Status:** the Mac build passes the unit tests, auval and pluginval on GitHub. It has not been tried in a DAW yet.

## Use it
- Load it on an instrument track and press play. It follows the DAW's tempo and position; no MIDI is needed. **Preview** plays while the DAW is stopped. If a DAW stays silent, put an empty MIDI clip on the track.
- **Darkness** removes light and never touches the sub. **Depth** adds sustained low end.
- **Kick into bass**: left shortens the kick, centre stops it just before the bass, right lets the tail become the first bass note.
- Click steps: full, soft, ghost, rest. Right-click: pitch, slide, chance (Plays), octave, hold, triplets, thirty-seconds. Holds can cross a beat line.
- **Cycle** (Sequence tab) loops the bass notes of the first N sixteenths against the bar, for 3, 5 or 7 against four. The kick never shortens for it.
- **Rumble** (its own tab) adds a low rumble made from the kick, only in the gaps between kick and sub.
- **Kick FM** and **Bass FM** (own tabs): four operators each, eleven routings, for the kick body and the bass mid layer. **FM amount** fades them in. Filled operators are heard; the others bend the one they point to. Every operator has its own wave, tuning (Coarse, Fine or Fixed in Hz), level, feedback, phase, envelope with loop, and accent response. Each tab also has a filter and an LFO; the bass has a pitch envelope.
- The **Kick** and **Bass** tabs have four sections each: Sound, **Filter** (low, high, band, notch, with its own ADSR), **Amp** (ADSR) and **Pitch** (Start, Attack, Peak, Decay, Sustain, Release, End). All are off at first, so presets sound as before. Knobs that a section replaces are dimmed. The kick still ends before the bass and still meets it in phase. The clean sub is never filtered; two **Sub follows** knobs decide whether it takes the bass amp and pitch envelopes.
- **Separate outputs:** besides the main output there are stereo outputs named **Kick** (with the rumble) and **Bass** (with room and echo). They are off until you switch them on in the DAW. The main output keeps the full mix; **Split outputs** (Mix tab) removes each part from it once that part's own output is on. Turn it on only after you've routed the outputs: some hosts, and the AU version always, count the outputs as on even when nothing listens to them, and then the main output goes silent.
  - Ableton Live: load Nightroot on a MIDI track. Add two audio tracks, set Audio From to that MIDI track, pick Kick on one and Bass on the other in the chooser below, and set Monitor to In.
  - Logic: choose the multi-output version of the instrument, then press + on its channel strip in the Mixer for each extra output.
- **A B C D** are four patterns. Automate Pattern, Fill, Mute kick and Mute bass to arrange a track. Pattern and preset changes wait for the bar line.
- **Drag MIDI** gives 8 bars of kick and bass, variations included.
- Output is -6 dB by default, and kick plus bass are already dense. Compress and limit with care.

## Tests
`cmake -S . -B build -DJUCE_DIR=/path/to/JUCE && cmake --build build && ctest --test-dir build`

## Licence
JUCE is either AGPLv3 (publish your source if you distribute the plug-in) or commercial. Building it for yourself needs neither decision. See juce.com before you distribute it.
