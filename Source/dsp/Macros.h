// Topic 47. Darkness and Depth macros. C++17, no dependencies, written from scratch.
// Both are 0..1 with 0.5 = the preset exactly as stored. Pure function: call at note-on, never store the result.
#pragma once
#include <algorithm>
#include <cmath>
namespace psy {
struct MacroTargets {
  // Darkness targets (timbre; nothing here moves sub level, sub phase or kick pitch)
  float kickToneHz, clickLpHz, clickDb, kickAttackDriveDb, bassCutoffHz, midPostLpHz, pmIndex, translateDb, bassAttackMs, roomDampHz;
  // Depth targets (weight; nothing here moves a cutoff, a pitch or a note)
  float bassSustain, bassHoldT16, kickBodyFallDb, kickBodyHold, densDb, midDb, bassGate;
};
// gateTrim: 0.04 for 1-step bass notes, 0.08 for notes longer than one step
inline MacroTargets applyMacros(MacroTargets p, float darkness, float depth, float gateTrim = 0.04f) {
  const auto lim = [](float v, float lo, float hi, float home) {       // never let a limit move the home value
    return std::clamp(v, std::min(lo, home), std::max(hi, home)); };
  const float x = 2 * std::clamp(darkness, 0.f, 1.f) - 1, y = 2 * std::clamp(depth, 0.f, 1.f) - 1;
  const float xd = std::max(x, 0.f), yd = std::max(y, 0.f);
  const MacroTargets h = p;
  if (x != 0) {
    const auto oct = [x](float o) { return std::exp2(-o * x); };
    p.kickToneHz        = lim(h.kickToneHz * oct(1.6f), 220, 8000, h.kickToneHz);
    p.clickLpHz         = lim(h.clickLpHz * oct(1.f), 2000, 16000, h.clickLpHz);
    p.clickDb           = lim(h.clickDb - 6 * x, -60, -3, h.clickDb);
    p.kickAttackDriveDb = lim(h.kickAttackDriveDb - 4 * x, -12, 12, h.kickAttackDriveDb);
    p.bassCutoffHz      = lim(h.bassCutoffHz * oct(1.f), 40, 800, h.bassCutoffHz);
    p.midPostLpHz       = lim(h.midPostLpHz * oct(1.6f), 350, 12000, h.midPostLpHz);
    p.pmIndex           = lim(h.pmIndex * oct(.75f), 0, 8, h.pmIndex);
    p.translateDb       = lim(h.translateDb - 3 * xd, -24, 0, h.translateDb);
    p.bassAttackMs      = h.bassAttackMs + xd;
    p.roomDampHz        = lim(h.roomDampHz * oct(.5f), 400, 3000, h.roomDampHz);
  }
  if (y != 0) {
    p.bassSustain    = lim(h.bassSustain + .2f * y, .1f, .85f, h.bassSustain);
    p.bassHoldT16    = lim(h.bassHoldT16 + .1f * y, 0, .5f, h.bassHoldT16);
    p.kickBodyFallDb = lim(h.kickBodyFallDb - 5 * y, 4, 40, h.kickBodyFallDb);
    p.kickBodyHold   = lim(h.kickBodyHold + .12f * y, 0, .8f, h.kickBodyHold);
    p.densDb         = lim(h.densDb + 1.5f * y, 0, 6, h.densDb);
    p.midDb          = h.midDb - 1.5f * y;
    p.bassGate       = lim(h.bassGate - gateTrim * yd, .25f, 2, h.bassGate);
  }
  return p;
}
} // namespace psy
