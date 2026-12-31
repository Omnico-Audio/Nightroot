#include "PluginProcessor.h"
#include "PluginEditor.h"
using namespace nr;

juce::AudioProcessorValueTreeState::ParameterLayout NightrootProcessor::layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    for (const auto& k : kKnobs)
    {
        juce::NormalisableRange<float> r (k.lo, k.hi); if (k.steps) r.interval = 1; if (k.log) r.setSkewForCentre (std::sqrt (k.lo * k.hi));
        const juce::StringArray labels = k.steps && juce::String (k.steps) != "int" ? juce::StringArray::fromTokens (k.steps, "|", "") : juce::StringArray();
        const bool pct = juce::String (k.unit) == "x"; const juce::String unit = pct ? "%" : k.unit; const int dp = pct ? 0 : k.hi - k.lo <= 10 ? 2 : k.hi - k.lo <= 80 ? 1 : 0;
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { k.id, 1 }, k.name, r, k.def,
            juce::AudioParameterFloatAttributes().withLabel (unit).withStringFromValueFunction ([dp, unit, k, pct, labels] (float v, int) { if (! labels.isEmpty()) return labels[juce::jlimit (0, labels.size() - 1, juce::roundToInt (v))]; if (k.steps) return juce::String (juce::roundToInt (v)) + " " + unit; if (pct) v *= 100; if (k.lo <= -60 && v < -59) return juce::String ("off"); return juce::String (v, dp) + (unit.isEmpty() ? "" : " " + unit); })
                .withValueFromStringFunction ([pct, labels] (const juce::String& s) { if (labels.contains (s)) return (float) labels.indexOf (s); return s.getFloatValue() * (pct ? .01f : 1.f); })));
    }
    juce::StringArray roots; for (int n = 26; n <= 36; ++n) roots.add (juce::MidiMessage::getMidiNoteName (n, true, true, 4) + "  " + juce::String (440 * std::exp2 ((n - 69) / 12.0), 1) + " Hz");
    auto add = [&l] (int c, const char* name, juce::StringArray a, int def) { l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { kChoiceIds[c], 1 }, name, a, def)); };
    add (cRoot, "Root", roots, 4); add (cSlot, "Pattern", { "A", "B", "C", "D" }, 0); const juce::StringArray sw { "Off", "On" };
    add (cFill, "Fill", sw, 0); add (cKickMute, "Kick mute", sw, 0); add (cBassMute, "Bass mute", sw, 0); add (cPreview, "Preview", sw, 0); add (cLock, "Phase lock", sw, 1); add (cMono, "Mono", sw, 0); add (cSplit, "Split outputs", sw, 0);
    return l;
}
NightrootProcessor::NightrootProcessor() : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true).withOutput ("Kick", juce::AudioChannelSet::stereo(), false).withOutput ("Bass", juce::AudioChannelSet::stereo(), false)), apvts (*this, nullptr, "PARAMS", layout())
{
    for (int i = 0; i < kNumKnobs; ++i) raw[(size_t) i] = apvts.getRawParameterValue (kKnobs[i].id);
    for (int i = 0; i < kNumChoices; ++i) choice[(size_t) i] = apvts.getRawParameterValue (kChoiceIds[i]);
    loadPreset (0);
}
bool NightrootProcessor::isBusesLayoutSupported (const BusesLayout& b) const {
    const auto o = b.getMainOutputChannelSet(); if (o != juce::AudioChannelSet::stereo() && o != juce::AudioChannelSet::mono()) return false;
    for (int i = 1; i < b.outputBuses.size(); ++i) { const auto& s = b.outputBuses.getReference (i); if (! s.isDisabled() && s != juce::AudioChannelSet::stereo() && s != juce::AudioChannelSet::mono()) return false; }
    return true;
}
void NightrootProcessor::prepareToPlay (double sr, int n) { rate = sr; maxBlock = juce::jmax (16, n); spare.assign ((size_t) maxBlock, 0.f); engine.prepare (sr, maxBlock); internalOn = false; publish (true); }

