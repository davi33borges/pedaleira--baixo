#include "PluginEditor.h"
#if JucePlugin_Build_Standalone
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif

using namespace juce;
using namespace ui;

static const std::map<std::string, std::vector<std::string>> kSummary = {
    {"gate", {"thresh", "release"}}, {"comp", {"ratio", "thresh"}}, {"oct", {"sub1", "up"}}, {"drive", {"type", "gain"}},
    {"eq", {"b1g", "b3g"}}, {"amp", {"model", "gain"}}, {"cab", {"type", "mix"}}, {"chorus", {"rate", "mix"}},
    {"delay", {"time", "mix"}}, {"reverb", {"type", "mix"}} };

static String U(const std::string& s) { return String(CharPointer_UTF8(s.c_str())); }

/** Mesmo formato de valores do app Android. */
static String formatValue(const fx::Param& p, float v) {
    if (p.type == fx::CHOICE) { auto ch = StringArray::fromTokens(U(p.choices), "|", ""); return ch[roundToInt(v)]; }
    if (p.type == fx::TOGGLE) return v > 0.5f ? "Ligado" : "Desligado";
    const String u = U(p.unit);
    if (u == "Hz") return v >= 1000 ? String(v / 1000, 1) + "k Hz" : String(roundToInt(v)) + " Hz";
    if (u == "dB") return (v > 0.05f ? "+" : "") + String(v, 1) + " dB";
    if (u == ":1") return String(v, 1) + ":1";
    if (u == "Q") return "Q " + String(v, 2);
    if (u == "s") return String(v, 1) + " s";
    if (u == "%") return String(roundToInt(v)) + "%";
    if (u == "ms") return v < 10 ? String(v, 1) + " ms" : String(roundToInt(v)) + " ms";
    if (p.max - p.min <= 5) return String(v, 2) + " " + u;
    return String(roundToInt(v)) + " " + u;
}

// ------------------------------------------------------------------ visual

