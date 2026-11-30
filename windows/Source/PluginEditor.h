#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

namespace ui {
const juce::Colour Ink = juce::Colours::white;
const juce::Colour InkDim = juce::Colours::white.withAlpha(0.66f);
const juce::Colour Glass = juce::Colours::white.withAlpha(0.12f);
const juce::Colour GlassHi = juce::Colours::white.withAlpha(0.20f);
const juce::Colour Stroke = juce::Colours::white.withAlpha(0.22f);
const juce::Colour Well = juce::Colours::black.withAlpha(0.18f);
const juce::Colour Cyan { 0xFF4FD1FF };
const juce::Colour Ok { 0xFF5EE6A8 };
const juce::Colour Amber { 0xFFFFD166 };
const juce::Colour Danger { 0xFFFF6B81 };
const juce::Colour Deep { 0xFF0F1E3D };
const juce::Colour SheetBg { 0xFF234A8C };
}

/** Visual azul com vidro, igual ao app Android. */
class BlueLook : public juce::LookAndFeel_V4 {
public:
    BlueLook();
    void drawRotarySlider(juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawComboBox(juce::Graphics&, int w, int h, bool down, int, int, int, int, juce::ComboBox&) override;
};

class SonarBassEditor;

/** Um pedal da pedaleira: LED, nome, 2 valores principais e o botão de pisar. */
class PedalView : public juce::Component {
public:
    PedalView(SonarBassEditor& ed, int fx) : editor(ed), fxIndex(fx) {}
    void paint(juce::Graphics&) override;
    void mouseUp(const juce::MouseEvent&) override;
    int fxIndex;
    int position = 0;
private:
    SonarBassEditor& editor;
    juce::Rectangle<float> footswitch() const;
};

/** Painel com todos os controles de um efeito. */
class FxPanel : public juce::Component, private juce::Timer {
public:
    FxPanel(SonarBassEditor& ed, int fx);
    ~FxPanel() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
private:
    void timerCallback() override { repaint(meterArea.toNearestInt()); }
    SonarBassEditor& editor;
    int fxIndex;
    juce::TextButton onBtn, leftBtn { "< antes" }, rightBtn { "depois >" }, resetBtn { juce::String::fromUTF8("Padrão") }, irBtn { "Carregar IR (.wav)" }, closeBtn { "X" };
    juce::Viewport viewport;
    juce::Component content;
    struct Knob { std::unique_ptr<juce::Slider> s; std::unique_ptr<juce::Label> name; int param; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att; };
    struct Choice { std::unique_ptr<juce::ComboBox> c; std::unique_ptr<juce::Label> name; std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> att; };
    struct Toggle { std::unique_ptr<juce::ToggleButton> t; std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> att; };
    std::vector<Knob> knobs;
    std::vector<Choice> choices;
    std::vector<Toggle> toggles;
    juce::Rectangle<float> meterArea;
    std::unique_ptr<juce::FileChooser> chooser;
};

/** Afinador grande, com saída muda opcional. */
class TunerPanel : public juce::Component, private juce::Timer {
public:
    explicit TunerPanel(SonarBassEditor& ed);
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override;
    SonarBassEditor& editor;
    juce::TextButton minus { "-" }, plus { "+" }, mute, close { "X" };
    float hz = 0; std::vector<float> recent;
};

class SonarBassEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit SonarBassEditor(SonarBassProcessor&);
    ~SonarBassEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;

    SonarBassProcessor& proc;
    void openFx(int fx);
    void closeOverlay();
    void openTuner(bool open);
    void layoutPedals();
    /** Menu do botão direito: aprender ou apagar o controle MIDI de um alvo. */
    void midiMenu(int target, juce::Component* near);
    juce::String midiLabel(int target) const { return proc.mappingLabel(target); }

    float inLevel = 0, outLevel = 0;
private:
    void timerCallback() override;
    void presetMenu();
    void audioMenu();
    void connectAsio(const juce::String& driver);
    std::unique_ptr<juce::FileLogger> audioLog;
    void recMenu();
    void toggleRec();
    BlueLook look;
    juce::OwnedArray<PedalView> pedals;
    juce::Viewport pedalViewport;
    juce::Component pedalRow;
    juce::TextButton presetBtn, prevBtn { "< Preset" }, nextBtn { "Preset >" }, tunerBtn { "Afinador" }, tapBtn, recBtn, audioBtn { juce::String::fromUTF8("Áudio / MIDI") };
    std::unique_ptr<juce::Component> overlay;
    juce::String statusText;
    int cpu = 0;
};