Patch NightrootProcessor::build (const Sound& s, bool useKnobs) const
{
    Patch p; p.p = s.base; Engine::finishPatch (p);                   // level calibration from the preset itself, then knobs on top
    if (useKnobs) { for (int i = 0; i < kNumKnobs; ++i) if (kKnobs[i].target >= 0) p.p[(size_t) kKnobs[i].target] = raw[(size_t) i]->load(); p.p[p_root] = 26 + choice[cRoot]->load(); }
    for (int i = 0; i < kSlots; ++i) { auto& g = p.g[i]; parseBars (s.home[(size_t) i].toStdString(), g.home, g.nHome); parseBars (s.turns[(size_t) i].toStdString(), g.turn, g.nTurn); g.style = s.style; g.row = s.row; g.seed = s.seed; }
    return p;
}
void NightrootProcessor::publish (bool useKnobs) { const juce::ScopedLock l (lock); trim = juce::Decibels::decibelsToGain (snd.trimDb); box.publish (build (snd, useKnobs)); }

void NightrootProcessor::loadPreset (int index)
{
    const auto& d = kPresets[juce::jlimit (0, kNumPresets - 1, index)]; Sound s; s.name = d.name; s.style = d.style; s.row = d.row; s.trimDb = d.trimDb; s.seed = 1;
    std::copy (d.v, d.v + kNumP, s.base.begin()); s.home[0] = d.home; s.turns[0] = d.turns;
    for (int i = 1; i < kSlots; ++i) { s.home[(size_t) i] = kSlotHomes[d.style][i - 1]; s.turns[(size_t) i] = kSlotTurns[d.style]; }
    { const juce::ScopedLock l (lock); snd = s; }
    publish (false);                                                   // the whole sound first, so the engine never hears half a preset
    auto set = [this] (const juce::String& id, float v) { if (auto* p = apvts.getParameter (id)) { const float n = p->convertTo0to1 (v); if (std::abs (n - p->getValue()) > 1e-6f) { p->beginChangeGesture(); p->setValueNotifyingHost (n); p->endChangeGesture(); } } };
    for (const auto& k : kKnobs) { const juce::String id (k.id); if (k.target >= 0) set (id, s.base[(size_t) k.target]); else if (id.startsWith ("macro") || id.startsWith ("seq") || id == "mix_trim") set (id, k.def); }
    set ("root", s.base[p_root] - 26); set ("seq_slot", 0);
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}
int NightrootProcessor::presetIndex() const { const auto n = sound().name; for (int i = 0; i < kNumPresets; ++i) if (n == kPresets[i].name) return i; return 0; }
bool NightrootProcessor::setPattern (int slot, const juce::String& home)
{
    Bar b[kMaxBars]; int n = 0; if (! parseBars (home.toStdString(), b, n) || n == 0) return false;
    { const juce::ScopedLock l (lock); snd.home[(size_t) slot] = home; } publish (true); updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true)); return true;
}
void NightrootProcessor::dice() { { const juce::ScopedLock l (lock); snd.seed = (juce::uint32) mix64 (snd.seed + 1) | 1u; } publish (true); updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true)); }