BlueLook::BlueLook() {
    setColour(Label::textColourId, Ink);
    setColour(TextButton::textColourOffId, Ink);
    setColour(TextButton::textColourOnId, Deep);
    setColour(TextButton::buttonColourId, Glass);
    setColour(TextButton::buttonOnColourId, Cyan);
    setColour(ComboBox::backgroundColourId, Glass);
    setColour(ComboBox::textColourId, Ink);
    setColour(ComboBox::outlineColourId, Stroke);
    setColour(ComboBox::arrowColourId, Ink);
    setColour(PopupMenu::backgroundColourId, Colour(0xFF26519A));
    setColour(PopupMenu::textColourId, Ink);
    setColour(PopupMenu::highlightedBackgroundColourId, Cyan);
    setColour(PopupMenu::highlightedTextColourId, Deep);
    setColour(Slider::textBoxTextColourId, InkDim);
    setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour(Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour(Label::outlineColourId, Colours::transparentBlack);
    setColour(Slider::textBoxHighlightColourId, Cyan.withAlpha(0.4f));
    setColour(ToggleButton::textColourId, Ink);
    setColour(ToggleButton::tickColourId, Cyan);
    setColour(ScrollBar::thumbColourId, GlassHi);
    setColour(AlertWindow::backgroundColourId, Colour(0xFF26519A));
    setColour(AlertWindow::textColourId, Ink);
    setColour(TextEditor::backgroundColourId, Glass);
    setColour(TextEditor::textColourId, Ink);
    setColour(ResizableWindow::backgroundColourId, Colour(0xFF2A5BB5));
}

void BlueLook::drawRotarySlider(Graphics& g, int x, int y, int w, int h, float pos, float start, float end, Slider& s) {
    auto r = Rectangle<float>((float)x, (float)y, (float)w, (float)h).reduced(4);
    const float rad = jmin(r.getWidth(), r.getHeight()) / 2 - 3, cx = r.getCentreX(), cy = r.getCentreY();
    Path track; track.addCentredArc(cx, cy, rad, rad, 0, start, end, true);
    g.setColour(Stroke); g.strokePath(track, PathStrokeType(4, PathStrokeType::curved, PathStrokeType::rounded));
    const bool bip = s.getProperties()["bipolar"];
    const float a0 = bip ? (start + end) / 2 : start, a1 = start + pos * (end - start);
    Path val; val.addCentredArc(cx, cy, rad, rad, 0, jmin(a0, a1), jmax(a0, a1), true);
    g.setColour(Cyan); g.strokePath(val, PathStrokeType(4, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour(GlassHi); g.fillEllipse(cx - rad * 0.72f, cy - rad * 0.72f, rad * 1.44f, rad * 1.44f);
    juce::Line<float> l(cx + rad * 0.2f * std::sin(a1), cy - rad * 0.2f * std::cos(a1), cx + rad * 0.62f * std::sin(a1), cy - rad * 0.62f * std::cos(a1));
    g.setColour(Ink); g.drawLine(l, 2.5f);
}

void BlueLook::drawButtonBackground(Graphics& g, Button& b, const Colour&, bool over, bool down) {
    auto r = b.getLocalBounds().toFloat().reduced(1);
    const bool on = b.getToggleState();
    g.setColour(on ? Cyan : (down ? GlassHi : over ? Glass.brighter(0.1f) : Glass));
    g.fillRoundedRectangle(r, 10);
    g.setColour(on ? Cyan : Stroke); g.drawRoundedRectangle(r, 10, 1);
}

void BlueLook::drawComboBox(Graphics& g, int w, int h, bool, int, int, int, int, ComboBox&) {
    auto r = Rectangle<float>(0, 0, (float)w, (float)h).reduced(1);
    g.setColour(Glass); g.fillRoundedRectangle(r, 8);
    g.setColour(Stroke); g.drawRoundedRectangle(r, 8, 1);
    Path p; p.addTriangle((float)w - 18, (float)h / 2 - 3, (float)w - 8, (float)h / 2 - 3, (float)w - 13, (float)h / 2 + 3);
    g.setColour(Ink); g.fillPath(p);
}

static void glass(Graphics& g, Rectangle<float> r, float radius, Colour fill = Glass) {
    g.setColour(fill); g.fillRoundedRectangle(r, radius);
    g.setColour(Stroke); g.drawRoundedRectangle(r, radius, 1);
}

// ------------------------------------------------------------------ pedal

Rectangle<float> PedalView::footswitch() const {
    auto b = getLocalBounds().toFloat();
    const float d = jmin(56.f, b.getWidth() * 0.5f);
    return { b.getCentreX() - d / 2, b.getBottom() - d - 14, d, d };
}

void PedalView::paint(Graphics& g) {
    auto& p = editor.proc;
    auto& e = *p.chain.effects[(size_t)fxIndex];
    const bool on = p.isOn(fxIndex);
    auto b = getLocalBounds().toFloat().reduced(2);
    g.setColour(on ? Colours::white.withAlpha(0.2f) : Glass); g.fillRoundedRectangle(b, 16);
    g.setColour(on ? Cyan : Stroke); g.drawRoundedRectangle(b, 16, on ? 2.f : 1.f);
    auto t = b.reduced(12);
    g.setColour(on ? Ok : Colours::black.withAlpha(0.35f)); g.fillEllipse(t.getX(), t.getY() + 2, 10, 10);
    g.setColour(InkDim); g.setFont(FontOptions(12.f)); g.drawText(String(position + 1), (int)t.getX() + 16, (int)t.getY(), 30, 14, Justification::left);
    g.setColour(Ink); g.setFont(FontOptions(16.f, Font::bold));
    g.drawFittedText(U(e.name), (int)t.getX(), (int)t.getY() + 20, (int)t.getWidth(), 40, Justification::topLeft, 2);
    float y = t.getY() + 64;
    auto it = kSummary.find(e.id);
    if (it != kSummary.end())
        for (auto& key : it->second)
            for (size_t i = 0; i < e.params.size(); ++i)
                if (e.params[i].key == key) {
                    String val = formatValue(e.params[i], p.getValue(fxIndex, (int)i));
                    if (e.id == "delay" && key == "time" && p.getValue(fxIndex, 1) > 0.5f)
                        val = "TAP " + formatValue(e.params[2], p.getValue(fxIndex, 2));
                    g.setColour(on ? Ink : InkDim); g.setFont(FontOptions(Font::getDefaultMonospacedFontName(), 14.f, Font::plain));
                    g.drawText(val, (int)t.getX(), (int)y, (int)t.getWidth(), 18, Justification::left);
                    g.setColour(InkDim); g.setFont(FontOptions(11.f));
                    g.drawText(U(e.params[i].name), (int)t.getX(), (int)y + 17, (int)t.getWidth(), 14, Justification::left);
                    y += 36;
                }
    if (on && (e.id == "comp" || e.id == "gate")) {
        const float m = p.chain.fxMeters[(size_t)fxIndex];
        const float frac = jlimit(0.f, 1.f, e.id == "comp" ? m / 20.f : m);
        Rectangle<float> bar(t.getX(), y + 4, t.getWidth(), 6);
        g.setColour(Colours::black.withAlpha(0.3f)); g.fillRoundedRectangle(bar, 3);
        g.setColour(Amber); g.fillRoundedRectangle(bar.withWidth(bar.getWidth() * frac), 3);
    }
    auto fs = footswitch();
    g.setColour(Colours::white); g.fillEllipse(fs);
    g.setColour(on ? Cyan : Colour(0xFF9DBBE8)); g.drawEllipse(fs.reduced(2.5f), 5);
    const String ml = editor.midiLabel(p.onIndex(fxIndex));
    if (ml.isNotEmpty()) { g.setColour(Cyan); g.setFont(FontOptions(10.f)); g.drawText(ml, getLocalBounds().removeFromBottom(14), Justification::centred); }
}

void PedalView::mouseUp(const MouseEvent& ev) {
    if (ev.mods.isPopupMenu()) { editor.midiMenu(editor.proc.onIndex(fxIndex), this); return; }
    if (footswitch().expanded(6).contains(ev.position)) { editor.proc.toggle(fxIndex); repaint(); }
    else editor.openFx(fxIndex);
}

// ------------------------------------------------------------------ painel do efeito

FxPanel::FxPanel(SonarBassEditor& ed, int fx) : editor(ed), fxIndex(fx) {
    auto& p = editor.proc;
    auto& e = *p.chain.effects[(size_t)fx];
    for (auto* b : { &onBtn, &leftBtn, &rightBtn, &resetBtn, &closeBtn }) addAndMakeVisible(b);
    onBtn.setClickingTogglesState(false);
    onBtn.onClick = [this] { editor.proc.toggle(fxIndex); };
    leftBtn.onClick = [this] { editor.proc.move(fxIndex, -1); editor.layoutPedals(); };
    rightBtn.onClick = [this] { editor.proc.move(fxIndex, +1); editor.layoutPedals(); };
    resetBtn.onClick = [this] { editor.proc.resetFx(fxIndex); };
    closeBtn.onClick = [this] { editor.closeOverlay(); };
    if (e.id == "cab") {
        addAndMakeVisible(irBtn);
        irBtn.onClick = [this] {
            chooser = std::make_unique<FileChooser>("Escolha um IR (.wav)", File(), "*.wav;*.aif;*.aiff;*.flac");
            chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this](const FileChooser& fc) {
                auto f = fc.getResult();
                if (f.existsAsFile() && !editor.proc.loadIR(f))
                    AlertWindow::showMessageBoxAsync(MessageBoxIconType::WarningIcon, "IR", juce::String::fromUTF8("Não consegui ler esse arquivo."));
                repaint();
            });
        };
    }
    viewport.setViewedComponent(&content, false);
    viewport.setScrollBarsShown(true, false);
    addAndMakeVisible(viewport);

    for (size_t i = 0; i < e.params.size(); ++i) {
        auto& prm = e.params[i];
        const String id = SonarBassProcessor::paramId(e, prm);
        if (prm.type == fx::CHOICE) {
            Choice c;
            c.c = std::make_unique<ComboBox>();
            c.c->addItemList(StringArray::fromTokens(U(prm.choices), "|", ""), 1);
            c.name = std::make_unique<Label>("", U(prm.name));
            c.name->setFont(FontOptions(13.f, Font::bold));
            content.addAndMakeVisible(*c.c); content.addAndMakeVisible(*c.name);
            c.att = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment>(p.apvts, id, *c.c);
            choices.push_back(std::move(c));
        } else if (prm.type == fx::TOGGLE) {
            Toggle t;
            t.t = std::make_unique<ToggleButton>(U(prm.name));
            content.addAndMakeVisible(*t.t);
            t.att = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment>(p.apvts, id, *t.t);
            toggles.push_back(std::move(t));
        } else {
            Knob k;
            k.param = (int)i;
            k.s = std::make_unique<Slider>(Slider::RotaryVerticalDrag, Slider::TextBoxBelow);
            k.s->setTextBoxStyle(Slider::TextBoxBelow, true, 90, 18);
            k.s->getProperties().set("bipolar", prm.unit == "dB" && prm.min < 0 && prm.max > 0);
            k.s->setPopupMenuEnabled(false);
            k.s->addMouseListener(this, false);
            k.name = std::make_unique<Label>("", U(prm.name));
            k.name->setJustificationType(Justification::centred);
            k.name->setFont(FontOptions(12.f, Font::bold));
            content.addAndMakeVisible(*k.s); content.addAndMakeVisible(*k.name);
            k.att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment>(p.apvts, id, *k.s);
            const fx::Param pc = prm;
            k.s->textFromValueFunction = [pc](double v) { return formatValue(pc, (float)v); };
            k.s->setDoubleClickReturnValue(true, prm.def);
            k.s->updateText();
            knobs.push_back(std::move(k));
        }
    }
    startTimerHz(20);
}

FxPanel::~FxPanel() { for (auto& k : knobs) k.s->removeMouseListener(this); }

void FxPanel::mouseDown(const MouseEvent& ev) {
    if (!ev.mods.isPopupMenu()) return;
    for (auto& k : knobs)
        if (ev.eventComponent == k.s.get()) editor.midiMenu(editor.proc.paramIndex(fxIndex, k.param), k.s.get());
}

void FxPanel::paint(Graphics& g) {
    auto& p = editor.proc;
    auto& e = *p.chain.effects[(size_t)fxIndex];
    auto b = getLocalBounds().toFloat();
    g.setColour(SheetBg); g.fillRoundedRectangle(b, 18);
    g.setColour(Stroke); g.drawRoundedRectangle(b, 18, 1);
    g.setColour(Cyan.withAlpha(0.16f)); g.fillRoundedRectangle(b.withHeight(52), 18);
    const bool on = p.isOn(fxIndex);
    g.setColour(on ? Ok : Colours::black.withAlpha(0.35f)); g.fillEllipse(16, 21, 11, 11);
    g.setColour(Ink); g.setFont(FontOptions(20.f, Font::bold)); g.drawText(U(e.name), 36, 12, 300, 28, Justification::left);
    onBtn.setButtonText(on ? "LIGADO" : "DESLIGADO"); onBtn.setToggleState(on, dontSendNotification);
    if (e.id == "cab") {
        g.setColour(InkDim); g.setFont(FontOptions(12.f));
        g.drawText(p.irFile.existsAsFile() ? "IR: " + p.irFile.getFileName() : "Nenhum IR carregado", irBtn.getBounds().translated(irBtn.getWidth() + 10, 0).withWidth(300), Justification::left);
    }
    if (!meterArea.isEmpty()) {
        glass(g, meterArea, 12, Well);
        const float m = p.chain.fxMeters[(size_t)fxIndex];
        const float frac = jlimit(0.f, 1.f, e.id == "comp" ? m / 20.f : m);
        auto bar = meterArea.reduced(26, 30);
        g.setColour(Colours::black.withAlpha(0.3f)); g.fillRoundedRectangle(bar, 4);
        g.setColour(Amber); g.fillRoundedRectangle(bar.withHeight(bar.getHeight() * frac), 4);
        g.setColour(Ink); g.setFont(FontOptions(11.f, Font::bold));
        g.drawText(e.id == "comp" ? juce::String::fromUTF8("Redução") : "Gate", meterArea.withHeight(24).toNearestInt(), Justification::centred);
        g.setColour(InkDim);
        g.drawText(e.id == "comp" ? "-" + String(roundToInt(m)) + " dB" : (m > 0.5f ? "fechado" : "aberto"),
                   meterArea.withTrimmedTop(meterArea.getHeight() - 24).toNearestInt(), Justification::centred);
    }
    g.setColour(InkDim); g.setFont(FontOptions(11.f));
    g.drawText(juce::String::fromUTF8("Arraste os knobs para cima/baixo · duplo clique volta ao padrão · botão direito: MIDI"),
               getLocalBounds().removeFromBottom(20).reduced(16, 0), Justification::left);
}

void FxPanel::resized() {
    auto r = getLocalBounds().reduced(10);
    auto top = r.removeFromTop(36);
    closeBtn.setBounds(top.removeFromRight(36));
    top.removeFromRight(6);
    for (auto* b : { &resetBtn, &rightBtn, &leftBtn, &onBtn }) { b->setBounds(top.removeFromRight(b == &onBtn ? 110 : 92)); top.removeFromRight(6); }
    r.removeFromTop(12);
    r.removeFromBottom(20);
    auto& e = *editor.proc.chain.effects[(size_t)fxIndex];
    if (e.id == "comp" || e.id == "gate") meterArea = r.removeFromRight(86).toFloat(); else meterArea = {};
    if (e.id == "cab") { irBtn.setBounds(r.removeFromTop(32).removeFromLeft(180)); r.removeFromTop(8); }
    viewport.setBounds(r);
    // conteúdo: escolhas e chaves em cima, knobs em grade
    const int w = r.getWidth() - 12;
    int y = 0, x = 0;
    for (auto& c : choices) {
        c.name->setBounds(x, y, 160, 22);
        c.c->setBounds(x, y + 24, 180, 30);
        x += 200; if (x + 200 > w) { x = 0; y += 62; }
    }
    for (auto& t : toggles) { t.t->setBounds(x, y + 24, 200, 30); x += 220; if (x + 220 > w) { x = 0; y += 62; } }
    if (!choices.empty() || !toggles.empty()) y += 66;
    const int kw = 96, kh = 120, perRow = jmax(1, w / kw);
    for (size_t i = 0; i < knobs.size(); ++i) {
        const int cx = (int)(i % (size_t)perRow) * kw, cy = y + (int)(i / (size_t)perRow) * kh;
        knobs[i].name->setBounds(cx, cy, kw, 18);
        knobs[i].s->setBounds(cx + 6, cy + 18, kw - 12, kh - 22);
    }
    const int rows = (int)((knobs.size() + (size_t)perRow - 1) / (size_t)perRow);
    content.setSize(w, y + rows * kh + 10);
}

// ------------------------------------------------------------------ afinador

TunerPanel::TunerPanel(SonarBassEditor& ed) : editor(ed) {
    for (auto* b : { &minus, &plus, &mute, &close }) addAndMakeVisible(b);
    minus.onClick = [this] { editor.proc.refA = jmax(430.f, editor.proc.refA - 1); repaint(); };
    plus.onClick = [this] { editor.proc.refA = jmin(450.f, editor.proc.refA + 1); repaint(); };
    mute.onClick = [this] { editor.proc.tunerMute = !editor.proc.tunerMute; editor.proc.updateMute(); repaint(); };
    close.onClick = [this] { editor.openTuner(false); };
    startTimerHz(15);
}

void TunerPanel::timerCallback() {
    const float f = editor.proc.chain.detectPitch();
    if (f > 0) { recent.push_back(f); if (recent.size() > 3) recent.erase(recent.begin()); } else recent.clear();
    if (recent.empty()) hz = 0; else { auto s = recent; std::sort(s.begin(), s.end()); hz = s[s.size() / 2]; }
    repaint();
}

void TunerPanel::paint(Graphics& g) {
    auto b = getLocalBounds().toFloat();
    g.setColour(SheetBg); g.fillRoundedRectangle(b, 18);
    g.setColour(Stroke); g.drawRoundedRectangle(b, 18, 1);
    g.setColour(Ink); g.setFont(FontOptions(15.f, Font::bold)); g.drawText("AFINADOR", 18, 14, 200, 24, Justification::left);
    g.setColour(InkDim); g.setFont(FontOptions(13.f));
    g.drawText(juce::String::fromUTF8("Lá = ") + String(roundToInt(editor.proc.refA)) + " Hz", minus.getX() - 110, 14, 100, 28, Justification::right);
    mute.setButtonText(editor.proc.tunerMute ? juce::String::fromUTF8("Saída muda") : juce::String::fromUTF8("Saída ligada"));
    mute.setToggleState(editor.proc.tunerMute, dontSendNotification);
    String note = "-"; float cents = 0;
    if (hz > 0) {
        const float n = 12 * std::log2(hz / editor.proc.refA) + 69; const int r = roundToInt(n);
        const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        note = String(names[((r % 12) + 12) % 12]) + String(r / 12 - 1); cents = (n - r) * 100;
    }
    const bool inTune = hz > 0 && std::abs(cents) <= 3;
    auto c = b.reduced(40, 60);
    g.setColour(inTune ? Ok : Ink); g.setFont(FontOptions(96.f, Font::bold));
    g.drawText(note, c.removeFromTop(c.getHeight() * 0.55f).toNearestInt(), Justification::centred);
    auto bar = c.removeFromTop(50).withSizeKeepingCentre(c.getWidth() * 0.8f, 46);
    g.setColour(Colours::black.withAlpha(0.25f)); g.fillRoundedRectangle(bar, 10);
    for (int k = -50; k <= 50; k += 10) {
        const float x = bar.getCentreX() + k / 50.f * (bar.getWidth() / 2 - 10);
        g.setColour(k == 0 ? Ok : Stroke); g.drawLine(x, bar.getY() + (k == 0 ? 4 : 14), x, bar.getBottom() - (k == 0 ? 4 : 14), k == 0 ? 3.f : 1.5f);
    }
    if (hz > 0) {
        const float x = bar.getCentreX() + jlimit(-50.f, 50.f, cents) / 50.f * (bar.getWidth() / 2 - 10);
        g.setColour(inTune ? Ok : Amber); g.fillRoundedRectangle(x - 5, bar.getY() + 2, 10, bar.getHeight() - 4, 5);
    }
    g.setColour(InkDim); g.setFont(FontOptions(Font::getDefaultMonospacedFontName(), 16.f, Font::plain));
    g.drawText(hz > 0 ? String(cents >= 0 ? "+" : "") + String(roundToInt(cents)) + juce::String::fromUTF8(" cents · ") + String(hz, 1) + " Hz" : "Toque uma corda",
               c.removeFromTop(40).toNearestInt(), Justification::centred);
}

void TunerPanel::resized() {
    auto r = getLocalBounds().reduced(12).removeFromTop(32);
    close.setBounds(r.removeFromRight(36)); r.removeFromRight(8);
    mute.setBounds(r.removeFromRight(120)); r.removeFromRight(8);
    plus.setBounds(r.removeFromRight(36)); r.removeFromRight(4);
    minus.setBounds(r.removeFromRight(36));
}

// ------------------------------------------------------------------ janela principal

SonarBassEditor::SonarBassEditor(SonarBassProcessor& p) : AudioProcessorEditor(&p), proc(p) {
    setLookAndFeel(&look);
    for (int i = 0; i < (int)p.chain.effects.size(); ++i) { auto* pv = new PedalView(*this, i); pedals.add(pv); pedalRow.addAndMakeVisible(pv); }
    pedalViewport.setViewedComponent(&pedalRow, false);
    pedalViewport.setScrollBarsShown(false, true);
    addAndMakeVisible(pedalViewport);
    for (auto* b : { &presetBtn, &prevBtn, &nextBtn, &tunerBtn, &tapBtn, &recBtn }) addAndMakeVisible(b);
    recBtn.onClick = [this] { toggleRec(); };
    recBtn.setColour(TextButton::buttonOnColourId, Danger);
    presetBtn.onClick = [this] { presetMenu(); };
    prevBtn.onClick = [this] { proc.stepPreset(-1); layoutPedals(); };
    nextBtn.onClick = [this] { proc.stepPreset(+1); layoutPedals(); };
    tunerBtn.onClick = [this] { openTuner(!proc.tunerOpen); };
    tapBtn.onClick = [this] { proc.tap(); };
    // botão direito nos botões de baixo: MIDI
    struct RightClick : MouseListener {
        SonarBassEditor& ed; int target;
        RightClick(SonarBassEditor& e, int t) : ed(e), target(t) {}
        void mouseDown(const MouseEvent& ev) override {
            if (!ev.mods.isPopupMenu()) return;
            if (target == SonarBassProcessor::RECORD) ed.recMenu(); else ed.midiMenu(target, ev.eventComponent);
        }
    };
    static std::vector<std::unique_ptr<RightClick>> listeners;
    auto addRc = [this](Button& b, int t) { listeners.push_back(std::make_unique<RightClick>(*this, t)); b.addMouseListener(listeners.back().get(), false); };
    addRc(prevBtn, SonarBassProcessor::PRESET_PREV); addRc(nextBtn, SonarBassProcessor::PRESET_NEXT);
    addRc(tapBtn, SonarBassProcessor::TAP); addRc(tunerBtn, SonarBassProcessor::TUNER); addRc(recBtn, SonarBassProcessor::RECORD);

#if JucePlugin_Build_Standalone
    if (JUCEApplicationBase::isStandaloneApp()) {
        if (auto* h = StandalonePluginHolder::getInstance()) {
            // pedaleira: a entrada sempre toca (sem o "Mute audio input" do JUCE, que também é salvo nas configurações)
            h->processorHasPotentialFeedbackLoop = false;
            h->getMuteInputValue().setValue(false);
        }
        addAndMakeVisible(audioBtn);
        audioBtn.onClick = [this] { audioMenu(); };
        // registro do áudio (ajuda a descobrir por que um driver ASIO não abre)
        auto logFile = proc.presetsFolder().getParentDirectory().getChildFile("registro-audio.txt");
        logFile.deleteFile();
        audioLog = std::make_unique<FileLogger>(logFile, "SonarBass - registro de audio", 0);
        Logger::setCurrentLogger(audioLog.get());
    }
#endif
    setResizable(true, true);
    setResizeLimits(900, 520, 2400, 1400);
    setSize(1200, 640);
    startTimerHz(30);
}

SonarBassEditor::~SonarBassEditor() {
    if (audioLog && Logger::getCurrentLogger() == audioLog.get()) Logger::setCurrentLogger(nullptr);
    setLookAndFeel(nullptr);
}

#if JucePlugin_Build_Standalone
/** Abre um driver ASIO tentando várias combinações (buffer/taxa que o driver aceita, só entradas/saídas 1-2).
    Alguns drivers de fabricante (ex.: Tascam) recusam começar com o buffer herdado de outro driver. */
static bool connectAsioDriver(StandalonePluginHolder* h, const String& driver, String& msg) {
    auto& dm = h->deviceManager;
    Logger::writeToLog("=== Conectar ASIO: " + driver);
    dm.closeAudioDevice();
    Thread::sleep(300);
    dm.setCurrentAudioDeviceType("ASIO", true);
    int preferred = 256; double current = 0; Array<double> rates; Array<int> sizes;
    if (auto* t = dm.getCurrentDeviceTypeObject()) {
        std::unique_ptr<AudioIODevice> probe(t->createDevice(driver, driver));
        if (probe) {
            preferred = probe->getDefaultBufferSize(); rates = probe->getAvailableSampleRates();
            sizes = probe->getAvailableBufferSizes(); current = probe->getCurrentSampleRate();
            Logger::writeToLog("driver: buffer preferido " + String(preferred) + ", taxa atual " + String(current)
                + ", buffers " + String(sizes.size()) + ", entradas " + String(probe->getInputChannelNames().size())
                + ", saidas " + String(probe->getOutputChannelNames().size()));
        }
    }
    Thread::sleep(200);
    struct Try { double sr; int bs; int ins; };
    std::vector<Try> tries;
    for (int ins : { 2, 1 })
        for (double sr : { current, 48000.0, 44100.0 }) {
            if (sr > 0 && !rates.isEmpty() && !rates.contains(sr)) continue;
            bool dup = false; for (auto& t : tries) dup |= (t.sr == sr && t.ins == ins);
            if (dup) continue;
            tries.push_back({ sr, preferred, ins });
            for (int bs : { 128, 256, 512, 64 })
                if (bs != preferred && (sizes.isEmpty() || sizes.contains(bs))) tries.push_back({ sr, bs, ins });
        }
    for (auto& t : tries) {
        AudioDeviceManager::AudioDeviceSetup s;
        s.outputDeviceName = s.inputDeviceName = driver;
        s.sampleRate = t.sr; s.bufferSize = t.bs;
        s.useDefaultInputChannels = s.useDefaultOutputChannels = false;
        s.inputChannels.setRange(0, t.ins, true);
        s.outputChannels.setRange(0, 2, true);
        const String err = dm.setAudioDeviceSetup(s, true);
        Logger::writeToLog("tentativa taxa " + String(t.sr) + " buffer " + String(t.bs) + " entradas " + String(t.ins) + ": "
                           + (err.isEmpty() ? String("OK") : err));
        if (err.isEmpty() && dm.getCurrentAudioDevice() != nullptr) {
            h->saveAudioDeviceState();
            auto* d = dm.getCurrentAudioDevice();
            const double sr = d->getCurrentSampleRate();
            const int lat = d->getInputLatencyInSamples() + d->getOutputLatencyInSamples() + d->getCurrentBufferSizeSamples();
            msg = String::fromUTF8("Conectado: ") + String(sr, 0) + " Hz, buffer " + String(d->getCurrentBufferSizeSamples())
                + String::fromUTF8(" · atraso ≈ ") + String(lat * 1000.0 / sr, 1) + " ms";
            return true;
        }
        Thread::sleep(150);
    }
    msg = String::fromUTF8("O driver não iniciou em nenhuma configuração. Feche outros programas de áudio, abra o Painel do driver, "
                           "confira a taxa (44,1/48 kHz) e tente de novo. Detalhes: menu Áudio / MIDI → Abrir registro de áudio.");
    return false;
}

/** Janela de áudio: escolha da placa ASIO (conecta testando combinações) + ajustes finos do JUCE. */
class AudioSetupPanel : public Component {
public:
    explicit AudioSetupPanel(StandalonePluginHolder* holder) : h(holder) {
        addAndMakeVisible(title); title.setFont(FontOptions(15.f, Font::bold));
        title.setText(String::fromUTF8("Placa de áudio (ASIO, menor atraso)"), dontSendNotification);
        addAndMakeVisible(drivers);
        for (auto* t : h->deviceManager.getAvailableDeviceTypes())
            if (t->getTypeName() == "ASIO") { t->scanForDevices(); drivers.addItemList(t->getDeviceNames(), 1); }
        if (drivers.getNumItems() == 0) drivers.addItem(String::fromUTF8("Nenhum driver ASIO instalado"), 1), drivers.setEnabled(false);
        if (auto* d = h->deviceManager.getCurrentAudioDevice())
            if (d->getTypeName() == "ASIO") drivers.setText(d->getName(), dontSendNotification);
        if (drivers.getSelectedId() == 0) drivers.setSelectedItemIndex(0, dontSendNotification);
        addAndMakeVisible(connect); connect.setButtonText("Conectar");
        connect.setEnabled(drivers.isEnabled());
        connect.onClick = [this] {
            status.setText(String::fromUTF8("Conectando… (pode levar alguns segundos)"), dontSendNotification);
            connect.setEnabled(false);
            const String drv = drivers.getText();
            Timer::callAfterDelay(50, [this, drv] {
                String msg;
                const bool ok = connectAsioDriver(h, drv, msg);
                status.setColour(Label::textColourId, ok ? Colour(0xFF5EE6A8) : Colour(0xFFFFD166));
                status.setText(msg, dontSendNotification);
                connect.setEnabled(true);
            });
        };
        addAndMakeVisible(panel); panel.setButtonText("Painel do driver");
        panel.setEnabled(drivers.isEnabled());
        panel.onClick = [this] {
            auto* cur = h->deviceManager.getCurrentAudioDevice();
            if (cur && cur->getName() == drivers.getText() && cur->hasControlPanel()) { cur->showControlPanel(); return; }
            for (auto* t : h->deviceManager.getAvailableDeviceTypes())
                if (t->getTypeName() == "ASIO") {
                    h->deviceManager.closeAudioDevice();
                    std::unique_ptr<AudioIODevice> d(t->createDevice(drivers.getText(), drivers.getText()));
                    if (d && d->hasControlPanel()) d->showControlPanel();
                }
        };
        addAndMakeVisible(status);
        status.setFont(FontOptions(13.f));
        status.setColour(Label::textColourId, Colours::white.withAlpha(0.8f));
        status.setText(String::fromUTF8("Escolha a placa e clique em Conectar. O app testa as combinações que o driver aceita."), dontSendNotification);
        status.setJustificationType(Justification::topLeft);
        addAndMakeVisible(advTitle); advTitle.setFont(FontOptions(13.f, Font::bold));
        advTitle.setText(String::fromUTF8("Ajustes finos (buffer, taxa, canais, MIDI)"), dontSendNotification);
        selector = std::make_unique<AudioDeviceSelectorComponent>(h->deviceManager, 0, 2, 0, 2, true, false, false, false);
        addAndMakeVisible(*selector);
        setSize(600, 620);
    }
    void paint(Graphics& g) override { g.fillAll(Colour(0xFF234A8C)); }
    void resized() override {
        auto r = getLocalBounds().reduced(16);
        title.setBounds(r.removeFromTop(24));
        auto row = r.removeFromTop(34);
        panel.setBounds(row.removeFromRight(140)); row.removeFromRight(8);
        connect.setBounds(row.removeFromRight(110)); row.removeFromRight(8);
        drivers.setBounds(row);
        r.removeFromTop(6);
        status.setBounds(r.removeFromTop(44));
        r.removeFromTop(8);
        advTitle.setBounds(r.removeFromTop(22));
        selector->setBounds(r);
    }
private:
    StandalonePluginHolder* h;
    Label title, status, advTitle;
    ComboBox drivers;
    TextButton connect, panel;
    std::unique_ptr<AudioDeviceSelectorComponent> selector;
};
#endif

void SonarBassEditor::audioMenu() {
#if JucePlugin_Build_Standalone
    auto* h = StandalonePluginHolder::getInstance();
    if (!h) return;
    PopupMenu m;
    m.addItem(1, juce::String::fromUTF8("Configurações de áudio e MIDI…"));
    m.addSeparator();
    m.addItem(2, juce::String::fromUTF8("Abrir registro de áudio"));
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(&audioBtn), [this, h](int r) {
        if (r == 1) {
            DialogWindow::LaunchOptions o;
            o.content.setOwned(new AudioSetupPanel(h));
            o.dialogTitle = juce::String::fromUTF8("Configurações de áudio e MIDI");
            o.dialogBackgroundColour = Colour(0xFF234A8C);
            o.useNativeTitleBar = true;
            o.resizable = true;
            o.launchAsync();
        }
        if (r == 2) proc.presetsFolder().getParentDirectory().getChildFile("registro-audio.txt").startAsProcess();
    });
#endif
}

