// Every host parameter, in one table. target >= 0: lies over that preset value; -1: read through Live.
#pragma once
#include "dsp/Engine.h"
namespace nr {
struct Knob { const char* id; const char* name; int target; float lo, hi, def; const char* unit; bool log; const char* tip; const char* steps = nullptr; const char* label = nullptr; };   // steps: "a|b|c" labels, or "int"
inline const Knob kKnobs[] = {
 {"macro_dark","Darkness",-1,0,100,50,"%",false,"Removes light from kick and bass: tone, click, bass filter. Never touches the sub."},
 {"macro_depth","Depth",-1,0,100,50,"%",false,"More sustained low end: longer bass body, fuller kick tail."},
 {"seq_into","Kick into bass",-1,-100,100,0,"%",false,"Left: shorter kick, more air. Centre: kick ends just before the bass. Right: tail overlaps and becomes the first bass note."},
 {"bass_pluck","Pluck",p_mid_envOct,0,5,1.5f,"oct",false,"How far the filter opens at each bass note."},
 {"bass_length","Bass length",p_amp_gate,.25f,1,.72f,"x",false,"Length of each bass note as a share of its step."},
 {"seq_roll","Roll",-1,0,200,100,"%",false,"Accent between the soft first bass note and the rest. 0 is flat."},
 {"seq_vary","Vary",p_groove_variation,0,200,100,"%",false,"Chance of a small change at the end of 4, 8, 16 and 32 bars."},
 {"mix_density","Density",p_mix_densDb,0,8,1.5f,"dB",false,"Soft clipping on kick and sub. Thicker, less punch."},
 {"kick_sweep","Sweep depth",p_kick_bodySt,7,36,26,"st",false,"Pitch drop of the kick body."},
 {"kick_speed","Sweep time",p_kick_bodyMs,5,45,16.8f,"ms",true,"How fast the kick reaches its note. The phase lock trims this slightly."},
 {"kick_zap","Zap",p_kick_clickSt,0,72,36,"st",false,"Extra pitch height in the first milliseconds."},
 {"kick_click","Click",p_click_db,-36,-3,-15,"dB",false,"Level of the separate click layer."},
 {"kick_drive","Drive",p_kick_driveDb,0,24,10,"dB",false,"Harmonics in the kick body."},
 {"kick_tone","Tone",p_kick_toneHz,200,8000,700,"Hz",true,"Darkens the kick's harmonics."},
 {"kick_hold","Hold",p_kick_hold,0,.8f,.4f,"x",false,"Share of the kick that stays at full level."},
 {"kick_fall","Tail fall",p_kick_fallDb,0,40,14,"dB",false,"How far the tail drops before it ends."},
 {"bass_cut","Cutoff",p_mid_cutHz,40,800,110,"Hz",true,"Resting filter cutoff of the bass mid layer."},
 {"bass_reso","Resonance",p_mid_reso,0,2.8f,.6f,"",false,"Filter resonance."},
 {"bass_decay","Filter decay",p_mid_decMs,8,400,38,"ms",true,"How fast the filter closes."},
 {"bass_sustain","Sustain",p_amp_sustain,0,1,.35f,"x",false,"Level held after the first decay."},
 {"bass_hollow","Hollow",p_mid_hollow,0,1,.15f,"x",false,"Saw to square."},
 {"bass_fm","Saw / FM",p_mid_pm,0,1,.25f,"x",false,"Mix of plain saw and simple FM growl. The Bass FM tab has the full four operators."},
 {"bass_index","Growl",p_mid_index,0,8,2.5f,"",false,"FM depth."},
 {"bass_dirt","Dirt",p_mid_driveDb,0,30,12,"dB",false,"Drive on the bass mid layer only. The sub stays clean."},
 {"seq_swing","Swing",p_groove_swing,50,62,50,"%",false,"50 is straight. Only moves notes on odd sixteenths."},
 {"seq_drop","Dropouts",p_groove_dropouts,0,200,100,"%",false,"Chance that the kick skips beat 4 at the end of 16 or 32 bars."},
 {"seq_move","Movement",p_groove_movement,0,200,100,"%",false,"Chance that the last bass notes of a phrase leave the root."},
 {"seq_morph","Morph",-1,0,100,30,"%",false,"Slow drift of the growl over several bars."},
 {"mix_sub","Sub level",p_sub_db,-12,3,-3.5f,"dB",false,"Bass fundamental against the kick."},
 {"mix_mid","Mid level",p_mid_db,-36,0,-15,"dB",false,"Bass character layer against the sub."},
 {"mix_translate","Translate",p_sub_translateDb,-30,-9,-21,"dB",false,"Harmonics that let small speakers suggest the sub."},
 {"mix_width","Width",p_width,0,1,.35f,"x",false,"Stereo on the bass mid only. Mono sum is unchanged."},
 {"mix_room","Room",p_room_db,-60,-6,-15,"dB",false,"Short dark room on the bass mid only. Far left is off."},
 {"mix_kick","Kick",-1,-24,6,0,"dB",false,"Kick level."},
 {"mix_bass","Bass",-1,-24,6,0,"dB",false,"Bass level."},
 {"mix_out","Output",-1,-36,0,-6,"dB",false,"Output level."},
 {"mix_trim","Phase trim",-1,-180,180,0,"deg",false,"Offset between kick tail and first bass note. Leave at 0 unless your ears disagree."},
 {"kick_attack","Attack",p_kick_attackMs,.1f,12,.1f,"ms",true,"Softens the start of the kick. Long attacks give a chesty kick with no click."},
 {"kick_dip","Body dip",p_kick_dipDb,0,18,0,"dB",false,"A dip after the transient: click, air, then tail."},
 {"kick_ghost","Quiet kick",p_kick_ghostDb,-24,-3,-9,"dB",false,"Level of quiet kicks (k in the pattern)."},
 {"bass_punch","Sub punch",p_sub_punch,0,1,0,"x",false,"Short sub under longer upper notes."},
 {"seq_push2","Push 2",p_push_p2,-20,20,0,"%",false,"Moves the 2nd sixteenth of every beat, as a share of a sixteenth."},
 {"seq_push3","Push 3",p_push_p3,-20,20,0,"%",false,"Moves the 3rd sixteenth of every beat."},
 {"seq_push4","Push 4",p_push_p4,-20,20,0,"%",false,"Moves the 4th sixteenth of every beat."},
 {"seq_handoff","Hand-off",p_seq_handoff,0,2,0,"",false,"Notes that play without sub, so the kick rings into them.","Off|Soft notes|After kick"},
 {"seq_moves","Moves",p_groove_moveMode,0,1,0,"",false,"Phrase end, or Answer: 2nd and 3rd notes of beats move by +1, -2 or an octave.","Phrase end|Answer"},
 {"seq_slide","Slide",p_mid_slideMs,5,150,20,"ms",true,"Time of slides and octave glides."},
 {"sub_follow","Sub follows",p_sub_follow,0,12,5,"st",false,"Pitch moves up to this size also move the sub; bigger ones stay in the mid layer."},
 {"talk_depth","Talk",p_talk_depth,0,3,0,"oct",false,"A beat-synced wobble of the bass filter and growl inside each note."},
 {"talk_rate","Talk rate",p_talk_rate,0,4,2,"",false,"Speed of the wobble.","1/8|1/8T|1/16|1/16T|1/32"},
 {"motion_depth","Motion",p_motion_depth,0,1,0,"x",false,"A repeating brightness pattern that runs against the bar."},
 {"motion_cycle","Cycle",p_motion_cycle,3,16,5,"steps",false,"Length of the Motion pattern in sixteenths.","int"},
 {"morph_len","Morph length",p_morph_bars,4,128,8,"bars",true,"How many bars one Morph cycle takes.","int"},
 {"echo_level","Echo",p_echo_db,-60,-6,-60,"dB",false,"Tempo-synced dub echo on the bass mid layer, sides only. Far left is off."},
 {"echo_time","Echo time",p_echo_time,0,2,1,"",false,"Echo delay.","1/8|3/16|1/4"},
 {"echo_fb","Feedback",p_echo_fb,0,.85f,.4f,"x",false,"How many repeats."},
 {"echo_throw","Echo send",p_echo_throw,0,1,0,"",false,"Every note, or only the last note before each 4-bar phrase.","Every note|Phrase ends"},
 {"seq_cycle","Cycle",p_seq_cycle,0,30,0,"",false,"Loops the bass notes of the first N sixteenths against the bar while the kick stays put. Notes that would land too close after a kick are skipped.","Off|3|4|5|6|7|8|9|10|11|12|13|14|15|16|17|18|19|20|21|22|23|24|25|26|27|28|29|30|31|32"},
 {"rum_level","Rumble",p_rumble_db,-60,-6,-60,"dB",false,"A low rumble made from the kick. It plays only in the gaps: silent under the kick and under every sub note. Far left is off."},
 {"rum_time","Rumble length",p_rumble_ms,150,1200,600,"ms",true,"How long the rumble tail lasts."},
 {"rum_tone","Rumble tone",p_rumble_lpHz,50,250,110,"Hz",true,"Low-pass on the rumble. Lower is deeper and softer."},
 {"rum_drive","Rumble drive",p_rumble_driveDb,0,24,9,"dB",false,"Distortion on the rumble. More is denser and more constant."},
#include "FmKnobs.inc"
};
constexpr int kNumKnobs = (int) (sizeof (kKnobs) / sizeof (kKnobs[0]));
inline int knobIndex (const char* id) { for (int i = 0; i < kNumKnobs; ++i) if (std::strcmp (kKnobs[i].id, id) == 0) return i; return -1; }
enum Choice { cRoot, cSlot, cFill, cKickMute, cBassMute, cPreview, cLock, cMono, cSplit, kNumChoices };
inline const char* kChoiceIds[] { "root", "seq_slot", "seq_fill", "kick_mute", "bass_mute", "preview", "phase_lock", "mono", "split_outs" };

// Alternative patterns for slots B, C and D, per style. Slot A is the preset's own groove.
inline const char* kSlotHomes[kNumStyles][3] {
 {"K.BB K.BB K.BB K.BB", "KbBb KbBb KbBb KbbB", "K.B. K.B. K.B. K.BB"},
 {"KbB KbB KbB KbB", "K.BB K.BB K.BB K.BB", "KbBB Kb.B KbBB Kb.B"},
 {"K.BB K.B- K.BB K.B-", "K..B K.B- K..B K.B-", "K.B- K... K.B- K..."},
 {"K.BB K.BB K.BB K.BB", "KbBB Kb.B KbBB K.BB", "KbBB K.B. KbBB K.BB"},
 {"K..B K..B K..B K..B", "K.Bb K.Bb K.Bb K.Bb", "K.B- ---- K.B- -.B."} };
inline const char* kSlotTurns[kNumStyles] { "K.BB K.BB K.BB K.B-|KbBB KbBB K.BB KbB-", "KbBB KbBB KbB KbB|K.BB K.BB K.BB K...", "K.B- K.B- K.B- K...", "KbBB KbBB KbBB Kb[BBB]|KbBB KbBB KbBB KbB.", "K.BB K.BB K.BB K..." };
} // namespace nr
