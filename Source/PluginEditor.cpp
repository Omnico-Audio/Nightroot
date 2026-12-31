#include "PluginEditor.h"
using namespace ui;
static juce::Font font (float h, bool bold = false) { return juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain); }

Look::Look()
{
    setColour (juce::PopupMenu::backgroundColourId, col::panel); setColour (juce::PopupMenu::textColourId, col::text); setColour (juce::PopupMenu::highlightedBackgroundColourId, col::line); setColour (juce::PopupMenu::highlightedTextColourId, col::text); setColour (juce::PopupMenu::headerTextColourId, col::kick);
    setColour (juce::ComboBox::textColourId, col::text); setColour (juce::TooltipWindow::backgroundColourId, col::panel); setColour (juce::TooltipWindow::textColourId, col::text); setColour (juce::TooltipWindow::outlineColourId, col::line);
    setColour (juce::Slider::textBoxTextColourId, col::dim); setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack); setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack); setColour (juce::Slider::textBoxHighlightColourId, col::line);
    setColour (juce::TextEditor::textColourId, col::text); setColour (juce::TextEditor::backgroundColourId, col::bg); setColour (juce::TextEditor::focusedOutlineColourId, col::kick); setColour (juce::CaretComponent::caretColourId, col::text);
}
void Look::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s)
{
    const auto r = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (5); const float d = juce::jmin (r.getWidth(), r.getHeight()), rad = d * .5f, lw = juce::jmax (3.f, d * .055f), a = a0 + pos * (a1 - a0); const auto c = r.getCentre(); const auto accent = s.findColour (juce::Slider::rotarySliderFillColourId);
    juce::Path ring; ring.addCentredArc (c.x, c.y, rad - lw, rad - lw, 0, a0, a1, true); g.setColour (col::ring); g.strokePath (ring, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const bool bi = s.getMinimum() < 0 && s.getMaximum() > 0 && std::abs (s.getMinimum() + s.getMaximum()) < 1e-6; const float from = bi ? (a0 + a1) * .5f : a0;
    juce::Path v; v.addCentredArc (c.x, c.y, rad - lw, rad - lw, 0, juce::jmin (from, a), juce::jmax (from, a), true); g.setColour (accent); g.strokePath (v, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const float ir = rad - lw * 2.6f; g.setColour (s.isMouseOverOrDragging() ? juce::Colour (0xff272a32) : juce::Colour (0xff1e2027)); g.fillEllipse (c.x - ir, c.y - ir, ir * 2, ir * 2);
    juce::Path p; p.startNewSubPath (c.getPointOnCircumference (ir * .45f, a)); p.lineTo (c.getPointOnCircumference (ir * .92f, a)); g.setColour (col::text); g.strokePath (p, juce::PathStrokeType (juce::jmax (2.f, lw * .6f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
void Look::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (.5f); const bool on = b.getToggleState(); const auto accent = b.findColour (juce::TextButton::buttonOnColourId);
    g.setColour (on ? accent : (over || down ? juce::Colour (0xff272a32) : col::panel)); g.fillRoundedRectangle (r, 4); if (! on) { g.setColour (col::line); g.drawRoundedRectangle (r, 4, 1); }
}
void Look::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) { g.setFont (font (13.5f, b.getToggleState())); g.setColour (b.getToggleState() ? col::bg : col::text); g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred); }
void Look::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&)
{
    g.setColour (col::panel); g.fillRoundedRectangle (.5f, .5f, (float) w - 1, (float) h - 1, 4); g.setColour (col::line); g.drawRoundedRectangle (.5f, .5f, (float) w - 1, (float) h - 1, 4, 1);
    juce::Path p; const float x = (float) w - 15, y = (float) h * .5f; p.startNewSubPath (x - 4, y - 2); p.lineTo (x, y + 2.5f); p.lineTo (x + 4, y - 2); g.setColour (col::dim); g.strokePath (p, juce::PathStrokeType (1.5f));
}

Dial::Dial (NightrootProcessor& p, const char* id, bool b, juce::Colour c) : big (b)
{
    const auto& k = nr::kKnobs[nr::knobIndex (id)]; name = k.label ? k.label : k.name; slider.setSliderStyle (juce::Slider::RotaryVerticalDrag); slider.setMouseDragSensitivity (250); slider.setVelocityBasedMode (false);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 90, 17); slider.setColour (juce::Slider::rotarySliderFillColourId, c); slider.setColour (juce::Slider::textBoxTextColourId, col::dim); slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack); slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack); slider.setTitle (k.name); slider.setTooltip (k.tip); slider.setName (name);
    addAndMakeVisible (slider); att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, id, slider);
    auto* prm = p.apvts.getParameter (id); slider.setDoubleClickReturnValue (false, 0); slider.onType = [this] { slider.showTextBox(); }; (void) prm;
}
void Dial::resized() { slider.setBounds (getLocalBounds().withTrimmedTop (big ? 24 : 18)); }
void Dial::paint (juce::Graphics& g) { g.setColour (col::text); g.setFont (font (big ? 17.f : 13.f, big)); g.drawText (name, getLocalBounds().removeFromTop (big ? 24 : 18), juce::Justification::centred); }