void SonarBassEditor::layoutPedals() {
    auto order = proc.getOrder();
    const int h = pedalViewport.getHeight() - (pedalViewport.isHorizontalScrollBarShown() ? 8 : 0);
    const int count = (int)order.size();
    const int w = jmax(96, (pedalViewport.getWidth() - 8 * (count - 1)) / jmin(count, 10));
    for (int pos = 0; pos < count; ++pos) {
        auto* pv = pedals[order[(size_t)pos]];
        pv->position = pos;
        pv->setBounds(pos * (w + 8), 0, w, h);
        pv->repaint();
    }
    pedalRow.setSize(count * (w + 8) - 8, h);
}

void SonarBassEditor::paint(Graphics& g) {
    g.setGradientFill(ColourGradient(Colour(0xFF3F86DE), 0, 0, Colour(0xFF2A5BB5), (float)getWidth(), (float)getHeight(), false));
    g.fillAll();
    // logo
    auto lr = Rectangle<float>(14, 12, 22, 30);
    g.setColour(Colours::white); g.fillRoundedRectangle(lr, 5);
    g.setColour(Colour(0xFF2A5BB5)); for (float x : { 0.3f, 0.5f, 0.7f }) g.fillEllipse(lr.getX() + lr.getWidth() * x - 2.5f, lr.getY() + 5, 5, 5);
    g.fillEllipse(lr.getCentreX() - 5, lr.getBottom() - 13, 10, 10);
    g.setColour(Ink); g.setFont(FontOptions(20.f, Font::bold)); g.drawText("SonarBass", 44, 10, 140, 34, Justification::left);
    // medidores e status
    auto meter = [&](float x, float lvl, const String& label) {
        Rectangle<float> r(x, 14, 8, 26);
        g.setColour(Colours::black.withAlpha(0.35f)); g.fillRoundedRectangle(r, 3);
        const float db = lvl > 0.0005f ? 20 * std::log10(lvl) : -100, frac = jlimit(0.f, 1.f, (db + 48) / 54);
        g.setColour(db > -1 ? Danger : db > -6 ? Amber : Ok); g.fillRoundedRectangle(r.withTop(r.getBottom() - r.getHeight() * frac), 3);
        g.setColour(InkDim); g.setFont(FontOptions(10.f)); g.drawText(label, (int)x - 8, 40, 24, 12, Justification::centred);
    };
    const float right = (float)(audioBtn.isVisible() ? audioBtn.getX() : getWidth() - 12);
    meter(right - 300, inLevel, "IN"); meter(right - 284, outLevel, "OUT");
    g.setColour(Ink); g.setFont(FontOptions(Font::getDefaultMonospacedFontName(), 13.f, Font::plain));
    g.drawText(statusText, (int)right - 270, 12, 180, 30, Justification::left);
    const Colour cc = cpu >= 80 ? Danger : cpu >= 50 ? Amber : Ok;
    g.setColour(cc); g.drawText("CPU " + String(cpu) + "%", (int)right - 88, 12, 80, 30, Justification::right);
}