void NightrootProcessor::processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd; midi.clear(); const int n = buf.getNumSamples(); if (n <= 0) return;
    if (resetFlag.exchange (false)) { engine.prepareSoft(); }
    if (box.fetch()) engine.setPatch (box.get());
    for (int i = 0; i < kNumKnobs; ++i) if (kKnobs[i].target >= 0) engine.setKnob (kKnobs[i].target, raw[(size_t) i]->load (std::memory_order_relaxed));
    engine.setKnob (p_root, 26 + choice[cRoot]->load());
    auto live = [this] (const char* id) { return raw[(size_t) knobIndex (id)]->load (std::memory_order_relaxed); };
    auto on = [this] (Choice c) { return choice[(size_t) c]->load (std::memory_order_relaxed) > .5f; };
    auto main = getBusBuffer (buf, false, 0), kick = getBusBuffer (buf, false, 1), bass = getBusBuffer (buf, false, 2);   // Kick and Bass have channels only when the host switched them on
    Live lv; lv.darkness = live ("macro_dark") * .01f; lv.depth = live ("macro_depth") * .01f; lv.intoBass = live ("seq_into") * .01f; lv.roll = live ("seq_roll") * .01f; lv.morph = live ("seq_morph") * .01f;
    lv.kickGain = (float) dB (live ("mix_kick")); lv.bassGain = (float) dB (live ("mix_bass")); lv.out = (float) dB (live ("mix_out")) * trim.load(); lv.phaseTrim = live ("mix_trim");
    lv.slot = (int) choice[cSlot]->load(); lv.fill = on (cFill); lv.kickMute = on (cKickMute); lv.bassMute = on (cBassMute); lv.lock = on (cLock); lv.mono = on (cMono);
    lv.mainKick = ! on (cSplit) || kick.getNumChannels() == 0; lv.mainBass = ! on (cSplit) || bass.getNumChannels() == 0;

    psy::HostTime h;
    if (auto* ph = getPlayHead()) if (const auto p = ph->getPosition())
    {
        h.playing = p->getIsPlaying(); if (const auto b = p->getBpm()) { h.hasBpm = true; h.bpm = *b; } if (const auto q = p->getPpqPosition()) { h.hasPpq = true; h.ppq = *q; }
        if (const auto l = p->getLoopPoints()) if (p->getIsLooping() && l->ppqEnd > l->ppqStart) { h.hasLoop = true; h.loopStart = l->ppqStart; h.loopEnd = l->ppqEnd; }
        const auto sig = p->getTimeSignature(); const auto bar = p->getPpqPositionOfLastBarStart();
        if (h.hasPpq && sig && bar) lv.barPhaseTicks = (int) std::lround (psy::barPhase (sig->numerator == 4 && sig->denominator == 4, true, *bar, h.ppq) * psy::kTicksPerBeat);
    }
    hostPlaying = h.playing;
    const bool hostRuns = h.playing && h.hasPpq;
    if (! hostRuns && on (cPreview))
    {
        const double bpm = h.hasBpm && h.bpm >= 60 && h.bpm <= 300 ? h.bpm : engine.param (p_tempo_bpm);
        if (! internalOn) { internal.start (0, bpm); internalOn = true; } h = internal.next (n, bpm, rate); lv.barPhaseTicks = 0;
    }
    else { internalOn = false; internal.stop(); }
    hostBpm = h.bpm;
    for (int a = 0; a < n; a += maxBlock)                              // some hosts send more than they promised
    { const int m = juce::jmin (maxBlock, n - a); auto g = h; g.ppq += a * h.bpm / (60.0 * rate); 
      auto ch = [a] (juce::AudioBuffer<float>& b, int c) { return c < b.getNumChannels() ? b.getWritePointer (c, a) : nullptr; }; auto* l = ch (main, 0);
      engine.process (g, lv, l ? l : spare.data(), ch (main, 1), m, nullptr, nullptr, { ch (kick, 0), ch (kick, 1), ch (bass, 0), ch (bass, 1) }); }
}

// ---- state ----------------------------------------------------------------------------------------
void NightrootProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::ValueTree root ("NIGHTROOT"); root.setProperty ("schema", 1, nullptr); root.setProperty ("generator", 1, nullptr); root.appendChild (apvts.copyState(), nullptr);
    const Sound s = sound(); juce::ValueTree e ("SOUND"); e.setProperty ("name", s.name, nullptr); e.setProperty ("style", s.style, nullptr); e.setProperty ("row", s.row, nullptr); e.setProperty ("trim", s.trimDb, nullptr); e.setProperty ("seed", (juce::int64) s.seed, nullptr);
    for (int i = 0; i < kNumP; ++i) e.setProperty (juce::String (kPInfo[i].key).replaceCharacter ('.', '_'), s.base[(size_t) i], nullptr);
    for (int i = 0; i < kSlots; ++i) { e.setProperty ("home" + juce::String (i), s.home[(size_t) i], nullptr); e.setProperty ("turns" + juce::String (i), s.turns[(size_t) i], nullptr); }
    root.appendChild (e, nullptr); if (auto xml = root.createXml()) copyXmlToBinary (*xml, dest);
}
void NightrootProcessor::setStateInformation (const void* data, int size)
{
    if (data == nullptr || size < 9 || size > (1 << 20)) return;
    const auto xml = getXmlFromBinary (data, size); if (xml == nullptr) return;
    const auto root = juce::ValueTree::fromXml (*xml); if (! root.hasType ("NIGHTROOT")) return;
    const auto e = root.getChildWithName ("SOUND"); const auto ps = root.getChildWithName ("PARAMS"); if (! e.isValid() || ! ps.isValid()) return;
    Sound s; s.name = e["name"].toString(); s.style = juce::jlimit (0, kNumStyles - 1, (int) e["style"]); s.row = juce::jlimit (0, 6, (int) e["row"]); s.seed = (juce::uint32) (juce::int64) e["seed"];
    auto num = [] (const juce::var& v, float lo, float hi, float def) { const double d = v.isVoid() ? (double) def : (double) v; return std::isfinite (d) ? (float) juce::jlimit ((double) lo, (double) hi, d) : def; };
    s.trimDb = num (e["trim"], -6, 6, 0);
    for (int i = 0; i < kNumP; ++i) s.base[(size_t) i] = num (e[juce::Identifier (juce::String (kPInfo[i].key).replaceCharacter ('.', '_'))], juce::jmin (-60.f, kPInfo[i].lo), kPInfo[i].hi, kPresets[0].v[i]);
    for (int i = 0; i < kSlots; ++i)
    {
        const auto hm = e["home" + juce::String (i)].toString(), tn = e["turns" + juce::String (i)].toString(); Bar b[kMaxBars]; int n = 0;
        s.home[(size_t) i] = parseBars (hm.toStdString(), b, n) && n > 0 ? hm : juce::String (kPresets[0].home); s.turns[(size_t) i] = parseBars (tn.toStdString(), b, n) ? tn : juce::String();
    }
    juce::ValueTree clean ("PARAMS");                                  // anything missing goes back to its default
    for (auto* ap : getParameters()) if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (ap))
    {
        const auto c = ps.getChildWithProperty ("id", p->paramID); const auto& r = p->getNormalisableRange(); juce::ValueTree n ("PARAM"); n.setProperty ("id", p->paramID, nullptr);
        n.setProperty ("value", num (c.isValid() ? c["value"] : juce::var(), r.start, r.end, p->convertFrom0to1 (p->getDefaultValue())), nullptr); clean.appendChild (n, nullptr);
    }
    { const juce::ScopedLock l (lock); snd = s; } apvts.replaceState (clean); publish (true);
}

