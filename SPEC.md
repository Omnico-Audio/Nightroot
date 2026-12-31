# Nightroot design spec

Condensed from the 50 reports in the research folder. Numbers in brackets are report numbers. **Simulated** means measured on our own renders; **judgement** means nobody has confirmed it by ear.

## Decisions that shape the sound
| Decision | Why | Basis |
|---|---|---|
| The kick ends before the bass starts; length is solved from tempo, root and pattern | Overlap with the wrong phase shifts the first bass note by several dB [03, 22, 45] | Sourced, simulated |
| One kick length per pattern | A length per hit makes the sub jump up to 9 dB in syncopated patterns [13] | Simulated |
| The kick sweep is trimmed so its phase meets the first bass note | Tempo or root changes otherwise break the alignment [01, 21, 28, 41] | Simulated |
| Bass = clean sine sub + separate mid layer | FM or drive on the whole bass moved the low end 4-9 dB between notes [09, 10] | Simulated |
| Darkness never touches the sub | Halving a single-path cutoff cost 5.5 dB of sub [45] | Simulated |
| Straight timing by default, no random humanise | Studies mostly rate quantised timing as high or higher [16] | Papers |
| Root on nearly every note; moves are rare and favour the flat second | Every usable source starts from one repeated note [17] | Sourced, amounts judgement |
| 84-93% of bars stay unchanged | 87% of bars in a corpus of 1,515 psytrance bass lines match the line's commonest bar [18] | Corpus of MIDI-pack loops |
| Kick and sub mono; width on the mid only | Measured hi-tech and full-on releases are mono below 150 Hz [25] | Sourced |
| No ducking and no bus limiter | Kick and bass alternate, so neither is needed [22, 24] | Simulated |

## Signal path
Kick: swept sine, harmonics generated directly from its phase, click table, gate last.
Bass sub: sine + harmonics 2-4 + Translate harmonics, soft clip, envelope.
Bass mid: saw/FM/noise, 24 dB ladder, drive at 2x, low-pass, high-pass at twice the root, envelope, then width and room.
Sum: bass peaks capped just under the kick, output level, safety clip.

## Style defaults (sound values are judgement)
| | Dark / Forest | Hi-tech | Zenonesque | Twilight |
|---|---|---|---|---|
| Tempo used without a host | 150 | 188 | 135 | 148 |
| Main grid | KbBB, K.BB | KbBB, KbB | K.B- | KbBB, KbBB..K.BB |
| Root | F#1 | G#1 | F1 | G1 |
| Mid cutoff | 110 Hz | 150 Hz | 85 Hz | 150 Hz |

## Changed after the red team and fact check [49, 50]
First kick after loading was 14 dB quiet; level depended on edit history; presets switched mid-bar; Translate cancelled a body harmonic; the saw's attack came 5-12 ms late; bass peaks stood above the kick; harmonics 2 and 3 raised 3-4.5 dB because 23 of 28 presets were thinner than real tracks at 100-150 Hz. My own final check found Darkness nearly inaudible; it now also covers the kick's sweep, the upper sub harmonics and the attack layer, and removes 5-11 dB above 2 kHz with the sub unchanged. Added: four pattern slots, fill, mutes, Morph.

## Known gaps
- Nobody has listened. Every sound value needs your ears.
- No Mac build or DAW run yet; pluginval and auval are in the GitHub action, not yet run.
- No named dark, forest, hi-tech or zenonesque producer was found publishing kick or bass settings. No released track was transcribed.
- Kick, bass and automatic phase lock already exist in other products (Code Chaos Kick+Bass Engine, PsyLab Pro) [41, 42].
- Kick drive does not yet change over the first 20 ms (the "attack drive" in the presets is unused).

## Version 0.2: producer study (research2/)
Three agents studied Smilk, Dash Glitch and Grouch from public interviews, videos and track data. None publishes kick or bass settings; Dash Glitch's videos were the most concrete source. New controls, all acting on the bass mid layer or the kick, never on the kick/bass spacing:
- Pitch per step ({+7}, {~-2} in patterns) with Slide time; Sub follows keeps big moves and the note after a kick out of the sub.
- Sub punch (Dash Glitch: short sub under legato mids); Hand-off (notes without sub; the kick is solved to the first note with sub).
- Kick attack, body dip, quiet kicks (k).
- Talk (beat-synced wobble in each note), Motion (3-16 step brightness cycle against the bar), Morph length up to 128 bars.
- Push per sixteenth; Answer moves on the 2nd and 3rd notes of beats; tempo-synced Echo on the stereo sides only.
- Nine new presets with original names. None has been listened to.