void SonarBassEditor::resized() {
    auto r = getLocalBounds();
    auto top = r.removeFromTop(54).reduced(12, 9);
    top.removeFromLeft(180);
    presetBtn.setBounds(top.removeFromLeft(280));
    if (audioBtn.isVisible()) audioBtn.setBounds(top.removeFromRight(130));
    auto bottom = r.removeFromBottom(74).reduced(10, 8);
    recBtn.setBounds(bottom.removeFromRight(120)); bottom.removeFromRight(10);
    const int bw = (bottom.getWidth() - 30) / 4;
    for (auto* b : { &prevBtn, &tunerBtn, &tapBtn, &nextBtn }) { b->setBounds(bottom.removeFromLeft(bw)); bottom.removeFromLeft(10); }
    pedalViewport.setBounds(r.reduced(10, 4));
    layoutPedals();
    if (overlay) overlay->setBounds(r.reduced(10, 4));
}

void SonarBassEditor::openFx(int fx) {
    proc.tunerOpen = false; proc.updateMute();
    overlay = std::make_unique<FxPanel>(*this, fx);
    addAndMakeVisible(*overlay);
    resized();
}

void SonarBassEditor::openTuner(bool open) {
    proc.tunerOpen = open; proc.updateMute();
    if (open) { overlay = std::make_unique<TunerPanel>(*this); addAndMakeVisible(*overlay); resized(); }
    else closeOverlay();
}