// ---- MIDI export: the bars actually played from bar 1, variations included -------------------------
juce::MemoryBlock NightrootProcessor::midiFile (int bars) const
{
    const Patch p = build (sound(), true); const Groove& g = p.g[juce::jlimit (0, kSlots - 1, (int) choice[cSlot]->load())];
    const GenSettings gs = genSettings (p.p, g, choice[cFill]->load() > .5f);
    constexpr int T = 20; const int total = bars * kBarTicks * T, rootNote = (int) p.p[p_root]; juce::MidiMessageSequence k, b;
    k.addEvent (juce::MidiMessage::textMetaEvent (3, "Kick")); b.addEvent (juce::MidiMessage::textMetaEvent (3, "Bass"));
    for (int i = 0; i < bars; ++i)
    {
        const Bar x = resolveBar (g, gs, i); const int o = i * kBarTicks;
        for (int j = 0; j < x.nk; ++j) { k.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) (x.ghost[j] ? 70 : 110)), (o + x.kick[j]) * T); k.addEvent (juce::MidiMessage::noteOff (1, 36), (o + x.kick[j]) * T + 120); }
        for (int j = 0; j < x.nn; ++j)
        {
            const auto& n = x.note[j]; const int m48 = n.tick % 48, sw = (int) std::lround (((n.tick % 24 == 12 ? (2 * p.p[p_groove_swing] * .01 - 1) * 12 : 0.0) + (m48 == 12 ? p.p[p_push_p2] : m48 == 24 ? p.p[p_push_p3] : m48 == 36 ? p.p[p_push_p4] : 0.f) * .12) * T), on = (o + n.tick) * T + sw, key = rootNote + n.semis + n.midSemis;
            const int off = juce::jmax (on + 10, juce::jmin (total, on + (int) (n.len * T * juce::jmin (.95f, p.p[p_amp_gate])))); static const int vel[] { 60, 85, 110 };
            b.addEvent (juce::MidiMessage::noteOn (2, key, (juce::uint8) vel[n.accent]), on); b.addEvent (juce::MidiMessage::noteOff (2, key), off);
        }
    }
    juce::MidiFile f; f.setTicksPerQuarterNote (kBeat * T);
    for (auto* t : { &k, &b }) { t->updateMatchedPairs(); t->addEvent (juce::MidiMessage::endOfTrack(), total); f.addTrack (*t); }
    juce::MemoryBlock m; { juce::MemoryOutputStream s (m, false); f.writeTo (s, 1); } return m;
}
juce::AudioProcessorEditor* NightrootProcessor::createEditor() { return new NightrootEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new NightrootProcessor(); }