// Operator positions (column, row from the bottom) for each routing; the wiring itself comes from Fm.h.
static constexpr float kAlgoPos[11][4][2] { { {1.5f,0},{1.5f,1},{1.5f,2},{1.5f,3} }, { {1.5f,0},{1.5f,1},{1,2},{2,2} }, { {1.5f,0},{1,1},{2,1},{2,2} }, { {1.5f,0},{1,1},{2,1},{1.5f,2} }, { {1.5f,0},{.5f,1},{1.5f,1},{2.5f,1} }, { {1,0},{2,0},{2,1},{2,2} },
    { {.5f,0},{2,0},{1.5f,1},{2.5f,1} }, { {1,0},{1,1},{2,0},{2,1} }, { {.5f,0},{1.5f,0},{2.5f,0},{1.5f,1} }, { {.5f,0},{1.5f,0},{2.5f,0},{2.5f,1} }, { {0,0},{1,0},{2,0},{3,0} } };
AlgoPicker::AlgoPicker (NightrootProcessor& p, const char* id, juce::Colour c) : accent (c), att (*p.apvts.getParameter (id), [this] (float v) { algo = juce::roundToInt (v); repaint(); })
{ setTitle ("Algorithm"); setTooltip ("How the operators are wired. Bottom row: heard. Above: bends the operator it points to."); att.sendInitialUpdate(); }
void AlgoPicker::mouseDown (const juce::MouseEvent& e) { att.setValueAsCompleteGesture ((float) juce::jlimit (0, 10, e.x * 11 / juce::jmax (1, getWidth()))); }
void AlgoPicker::paint (juce::Graphics& g)
{
    const float w = (float) getWidth() / 11, h = (float) getHeight(), b = 10.5f, px = 10.8f, py = 15;
    for (int a = 0; a < 11; ++a)
    {
        const auto r = juce::Rectangle<float> ((float) a * w, 0, w, h).reduced (1.5f, .5f); const bool on = a == algo; g.setColour (on ? juce::Colour (0xff272a32) : col::panel); g.fillRoundedRectangle (r, 4); g.setColour (on ? accent : col::line); g.drawRoundedRectangle (r, 4, on ? 1.6f : 1.f);
        auto at = [&] (int i) { return juce::Point<float> (r.getCentreX() + (kAlgoPos[a][i][0] - 1.5f) * px, r.getBottom() - 10 - kAlgoPos[a][i][1] * py); };
        g.setColour (on ? col::text : col::dim); for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) if (nrfm::kAlgo[a].mod[i] >> j & 1) g.drawLine ({ at (j), at (i) }, 1.2f);
        for (int i = 0; i < 4; ++i) { const auto q = juce::Rectangle<float> (b, b).withCentre (at (i)); const bool car = nrfm::kAlgo[a].carriers >> i & 1; g.setColour (car ? (on ? accent : col::dim) : col::bg); g.fillRoundedRectangle (q, 2); g.setColour (on && i == op ? col::text : on ? accent : col::dim); g.drawRoundedRectangle (q, 2, on && i == op ? 2.f : 1.f);
            g.setColour (car ? col::bg : on ? col::text : col::dim); g.setFont (font (9, true)); g.drawText (juce::String::charToString ((juce::juce_wchar) ('A' + i)), q, juce::Justification::centred, false); }
    }
}

ShapeTiles::ShapeTiles (NightrootProcessor& q, int m, juce::Colour c) : p (q), module (m), accent (c) { setTitle (m == 0 ? "Kick sections" : "Bass sections"); setTooltip ("Click a section to open its controls. The curves show one note from start to end."); refresh(); }
juce::Rectangle<float> ShapeTiles::tile (int i) const { static constexpr float x[] { 0, 118, 384, 618 }, w[] { 110, 258, 226, 242 }; const float s = (float) getWidth() / 860; return { x[i] * s, 0, w[i] * s, (float) getHeight() }; }
void ShapeTiles::mouseDown (const juce::MouseEvent& e) { for (int i = 0; i < 4; ++i) if (tile (i).contains (e.position) && onPage) onPage (i); }
void ShapeTiles::refresh()
{
    const int first = module == 0 ? nr::p_ksh_ftype : nr::p_bsh_ftype; std::array<float, nrsh::kShared> n {}; bool ch = false;
    for (const auto& k : nr::kKnobs) if (k.target >= first && k.target < first + nrsh::kShared) n[(size_t) (k.target - first)] = p.value (k.id);
    const double bpm = p.hostBpm > 1 ? p.hostBpm.load() : (double) nr::kPresets[p.presetIndex()].v[nr::p_tempo_bpm]; const float l = module == 0 ? (p.engine.status.kickMs > 1 ? p.engine.status.kickMs.load() : 90.f) : (float) (15000 / bpm * p.value ("bass_length"));
    ch = n != v || std::abs (l - len) > .5f; v = n; len = l; if (ch) repaint();
}
void ShapeTiles::paint (juce::Graphics& g)
{
    nrsh::Context c; c.sr = 1000; c.one = .02; c.end = len; const auto q = nrsh::makePlan (v.data(), c); static const char* names[] { "Sound", "Filter", "Amp", "Pitch" };
    for (int i = 0; i < 4; ++i)
    {
        const auto r = tile (i).reduced (.5f); const bool on = i == shown; g.setColour (on ? juce::Colour (0xff272a32) : col::panel); g.fillRoundedRectangle (r, 4); g.setColour (on ? accent : col::line); g.drawRoundedRectangle (r, 4, on ? 1.6f : 1.f);
        g.setColour (on ? col::text : col::dim); g.setFont (font (13, on)); if (i == 0) { g.drawText (names[0], r, juce::Justification::centred); continue; } g.drawText (names[i], r.reduced (9, 5).removeFromTop (15), juce::Justification::left);
        const bool used = i == 1 ? q.ftype > 0 : i == 2 ? q.amp : q.pitch; const auto a = r.reduced (9, 7).withTrimmedLeft (44);
        if (! used) { g.setColour (col::dim); g.drawText (i == 1 && module == 0 ? "Off" : i == 3 ? "Flat" : "Original", a, juce::Justification::centred); continue; }
        auto curve = [&] (juce::Rectangle<float> b, auto fn, juce::Colour k) { juce::Path t; const int N = 90; for (int j = 0; j <= N; ++j) { const float x = (float) j / N, y = b.getBottom() - juce::jlimit (0.f, 1.f, (float) fn (x)) * b.getHeight(); if (j == 0) t.startNewSubPath (b.getX(), y); else t.lineTo (b.getX() + x * b.getWidth(), y); } g.setColour (k); g.strokePath (t, juce::PathStrokeType (1.7f)); };
        if (i == 1)
        {
            auto left = a.withWidth (a.getWidth() * .5f - 6), right = a.withLeft (a.getCentreX() + 6);
            curve (left, [&] (double x) { const double w = 20 * std::pow (900.0, x) / q.fcut, k = nrsh::Filter::damp (q.freso), d = std::hypot (1 - w * w, k * w), t = q.ftype; double h = (t <= 2 ? 1 : t <= 4 ? w * w : t == 5 ? k * w : std::abs (1 - w * w)) / d; if (t == 2 || t == 4) h *= (t == 2 ? 1 : w * w) / std::hypot (1 - w * w, 1.4 * w); return .7 + 20 * std::log10 (h + 1e-6) / 60; }, accent);
            curve (right, [&] (double x) { return .5 + q.fenv * q.filterEnv (x * len) / 12; }, accent.withAlpha (.7f)); g.setColour (col::line); g.drawHorizontalLine ((int) right.getCentreY(), right.getX(), right.getRight());
        }
        else if (i == 2) { const double rel = juce::jmin (q.arel, (module == 0 ? .9 : .8) * len); curve (a, [&] (double x) { const double t = x * len, z = (len - t) / rel; return q.ampAt (t) * (z >= 1 ? 1 : .5 - .5 * std::cos (3.14159265 * juce::jmax (0.0, z))); }, accent); }
        else { const double top = juce::jmax (12.0, std::abs (q.p0), std::abs (q.p1), juce::jmax (std::abs (q.p2), std::abs (q.p3))); g.setColour (col::line); g.drawHorizontalLine ((int) a.getCentreY(), a.getX(), a.getRight()); curve (a, [&] (double x) { return .5 + .5 * q.semis (x * len) / top; }, accent); }
    }
}