void SonarBassEditor::closeOverlay() {
    if (proc.tunerOpen) { proc.tunerOpen = false; proc.updateMute(); }
    overlay.reset();
    layoutPedals();
}

void SonarBassEditor::midiMenu(int target, Component* near) {
    if (target == SonarBassProcessor::NONE) return;
    PopupMenu m;
    const String cur = proc.mappingLabel(target);
    m.addSectionHeader(cur.isEmpty() ? "Sem controle MIDI" : "Controle atual: " + cur);
    m.addItem(1, "Aprender MIDI (mexa o controle depois)");
    m.addItem(2, "Apagar MIDI", cur.isNotEmpty());
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(near), [this, target](int r) {
        if (r == 1) proc.learnTarget.store(target);
        if (r == 2) proc.clearMapping(target);
        repaint();
    });
}

void SonarBassEditor::toggleRec() {
    if (proc.isRecording()) {
        proc.stopRecording();
        statusText = juce::String::fromUTF8("Gravação salva");
    } else if (!proc.startRecording()) {
        AlertWindow::showMessageBoxAsync(MessageBoxIconType::WarningIcon, "Gravar",
            juce::String::fromUTF8("Não consegui criar o arquivo em ") + proc.recordingsFolder().getFullPathName());
    }
}

void SonarBassEditor::recMenu() {
    PopupMenu m;
    const String cur = proc.mappingLabel(SonarBassProcessor::RECORD);
    m.addItem(4, juce::String::fromUTF8("Salvar também o sinal limpo (DI)"), !proc.isRecording(), proc.recordDi);
    m.addItem(3, juce::String::fromUTF8("Abrir pasta das gravações"));
    if (proc.lastRecording.existsAsFile()) m.addItem(5, juce::String::fromUTF8("Mostrar a última gravação"));
    m.addSeparator();
    m.addSectionHeader(cur.isEmpty() ? "Sem controle MIDI" : "Controle atual: " + cur);
    m.addItem(1, "Aprender MIDI (pise/mexa o controle depois)");
    m.addItem(2, "Apagar MIDI", cur.isNotEmpty());
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(&recBtn), [this](int r) {
        if (r == 1) proc.learnTarget.store(SonarBassProcessor::RECORD);
        if (r == 2) proc.clearMapping(SonarBassProcessor::RECORD);
        if (r == 3) proc.recordingsFolder().startAsProcess();
        if (r == 4) proc.recordDi = !proc.recordDi;
        if (r == 5) proc.lastRecording.revealToUser();
    });
}

