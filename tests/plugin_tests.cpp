// The real plugin object without a host: state, presets, MIDI, audio, editor picture.
#include "../Source/PluginEditor.h"
#include <iostream>
static int fails = 0;
#define CHECK(c) do { if (! (c)) { ++fails; std::cout << "FAIL " << #c << " line " << __LINE__ << std::endl; } } while (0)
struct Head final : juce::AudioPlayHead { double ppq = 0, bpm = 150; bool on = true; juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setIsPlaying (on); p.setBpm (bpm); p.setPpqPosition (ppq); p.setTimeSignature (TimeSignature { 4, 4 }); p.setPpqPositionOfLastBarStart (std::floor (ppq / 4) * 4); return p; } };
static std::vector<float> play (juce::AudioProcessor& p, Head& h, int blocks, int n = 512)
{ juce::AudioBuffer<float> b (2, n); juce::MidiBuffer m; std::vector<float> o; for (int i = 0; i < blocks; ++i) { p.processBlock (b, m); h.ppq += n * h.bpm / (60 * 48000.0); o.insert (o.end(), b.getReadPointer (0), b.getReadPointer (0) + n); } return o; }
static double peak (const std::vector<float>& v) { double m = 0; for (float x : v) { CHECK (std::isfinite (x)); m = std::max (m, (double) std::abs (x)); } return m; }
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui; NightrootProcessor a, b; Head ha, hb; a.setPlayHead (&ha); b.setPlayHead (&hb); for (auto* p : { &a, &b }) { p->setRateAndBufferSizeDetails (48000, 512); p->prepareToPlay (48000, 512); }
    for (int i = 0; i < nr::kNumPresets; ++i)
    {
        a.loadPreset (i); ha.bpm = hb.bpm = nr::kPresets[i].v[nr::p_tempo_bpm]; CHECK (a.presetIndex() == i);
        if (i % 3 == 0) { a.apvts.getParameter ("bass_cut")->setValueNotifyingHost (.7f); a.apvts.getParameter ("macro_dark")->setValueNotifyingHost (.8f); a.apvts.getParameter ("seq_slot")->setValueNotifyingHost (1); a.dice(); CHECK (a.setPattern (3, "K.BB KbB K.bbbbbb Kb[BBB]")); CHECK (! a.setPattern (3, "K.BB K-x")); }
        juce::MemoryBlock s; a.getStateInformation (s); b.setStateInformation (s.getData(), (int) s.getSize());
        for (auto* p : { &a, &b }) p->prepareToPlay (48000, 512); ha.ppq = hb.ppq = 0; const auto x = play (a, ha, 600), y = play (b, hb, 600); double d = 0; for (size_t k = 0; k < x.size(); ++k) d = std::max (d, (double) std::abs (x[k] - y[k]));
        if (d > 1e-4) { size_t w = 0; while (std::abs (x[w] - y[w]) < 1e-5) ++w; std::cout << nr::kPresets[i].name << " reopen difference " << d << " first at ms " << w / 48.0 << " scales " << a.engine.status.scale << " " << b.engine.status.scale << " kick " << a.engine.status.kickMs << " " << b.engine.status.kickMs; for (int k = 0; k < nr::kNumP; ++k) if (std::abs (a.engine.param (k) - b.engine.param (k)) > 0) std::cout << " | " << nr::kPInfo[k].key << " " << a.engine.param (k) - b.engine.param (k); std::cout << std::endl; } CHECK (d <= 1e-4); const double pk = peak (x); CHECK (pk > .2 && pk < .8);
        const auto mid = a.midiFile (8); juce::MemoryInputStream in (mid, false); juce::MidiFile f; CHECK (f.readFrom (in) && f.getNumTracks() == 2); CHECK (f.getTrack (0)->getNumEvents() > 20);
    }
    { juce::Random r (3); juce::MemoryBlock s; a.getStateInformation (s); for (int i = 0; i < 300; ++i) { auto t = s; for (int k = 0; k < 6; ++k) t[r.nextInt ((int) t.getSize())] = (char) r.nextInt (256); b.setStateInformation (t.getData(), r.nextInt (4) ? (int) t.getSize() : r.nextInt ((int) t.getSize())); } peak (play (b, hb, 50)); }   // damaged projects
    { a.loadPreset (0); a.apvts.getParameter ("preview")->setValueNotifyingHost (1); ha.on = false; CHECK (peak (play (a, ha, 200)) > .2); a.apvts.getParameter ("preview")->setValueNotifyingHost (0); play (a, ha, 40); CHECK (peak (play (a, ha, 20)) < 1e-6); }
    { juce::Random r (9); ha.on = true; for (int i = 0; i < 400; ++i) { for (auto* p : a.getParameters()) if (r.nextInt (6) == 0) p->setValueNotifyingHost (r.nextFloat()); CHECK (peak (play (a, ha, 3, 1 + r.nextInt (512))) < 1.0); } }       // automation storm
    for (auto* p : a.getParameters()) p->setValueNotifyingHost (p->getDefaultValue());
    a.loadPreset (argc > 2 ? atoi (argv[2]) : 0); a.prepareToPlay (48000, 512); ha.ppq = 0; ha.bpm = 150; ha.on = true;
    if (argc > 1)
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (a.createEditorAndMakeActive()); if (argc > 3) dynamic_cast<NightrootEditor*> (ed.get())->showTab (atoi (argv[3])); play (a, ha, 130);
        dynamic_cast<NightrootEditor*> (ed.get())->refreshNow();
        const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.6f); juce::File f (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1])); f.deleteFile(); juce::FileOutputStream os (f); CHECK (juce::PNGImageFormat().writeImageToStream (img, os)); ed.reset();
    }
    std::cout << (fails ? "PLUGIN TESTS FAILED" : "ALL PLUGIN TESTS PASSED") << std::endl; return fails != 0;
}