Toggle::Toggle (NightrootProcessor& p, const char* id, const juce::String& t, juce::Colour c) : juce::TextButton (t), att (*p.apvts.getParameter (id), [this] (float v) { setToggleState (v > .5f, juce::dontSendNotification); })
{ setColour (juce::TextButton::buttonOnColourId, c); setWantsKeyboardFocus (false); onClick = [this] { att.setValueAsCompleteGesture (getToggleState() ? 0.f : 1.f); }; att.sendInitialUpdate(); }

juce::String Scope::status() const
{
    const auto& s = p.engine.status; if (! live) return "Press play in your DAW, or Preview";
    if (p.value ("kick_mute") > .5f) return "Kick muted"; if (p.value ("bass_mute") > .5f) return "Bass muted";
    const float gap = s.gapMs, loss = s.lossDb, len = s.kickMs;
    if (gap > 900) return "Kick " + juce::String (len, 0) + " ms, no bass after it in this bar";
    if (gap >= -.5f) return "Clean: kick ends " + juce::String (juce::jmax (0.f, gap), 0) + " ms before the bass";
    if (loss > -.7f) return "Overlap, aligned: " + juce::String (loss, 1) + " dB";
    return (loss > -2 ? "Overlap, some loss: " : "Cancelling: ") + juce::String (loss, 1) + " dB. Turn Phase lock on.";
}
void Scope::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat(); g.setColour (col::panel); g.fillRoundedRectangle (r, 6); const auto a = r.reduced (12, 10).withTrimmedTop (18); const float mid = a.getCentreY(), h = a.getHeight() * .5f;
    g.setColour (col::line); for (int i = 0; i <= 4; ++i) { const float x = a.getX() + a.getWidth() * (float) i / 4; g.drawVerticalLine ((int) x, a.getY(), a.getBottom()); } g.drawHorizontalLine ((int) mid, a.getX(), a.getRight());
    if (frame.serial > 0)
    {
        auto shape = [&] (const std::array<scope::MinMax, scope::kCols>& c) { juce::Path q; const float sx = a.getWidth() / (float) scope::kCols; auto Y = [&] (float v) { return mid - juce::jlimit (-1.f, 1.f, v * .9f) * h; }; q.startNewSubPath (a.getX(), Y (c[0].hi)); for (int i = 1; i < scope::kCols; ++i) q.lineTo (a.getX() + sx * (float) i, Y (c[(size_t) i].hi)); for (int i = scope::kCols; --i >= 0;) q.lineTo (a.getX() + sx * (float) i, Y (c[(size_t) i].lo)); q.closeSubPath(); return q; };
        const auto k = shape (frame.kick), b = shape (frame.bass); g.setColour (col::kick.withAlpha (.85f)); g.fillPath (k); g.setColour (col::bass.withAlpha (.28f)); g.fillPath (b); g.setColour (col::bass); g.strokePath (b, juce::PathStrokeType (1.3f));
    }
    g.setFont (font (13)); const bool bad = live && p.engine.status.gapMs < -.5f && p.engine.status.lossDb <= -2; g.setColour (bad ? col::fault : col::text); g.drawText (status(), r.reduced (14, 8).removeFromTop (18), juce::Justification::left);
    auto leg = r.reduced (14, 8).removeFromTop (18).removeFromRight (120); g.setColour (col::kick); g.fillRoundedRectangle (leg.getX(), leg.getCentreY() - 4, 8, 8, 2); g.setColour (col::bass); g.drawRoundedRectangle (leg.getX() + 60, leg.getCentreY() - 4, 8, 8, 2, 1.5f); g.setColour (col::dim); g.drawText ("Kick", leg.withTrimmedLeft (13), juce::Justification::left); g.drawText ("Bass", leg.withTrimmedLeft (73), juce::Justification::left);
}