void SonarBassEditor::presetMenu() {
    PopupMenu m;
    auto all = proc.listPresets();
    for (int i = 0; i < all.size(); ++i) m.addItem(100 + i, String(i + 1).paddedLeft('0', 2) + "  " + all[i].getFileNameWithoutExtension(), true, i == proc.presetIndex);
    if (all.isEmpty()) m.addItem(-1, "Nenhum preset salvo", false);
    m.addSeparator();
    m.addItem(1, juce::String::fromUTF8("Salvar preset…"));
    m.addItem(2, "Novo preset");
    m.addItem(3, "Abrir pasta dos presets");
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(&presetBtn), [this, all](int r) {
        if (r >= 100) { proc.loadPreset(all[r - 100]); layoutPedals(); }
        else if (r == 1) {
            auto* w = new AlertWindow("Salvar preset", "Nome do preset:", MessageBoxIconType::NoIcon);
            w->addTextEditor("name", proc.presetName);
            w->addButton("Salvar", 1, KeyPress(KeyPress::returnKey));
            w->addButton("Cancelar", 0, KeyPress(KeyPress::escapeKey));
            w->enterModalState(true, ModalCallbackFunction::create([this, w](int res) {
                if (res == 1) proc.savePreset(w->getTextEditorContents("name"));
            }), true);
        } else if (r == 2) { proc.newPreset(); layoutPedals(); }
        else if (r == 3) proc.presetsFolder().startAsProcess();
    });
}