## Version 0.3: hypnotic techno, trance and polymeter (research3/)
Twelve agents studied Hypnus, Prologue, Semantica, Spazio Disponibile, Stroboscopic Artefacts, Northern Electronics, Geophone, Edit Select and Midgar, the artists named with them, and Shpongle, Simon Posford and his circle. Nobody publishes kick or bass settings; the most useful first-hand statements were Mike Parker's (bass patterns in 3, 5 and 7 over a 4/4 kick), Anthony Linell's (non-4/4 meters on purpose), Posford's (separate loops per desk channel, faded in and out) and Varg's (a clean sub under a filtered upper layer). Tempos were mostly machine estimates. See research3/SYNTHESIS.md.
- **Cycle** (Sequence tab): the bass notes of the first N sixteenths of the pattern loop from the song start (N = 3..32) while the kick stays on the bar. A cycle note that would come closer after a kick than the home pattern ever does is left out, so the kick length never changes. Tested on 13,000 random bars at every length, swing, push and hand-off.
- **Holds across beats**: `-` now carries a note over a beat line (not over a kick or rest), for long notes in half-time and kick-less beats.
- **Chance**: `{?40}` plays a note in 40% of bars, the same bars every time; combines as `{~+5?40}`. Step menu: Plays.
- **Rumble** (new tab): the kick through a long sparse low-passed tail and a drive, silent while the kick sounds, under every sub note and in gaps under 40 ms. Measured share of rumble energy under kick or bass: under 0.2%.
- **Tempo** from 70 BPM. **Hypnotic** style with very few phrase edits; six presets with original names. None has been listened to.
- Not done: bar lengths other than four beats (3/4, 5/4, 6/4), a half-time switch, a low tom voice, a band-pass bass filter, layer on/off cycles over many bars.
- The 37 earlier presets render bit for bit as in 0.2.

## Version 0.4: four-operator FM
Modelled on the operator section of Ableton's Operator, for the kick body and the bass mid layer. One voice (Source/dsp/Fm.h, mirrored in web/engine.js) runs both at twice the host rate. tools/gen_fm.py holds the one list of controls.
- Eleven routings; sine (also 8 and 4 bit), saw, square, triangle, noise; Coarse 0.5-48, Fine, Fixed 10-8000 Hz; feedback on every operator; envelopes with free or beat-synced loops; filter (low 12/24, high, band, notch) with envelope; LFO (Hz, key-tracked or tempo, up to 2 kHz) to pitch per operator and to FM depth, volume or filter.
- **Kick:** operators follow the kick's own sweep, so a whole-number operator keeps the body's phase and Phase lock still holds (tested to one sample). Releases finish when the kick ends, so no setting runs the kick into the bass (tested on 60 random settings). Click, Drive, Zap trim, length and the macros still apply.
- **Bass:** operators replace saw and growl and pass the bass filter, drive and high-pass. The sub stays a clean sine.
- Darkness lowers FM depth, tone and filter; Depth raises the sustain of heard kick operators.
- Tests: every routing against its written-out formula, sidebands against Bessel functions. The 43 earlier presets render bit for bit as in 0.3. Extreme feedback is chaotic, so there the browser and the plugin drift apart sample by sample while sounding alike.
- Not in it: drawn waveforms, stereo Spread, separate initial and peak envelope levels, an LFO envelope, an End level for pitch and filter.
- Six FM presets with original names. None has been listened to.

## Version 0.5: shaping sections and separate outputs
- `Source/dsp/Shape.h` holds one plan per note (filter, amp ADSR, pitch envelope), shared by kick and bass. With all sections off the 49 presets render bit for bit as in 0.4.
- Kick: the filter covers the whole kick, click included; the closing gate comes after it, so nothing rings into the bass. The release always finishes at the kick's end. The phase lock integrates the pitch envelope numerically and corrects for the filter's phase shift at the root.
- Bass: a filter type other than Original replaces the ladder. The sub is never filtered. It follows the amp ADSR by default and the pitch envelope only on request.
- Outputs: Main, Kick, Bass. Kick + Bass = Main before the safety limiter. Split outputs removes a part from Main only while the host has that part's bus switched on, so a host that leaves the buses off never goes silent. JUCE's AU wrapper enables every bus at load, so there the switch always acts; it is off by default.
- Tests: `tests/shape_tests.cpp`, the bus test in `tests/plugin_tests.cpp`, and three active buses in `tests/host_smoke.cpp`.