// ---- step strip: edits the same text patterns the presets use --------------------------------------
juce::StringArray Steps::bars() const { return juce::StringArray::fromTokens (p.sound().home[(size_t) slot()], "|", ""); }
// One beat as tokens: a slot character plus its {pitch} modifier.
struct BeatTok { bool mix = false; juce::StringArray c, m; };
static BeatTok tokenise (const juce::String& beat)
{
    BeatTok t; for (int i = 0; i < beat.length(); ++i) { const auto ch = beat[i]; if (ch == '[' || ch == ']') { t.mix = t.mix || ch == '['; continue; }
        if (ch == '{') { const int j = beat.indexOfChar (i, '}'); if (j < 0 || t.m.isEmpty()) break; t.m.set (t.m.size() - 1, beat.substring (i + 1, j)); i = j; continue; }
        t.c.add (juce::String::charToString (ch)); t.m.add ({}); }
    return t;
}
static juce::String join (const BeatTok& t)
{
    juce::String s; for (int i = 0; i < t.c.size(); ++i) { if (t.mix && i == 2) s << "["; s << t.c[i]; if (t.m[i].isNotEmpty()) s << "{" << t.m[i] << "}"; } if (t.mix) s << "]"; return s;
}
static juce::StringArray beatsOf (const juce::String& bar)
{
    juce::StringArray out; juce::String cur; int d = 0; for (auto ch : bar + " ") { if (ch == '{') ++d; if (ch == '}') --d; if (ch == ' ' && d == 0) { if (cur.isNotEmpty()) out.add (cur); cur.clear(); } else cur << juce::String::charToString (ch); } return out;
}
std::vector<Steps::Cell> Steps::cells() const
{
    std::vector<Cell> v; const auto bs = bars(); if (bs.isEmpty()) return v; const auto beats = beatsOf (bs[juce::jlimit (0, bs.size() - 1, bar)]); const float bw = (float) getWidth() / 4;
    for (int b = 0; b < beats.size() && b < 4; ++b)
    {
        const auto t = tokenise (beats[b]); const int n = t.c.size(); float x = (float) b * bw;
        for (int i = 0; i < n; ++i) { const float w = t.mix ? (i < 2 ? bw / 4 : bw / 6) : bw / (float) n; v.push_back ({ b, i, x, w, (char) t.c[i][0], n, t.m[i] }); x += w; }
    }
    return v;
}
int Steps::cellAt (float x) const { const auto c = cells(); for (size_t i = 0; i < c.size(); ++i) if (x >= c[i].x && x < c[i].x + c[i].w) return (int) i; return -1; }
void Steps::edit (const Cell& c, std::function<void (juce::StringArray&, juce::StringArray&, int)> fn)
{
    auto bs = bars(); const int bi = juce::jlimit (0, bs.size() - 1, bar); auto beats = beatsOf (bs[bi]); auto t = tokenise (beats[c.beat]);
    fn (t.c, t.m, c.idx); beats.set (c.beat, join (t)); bs.set (bi, beats.joinIntoString (" ")); p.setPattern (slot(), bs.joinIntoString ("|")); repaint();
}
void Steps::put (const Cell& c, char to)
{
    edit (c, [to] (juce::StringArray& ch, juce::StringArray& m, int i) { ch.set (i, juce::String::charToString ((juce::juce_wchar) to)); if (! juce::String ("bBg^").containsChar (to)) m.set (i, {});
        if (to == '.' || to == 'K' || to == 'k') for (int j = i + 1; j < ch.size() && ch[j] == "-"; ++j) ch.set (j, "."); });
}
void Steps::mouseMove (const juce::MouseEvent& e) { const int h = cellAt ((float) e.x); if (h != hover) { hover = h; repaint(); } }
void Steps::mouseDown (const juce::MouseEvent& e)
{
    const int i = cellAt ((float) e.x); if (i < 0) return; const auto c = cells()[(size_t) i]; const bool k = c.c == 'K' || c.c == 'k';
    if (! e.mods.isPopupMenu()) { if (! k) put (c, c.c == '.' ? 'B' : c.c == 'B' ? 'b' : c.c == 'b' ? 'g' : '.'); return; }
    juce::PopupMenu m; const bool slide = c.mod.startsWith ("~"); const int semis = c.mod.upToFirstOccurrenceOf ("?", false, false).removeCharacters ("~").getIntValue();
    const int chance = c.mod.containsChar ('?') ? c.mod.fromFirstOccurrenceOf ("?", false, false).getIntValue() : 100;
    if (k) m.addItem (20, c.c == 'K' ? "Make it a quiet kick" : "Make it a full kick");
    else
    {
        m.addItem (1, "Full note"); m.addItem (2, "Soft note"); m.addItem (3, "Ghost note"); m.addItem (4, "Octave glide"); m.addItem (5, "Hold previous note", c.idx > 0 || c.beat > 0); m.addItem (6, "Rest");
        juce::PopupMenu pitch; static const int iv[] { -12, -7, -5, -2, -1, 0, 1, 3, 5, 7, 10, 12 };
        for (int j = 0; j < 12; ++j) pitch.addItem (100 + j, iv[j] == 0 ? juce::String ("Root") : (iv[j] > 0 ? "+" : "") + juce::String (iv[j]), true, iv[j] == semis);
        m.addSubMenu ("Pitch", pitch); m.addItem (21, "Slide into this note", true, slide);
        juce::PopupMenu ch; static const int cv[] { 100, 75, 50, 25 }; for (int j = 0; j < 4; ++j) ch.addItem (200 + j, j == 0 ? juce::String ("Always") : juce::String (cv[j]) + "% of bars", true, cv[j] == chance);
        m.addSubMenu ("Plays", ch);
    }
    m.addSeparator(); m.addSectionHeader ("This beat"); m.addItem (10, "Sixteenths"); m.addItem (11, "Triplets"); m.addItem (12, "Thirty-seconds"); m.addItem (13, "Kick only");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe = juce::Component::SafePointer<Steps> (this), c, slide, semis, chance] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto setMod = [&] (int st, bool sl, int pc) { safe->edit (c, [st, sl, pc] (juce::StringArray& ch, juce::StringArray& m, int i) { if (! juce::String ("bBg^").containsChar (ch[i][0])) ch.set (i, "B");
            m.set (i, juce::String (sl ? "~" : "") + (st == 0 ? juce::String() : (st > 0 ? "+" : "") + juce::String (st)) + (pc < 100 ? "?" + juce::String (pc) : juce::String())); }); };
        static const int iv[] { -12, -7, -5, -2, -1, 0, 1, 3, 5, 7, 10, 12 }, cv[] { 100, 75, 50, 25 };
        if (r >= 200) { setMod (semis, slide, cv[r - 200]); return; }
        if (r >= 100) { setMod (iv[r - 100], slide, chance); return; }
        if (r == 21) { setMod (semis, ! slide, chance); return; }
        if (r == 20) { safe->put (c, c.c == 'K' ? 'k' : 'K'); return; }
        if (r < 10) { safe->put (c, "BbgB^-."[r == 4 ? 4 : r == 5 ? 5 : r == 6 ? 6 : r - 1]); return; }
        auto bs = safe->bars(); const int b = juce::jlimit (0, bs.size() - 1, safe->bar); auto beats = beatsOf (bs[b]); beats.set (c.beat, r == 10 ? "KbBB" : r == 11 ? "KbB" : r == 12 ? "K.bbbbbb" : "K..."); bs.set (b, beats.joinIntoString (" ")); safe->p.setPattern (safe->slot(), bs.joinIntoString ("|")); safe->repaint();
    });
}
void Steps::paint (juce::Graphics& g)
{
    const float H = (float) getHeight(); const auto cs = cells();
    for (size_t i = 0; i < cs.size(); ++i)
    {
        const auto& c = cs[i]; const auto r = juce::Rectangle<float> (c.x, 0, c.w, H).reduced (2, 0); const bool held = c.c == '-'; g.setColour ((int) i == hover ? juce::Colour (0xff23262d) : col::panel); g.fillRoundedRectangle (r, 4);
        if (c.c == 'K' || c.c == 'k') { g.setColour (c.c == 'k' ? col::kick.withAlpha (.55f) : col::kick); g.fillRoundedRectangle (r, 4); g.setColour (col::bg); g.setFont (font (15, true)); g.drawText (c.c == 'k' ? "k" : "K", r, juce::Justification::centred); continue; }
        if (c.c == '.') { g.setColour (col::ring); g.fillEllipse (r.getCentreX() - 2, r.getCentreY() - 2, 4, 4); continue; }
        const float lv = c.c == 'g' ? .28f : c.c == 'b' ? .62f : 1.f; auto b = r.withTop (r.getBottom() - (held ? H * .22f : H * (.25f + .7f * lv))); if (held) b = b.withLeft (b.getX() - 6); g.setColour (held ? col::bass.withAlpha (.5f) : col::bass.withAlpha (.45f + .55f * lv)); g.fillRoundedRectangle (b, 4);
        if (c.c == '^') { g.setColour (col::bg); g.setFont (font (12, true)); g.drawText ("+12", r, juce::Justification::centred); }
        if (c.mod.isNotEmpty()) { const auto pitch = c.mod.upToFirstOccurrenceOf ("?", false, false), pc = c.mod.fromFirstOccurrenceOf ("?", false, false); g.setColour (col::bg); g.setFont (font (12, true));
            if (pitch.isNotEmpty()) g.drawText (pitch, r, juce::Justification::centred); if (pc.isNotEmpty()) g.drawText (pc + "%", r.withTrimmedTop (r.getHeight() * .5f), juce::Justification::centred); }
    }
    if (playhead >= 0) { const float x = playhead / 16 * (float) getWidth(); g.setColour (col::text); g.fillRect (x - 1, 0.f, 2.f, H); }
}
void MidiDrag::paint (juce::Graphics& g) { const auto r = getLocalBounds().toFloat().reduced (.5f); g.setColour (isMouseOver (true) ? juce::Colour (0xff272a32) : col::panel); g.fillRoundedRectangle (r, 4); g.setColour (col::ring); const float d[] { 4, 3 }; juce::Path q, o; q.addRoundedRectangle (r, 4); juce::PathStrokeType (1).createDashedStroke (o, q, d, 2); g.fillPath (o); g.setColour (col::text); g.setFont (font (13.5f)); g.drawText ("Drag MIDI", r, juce::Justification::centred); }
void MidiDrag::mouseDrag (const juce::MouseEvent& e)
{
    if (busy || e.getDistanceFromDragStart() < 5) return; busy = true;
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Nightroot"); dir.createDirectory();
    for (const auto& f : dir.findChildFiles (juce::File::findFiles, false, "*.mid")) if (f.getLastModificationTime() < juce::Time::getCurrentTime() - juce::RelativeTime::days (1)) f.deleteFile();
    const auto f = dir.getNonexistentChildFile ("Nightroot " + juce::File::createLegalFileName (p.sound().name), ".mid"); const auto m = p.midiFile (8);
    if (f.replaceWithData (m.getData(), m.getSize())) juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
}