void SonarBassEditor::timerCallback() {
    auto decay = [](float shown, float peak) { float n = peak > shown ? peak : shown * 0.88f; return n < 0.001f ? 0.f : n; };
    inLevel = decay(inLevel, proc.chain.inPeak.exchange(0));
    outLevel = decay(outLevel, jmax(proc.chain.outPeakL.exchange(0), proc.chain.outPeakR.exchange(0)));
    static int frames = 0; static float maxLoad = 0;
    maxLoad = jmax(maxLoad, proc.cpuLoad.exchange(0));
    if (++frames >= 12) {
        frames = 0;
        cpu = roundToInt(maxLoad * 100); maxLoad = 0;
        statusText = JUCEApplicationBase::isStandaloneApp() ? juce::String::fromUTF8("sem áudio") : "no DAW";
#if JucePlugin_Build_Standalone
        if (JUCEApplicationBase::isStandaloneApp())
            if (auto* h = StandalonePluginHolder::getInstance())
                if (auto* d = h->deviceManager.getCurrentAudioDevice()) {
                    const double sr = d->getCurrentSampleRate();
                    const int lat = d->getInputLatencyInSamples() + d->getOutputLatencyInSamples() + d->getCurrentBufferSizeSamples();
                    statusText = String(lat * 1000.0 / sr, 1) + juce::String::fromUTF8(" ms · ") + d->getTypeName();
                    cpu = jmax(cpu, roundToInt(h->deviceManager.getCpuUsage() * 100));
                }
#endif
    }
    while (proc.pendingPrev.load() > 0) { --proc.pendingPrev; proc.stepPreset(-1); layoutPedals(); }
    while (proc.pendingNext.load() > 0) { --proc.pendingNext; proc.stepPreset(+1); layoutPedals(); }
    while (proc.pendingTap.load() > 0) { --proc.pendingTap; proc.tap(); }
    while (proc.pendingTuner.load() > 0) { --proc.pendingTuner; openTuner(!proc.tunerOpen); }
    while (proc.pendingRec.load() > 0) { --proc.pendingRec; toggleRec(); }
    {
        const bool rec = proc.isRecording();
        const int s = (int)proc.recordingSeconds();
        recBtn.setToggleState(rec, dontSendNotification);
        recBtn.setButtonText(rec ? juce::String::fromUTF8("● ") + String(s / 60).paddedLeft('0', 2) + ":" + String(s % 60).paddedLeft('0', 2) : juce::String::fromUTF8("● REC"));
    }
    presetBtn.setButtonText((proc.presetIndex >= 0 ? String(proc.presetIndex + 1).paddedLeft('0', 2) + juce::String::fromUTF8(" · ") : String()) + proc.presetName);
    tapBtn.setButtonText("TAP " + String(roundToInt(proc.bpm.load())));
    tunerBtn.setToggleState(proc.tunerOpen, dontSendNotification);
    const bool learning = proc.learnTarget.load() != SonarBassProcessor::NONE;
    if (learning) statusText = juce::String::fromUTF8("Aprendendo MIDI…");
    repaint(0, 0, getWidth(), 54);
    for (auto* pv : pedals) pv->repaint();
}