NightrootEditor::NightrootEditor (NightrootProcessor& q) : AudioProcessorEditor (q), proc (q), preview (q, "preview", "Preview", col::text), fill (q, "seq_fill", "Fill", col::bass), kMute (q, "kick_mute", "Mute kick", col::kick), bMute (q, "bass_mute", "Mute bass", col::bass), lock (q, "phase_lock", "Phase lock", col::text), mono (q, "mono", "Mono", col::text), scope (q), steps (q), midi (q), split (q, "split_outs", "Split outputs", col::text),
    slotAtt (*q.apvts.getParameter ("seq_slot"), [this] (float v) { for (int i = 0; i < 4; ++i) slots[i].setToggleState (i == (int) v, juce::dontSendNotification); steps.bar = 0; steps.repaint(); })
{
    setLookAndFeel (&look); addAndMakeVisible (page); for (auto* c : std::initializer_list<juce::Component*> { &presets, &root, &prev, &next, &dice, &preview, &fill, &kMute, &bMute, &lock, &mono, &scope, &steps, &midi }) page.addAndMakeVisible (c);
    for (auto* b : { &prev, &next, &dice }) b->setWantsKeyboardFocus (false); presets.setTitle ("Preset"); root.setTitle ("Root note"); root.setTooltip ("Root of kick and bass. F to G# is the usual range; lower notes are quieter on most systems."); preview.setTooltip ("Plays while your DAW is stopped."); fill.setTooltip ("Plays the preset's turnaround bars while on."); dice.setTooltip ("New choice of variations. The main pattern stays."); lock.setTooltip ("Trims the kick's sweep so its phase meets the first bass note.");
    int st = -1; for (int i = 0; i < nr::kNumPresets; ++i) { if (nr::kPresets[i].style != st) { st = nr::kPresets[i].style; presets.addSectionHeading (nr::kStyleNames[st]); } presets.addItem (nr::kPresets[i].name, i + 1); }
    presets.onChange = [this] { const int i = presets.getSelectedId() - 1; if (i >= 0) { proc.loadPreset (i); steps.bar = 0; steps.repaint(); } };
    prev.onClick = [this] { presets.setSelectedId ((proc.presetIndex() + nr::kNumPresets - 1) % nr::kNumPresets + 1); }; next.onClick = [this] { presets.setSelectedId ((proc.presetIndex() + 1) % nr::kNumPresets + 1); }; dice.onClick = [this] { proc.dice(); };
    if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter ("root"))) root.addItemList (c->choices, 1); rootAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "root", root);
    for (int i = 0; i < 4; ++i) { slots[i].setButtonText (juce::String::charToString ((juce::juce_wchar) ('A' + i))); slots[i].setTitle ("Pattern " + slots[i].getButtonText()); slots[i].setWantsKeyboardFocus (false); slots[i].setColour (juce::TextButton::buttonOnColourId, col::text); slots[i].onClick = [this, i] { slotAtt.setValueAsCompleteGesture ((float) i); }; page.addAndMakeVisible (slots[i]); }
    slotAtt.sendInitialUpdate();
    auto mk = [this] (std::vector<std::unique_ptr<Dial>>& v, std::initializer_list<const char*> ids, juce::Colour c, bool big = false) { for (auto* id : ids) { v.push_back (std::make_unique<Dial> (proc, id, big, c)); page.addChildComponent (*v.back()); } };
    mk (front, { "macro_dark", "macro_depth" }, col::text, true); mk (front, { "seq_into", "bass_pluck", "bass_length", "seq_roll", "seq_vary", "mix_density" }, col::text); for (auto& d : front) d->setVisible (true);
    mk (drawer[0], { "kick_sweep", "kick_speed", "kick_zap", "kick_click", "kick_drive", "kick_tone", "kick_hold", "kick_fall", "kick_attack", "kick_dip", "kick_ghost" }, col::kick); mk (drawer[2], { "bass_cut", "bass_reso", "bass_decay", "bass_sustain", "bass_hollow", "bass_fm", "bass_index", "bass_dirt", "bass_punch" }, col::bass);
    mk (drawer[4], { "seq_swing", "seq_push2", "seq_push3", "seq_push4", "seq_drop", "seq_move", "seq_moves", "seq_handoff", "seq_cycle", "mix_trim" }, col::text); mk (drawer[5], { "seq_slide", "sub_follow", "talk_depth", "talk_rate", "motion_depth", "motion_cycle", "seq_morph", "morph_len" }, col::bass);
    mk (drawer[6], { "rum_level", "rum_time", "rum_tone", "rum_drive" }, col::kick);
    mk (drawer[7], { "mix_kick", "mix_bass", "mix_sub", "mix_mid", "mix_translate", "mix_width", "mix_room", "echo_level", "echo_time", "echo_fb", "echo_throw", "mix_out" }, col::text);
    for (int m = 0; m < 2; ++m)
    {
        auto& f = fm[m]; f.prefix = m == 0 ? "kfm_" : "bfm_"; const auto c = m == 0 ? col::kick : col::bass; f.picker = std::make_unique<AlgoPicker> (proc, m == 0 ? "kfm_algo" : "bfm_algo", c); page.addChildComponent (*f.picker);
        auto add = [&] (int pg, const juce::String& id) { const auto full = f.prefix + id; f.dials[pg].push_back (std::make_unique<Dial> (proc, full.toRawUTF8(), false, c)); page.addChildComponent (*f.dials[pg].back()); };
        for (auto* id : { "mix", "tone", "time", "ftype", "fcut", "freso", "fenv", "fdec" }) add (0, id);
        for (int o = 0; o < 4; ++o) for (auto* id : { "wave", "coarse", "fine", "fixed", "hz", "level", "fb", "phase", "att", "dec", "sus", "rel", "loop", "vel", "sweep", "lfo" }) add (1 + o, juce::String::charToString ((juce::juce_wchar) ('a' + o)) + "_" + id);
        for (auto* id : { "lmode", "lwave", "lhz", "lsync", "lpitch", "ldest", "lamt" }) add (5, id); if (m == 1) { add (5, "pitch"); add (5, "ptime"); }
        const char* names[] { "Main", "A", "B", "C", "D", m == 0 ? "LFO" : "Mod" }; for (int i = 0; i < 6; ++i) { auto& b = f.page[i]; b.setButtonText (names[i]); b.setWantsKeyboardFocus (false); b.setColour (juce::TextButton::buttonOnColourId, c); b.onClick = [this, m, i] { showFmPage (m, i); }; page.addChildComponent (b); }
    }
    for (int m = 0; m < 2; ++m)
    {
        const juce::String pre = m == 0 ? "ksh_" : "bsh_"; const auto c = m == 0 ? col::kick : col::bass; tiles[m] = std::make_unique<ShapeTiles> (proc, m, c); tiles[m]->onPage = [this, m] (int i) { showShapePage (m, i); }; page.addChildComponent (*tiles[m]);
        auto add = [&] (int pg, std::initializer_list<const char*> ids) { for (auto* id : ids) { shape[m][pg].push_back (std::make_unique<Dial> (proc, (pre + id).toRawUTF8(), false, c)); page.addChildComponent (*shape[m][pg].back()); } };
        add (0, { "ftype", "fcut", "freso", "ftrack", "fvel", "fenv", "fatt", "fdec", "fsus", "frel" }); add (1, { "aon", "aatt", "adec", "asus", "arel" }); add (2, { "pstart", "patt", "ppeak", "pdec", "psus", "prel", "pend" }); if (m == 1) { add (1, { "asub" }); add (2, { "psub" }); }
    }
    split.setTooltip ("Takes kick and bass off the main output when their own outputs are switched on in your DAW."); page.addChildComponent (split); outHint.setFont (font (13.5f)); outHint.setColour (juce::Label::textColourId, col::dim); outHint.setInterceptsMouseClicks (false, false); outHint.setJustificationType (juce::Justification::topLeft);
    outHint.setText ("Kick and Bass have their own stereo outputs. In your DAW, route them to two tracks. Split outputs then takes them off the main output, so you don't hear them twice.", juce::dontSendNotification); page.addChildComponent (outHint);
    fmHint.setFont (font (14)); fmHint.setColour (juce::Label::textColourId, col::dim); fmHint.setInterceptsMouseClicks (false, false); page.addChildComponent (fmHint);
    const char* names[] { "Kick", "Kick FM", "Bass", "Bass FM", "Sequence", "Motion", "Rumble", "Mix" }; for (int i = 0; i < 8; ++i) { tabs[i].setButtonText (names[i]); tabs[i].setWantsKeyboardFocus (false); tabs[i].setColour (juce::TextButton::buttonOnColourId, i < 2 || i == 6 ? col::kick : i == 2 || i == 3 || i == 5 ? col::bass : col::text); tabs[i].onClick = [this, i] { showTab (i); }; page.addAndMakeVisible (tabs[i]); }
    showTab (0); refreshPreset(); setResizable (true, true); setResizeLimits (720, 640, 1800, 1600); if (auto* c = getConstrainer()) c->setFixedAspectRatio (900.0 / 800.0); setSize (900, 800); startTimerHz (30);
}
NightrootEditor::~NightrootEditor() { setLookAndFeel (nullptr); }
void NightrootEditor::showTab (int t)
{
    tab = t; for (int i = 0; i < 8; ++i) { tabs[i].setToggleState (i == t, juce::dontSendNotification); for (auto& d : drawer[i]) d->setVisible (i == t); }
    for (int m = 0; m < 2; ++m) { showFmPage (m, fm[m].shown); showShapePage (m, tiles[m]->shown); } split.setVisible (t == 7); outHint.setVisible (t == 7);
}
void NightrootEditor::showShapePage (int m, int pg)
{
    const bool on = tab == 2 * m; tiles[m]->shown = pg; tiles[m]->setVisible (on); tiles[m]->repaint(); for (auto& d : drawer[2 * m]) d->setVisible (on && pg == 0); for (int i = 0; i < 3; ++i) for (auto& d : shape[m][i]) d->setVisible (on && pg == i + 1);
}
void NightrootEditor::showFmPage (int m, int pg)
{
    auto& f = fm[m]; f.shown = pg; const bool on = tab == 1 + 2 * m; f.picker->setVisible (on); f.picker->op = pg >= 1 && pg <= 4 ? pg - 1 : -1; f.picker->repaint();
    for (int i = 0; i < 6; ++i) { f.page[i].setVisible (on); f.page[i].setToggleState (i == pg, juce::dontSendNotification); for (auto& d : f.dials[i]) d->setVisible (on && i == pg); }
}
void NightrootEditor::refreshPreset() { const int i = proc.presetIndex(); if (i != shown) { shown = i; presets.setSelectedId (i + 1, juce::dontSendNotification); steps.repaint(); } }
void NightrootEditor::timerCallback()
{
    for (int m = 0; m < 2; ++m)                                       // dim what has no effect right now, and say so when FM is off
    {
        auto& f = fm[m]; if (tab != 1 + 2 * m) continue; auto val = [&] (const juce::String& id) { return proc.value ((f.prefix + id).toRawUTF8()); };
        if (f.shown >= 1 && f.shown <= 4) { auto& d = f.dials[f.shown]; const bool fixed = val (juce::String::charToString ((juce::juce_wchar) ('a' + f.shown - 1)) + "_fixed") > .5f; d[1]->setAlpha (fixed ? .35f : 1.f); d[2]->setAlpha (fixed ? .35f : 1.f); d[4]->setAlpha (fixed ? 1.f : .35f); }
        if (f.shown == 5) { const bool tempo = val ("lmode") > 1.5f; f.dials[5][2]->setAlpha (tempo ? .35f : 1.f); f.dials[5][3]->setAlpha (tempo ? 1.f : .35f); }
        const juce::String h = val ("mix") <= 0 ? juce::String ("FM amount is at 0, so the operators are silent. Turn it up on the Main page.") : juce::String(); if (fmHint.getText() != h) fmHint.setText (h, juce::dontSendNotification);
    }
    for (int m = 0; m < 2; ++m)                                       // sections that replace older knobs: dim whichever has no effect
    {
        if (tab != 2 * m) continue; tiles[m]->refresh(); const juce::String pre = m == 0 ? "ksh_" : "bsh_"; auto val = [&] (const char* id) { return proc.value ((pre + id).toRawUTF8()); }; const bool flt = val ("ftype") > .5f, amp = val ("aon") > .5f;
        auto dim = [] (Dial& d, bool off) { d.setAlpha (off ? .35f : 1.f); }; for (size_t i = 1; i < shape[m][0].size(); ++i) dim (*shape[m][0][i], ! flt); for (size_t i = 1; i < shape[m][1].size(); ++i) dim (*shape[m][1][i], ! amp);
        if (m == 0) for (int i : { 6, 7, 8 }) dim (*drawer[0][(size_t) i], amp); else { for (int i : { 0, 1, 2 }) dim (*drawer[2][(size_t) i], flt); dim (*drawer[2][3], amp); dim (*drawer[2][8], amp && val ("asub") > .5f); dim (*front[3], flt); }
    }
    { const bool v = (tab == 1 || tab == 3) && (fm[tab / 2].shown == 0); if (fmHint.isVisible() != v) fmHint.setVisible (v); }
    refreshPreset(); const float s = proc.engine.status.step; const bool live = s >= 0; bool rp = live != scope.live; scope.live = live; if (proc.engine.capture.fetch()) { scope.frame = proc.engine.capture.frame(); rp = true; } if (rp) scope.repaint();
    const int n = juce::jmax (1, steps.bars().size()), b = live ? (int) nr::pmod (proc.engine.status.bar, n) : steps.bar; if (s != steps.playhead || b != steps.bar) { steps.playhead = s; steps.bar = b; steps.repaint(); }
}
void NightrootEditor::paint (juce::Graphics& g) { g.fillAll (col::bg); g.addTransform (page.getTransform()); g.setColour (col::text); g.setFont (font (21, true)); g.drawText ("Nightroot", 20, 14, 130, 28, juce::Justification::left); g.setColour (col::line); g.fillRect (20, 462, 860, 1); }
void NightrootEditor::resized()
{
    page.setBounds (0, 0, 900, 800); page.setTransform (juce::AffineTransform::scale ((float) getWidth() / 900.f)); page.setInterceptsMouseClicks (false, true);
    prev.setBounds (150, 14, 28, 28); presets.setBounds (182, 14, 190, 28); next.setBounds (376, 14, 28, 28); root.setBounds (420, 14, 118, 28); lock.setBounds (552, 14, 90, 28); mono.setBounds (648, 14, 60, 28); preview.setBounds (790, 14, 90, 28); dice.setBounds (714, 14, 60, 28);
    scope.setBounds (20, 54, 860, 180); for (int i = 0; i < 4; ++i) slots[i].setBounds (20 + i * 32, 246, 28, 26); fill.setBounds (156, 246, 60, 26); kMute.setBounds (590, 246, 88, 26); bMute.setBounds (684, 246, 88, 26); midi.setBounds (778, 246, 102, 26); steps.setBounds (20, 280, 860, 52);
    front[0]->setBounds (20, 340, 130, 118); front[1]->setBounds (150, 340, 130, 118); for (int i = 0; i < 6; ++i) front[(size_t) (i + 2)]->setBounds (296 + i * 98, 350, 96, 104);
    for (int i = 0; i < 8; ++i) tabs[i].setBounds (20 + i * 108, 474, 104, 26);
    auto grid = [] (std::vector<std::unique_ptr<Dial>>& d, int y, int cols) { for (size_t i = 0; i < d.size(); ++i) d[i]->setBounds (20 + (int) i % cols * 107, y + (int) i / cols * 106, 103, 102); };
    for (auto& d : drawer) grid (d, 516, 8);
    for (auto& f : fm) { f.picker->setBounds (20, 512, 560, 64); for (int i = 0; i < 6; ++i) f.page[i].setBounds (592 + i * 48, 530, 45, 28); for (auto& d : f.dials) grid (d, 584, 8); }
    for (int m = 0; m < 2; ++m) { grid (drawer[2 * m], 584, 8); tiles[m]->setBounds (20, 510, 860, 66); for (auto& d : shape[m]) grid (d, 584, 8); }
    split.setBounds (460, 636, 120, 30); outHint.setBounds (592, 628, 288, 72);
    fmHint.setBounds (20, 700, 860, 30);
}
