#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "chain.h"

/**
 * SonarBass para Windows: a mesma cadeia de efeitos do app Android (chain.h), como app e plugin VST3.
 * Parâmetros automatizáveis (um por knob), presets em JSON compatíveis com o Android, MIDI learn e IR.
 */
class SonarBassProcessor : public juce::AudioProcessor {
public:
    SonarBassProcessor();
    ~SonarBassProcessor() override;

    // ---- AudioProcessor ----
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "SonarBass"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    // ---- pedaleira ----
    fx::Chain chain;
    juce::AudioProcessorValueTreeState apvts;

    static juce::String paramId(const fx::Effect& e, const fx::Param& p) { return juce::String(e.id) + "_" + p.key; }
    static juce::String onId(const fx::Effect& e) { return juce::String(e.id) + "_on"; }

    bool isOn(int fx) const;
    void setOn(int fx, bool on);
    void toggle(int fx) { setOn(fx, !isOn(fx)); }
    float getValue(int fx, int p) const;
    void setValue(int fx, int p, float v);
    std::vector<int> getOrder();
    void move(int fx, int dir);
    void resetFx(int fx);

    // presets (mesmo formato JSON do Android: {name, order, fx:{id:{on, v:[...]}}})
    juce::File presetsFolder() const;
    juce::Array<juce::File> listPresets() const;
    void savePreset(const juce::String& name);
    bool loadPreset(const juce::File& f);
    void stepPreset(int dir);
    void newPreset();
    juce::String presetName { "Novo" };
    int presetIndex = -1;

    // IR da caixa
    bool loadIR(const juce::File& f);
    juce::File irFile;

    // tap tempo / afinador
    std::atomic<float> bpm { 120.f };
    void tap();
    bool tunerOpen = false, tunerMute = true;
    float refA = 440.f;
    void updateMute() { chain.mute = tunerOpen && tunerMute; }

    // MIDI learn: alvo >= 0 é o índice do parâmetro; especiais abaixo
    enum Special { PRESET_PREV = -2, PRESET_NEXT = -3, TAP = -4, TUNER = -5, RECORD = -6, NONE = -1000 };
    std::atomic<int> learnTarget { NONE };
    std::array<std::atomic<int>, 16 * 128> ccMap;
    juce::String mappingLabel(int target) const;
    void clearMapping(int target);
    int paramIndex(int fx, int p) const;     // índice em getParameters()
    int onIndex(int fx) const;
    std::atomic<int> pendingPrev { 0 }, pendingNext { 0 }, pendingTap { 0 }, pendingTuner { 0 }, pendingRec { 0 };

    // gravação: WAV 24 bits em Documentos/SonarBass/Gravações (com efeitos; opcional o sinal limpo/DI)
    juce::File recordingsFolder() const;
    bool startRecording();
    void stopRecording();
    bool isRecording() const { return activeWet.load() != nullptr; }
    double recordingSeconds() const;
    bool recordDi = false;
    juce::File lastRecording;

    std::atomic<float> cpuLoad { 0 };
    double currentSampleRate = 48000;

private:
    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void syncParams();
    juce::var toJson();
    void fromJson(const juce::var& v);

    std::vector<std::vector<std::atomic<float>*>> raw;   // [fx][param]
    std::vector<std::atomic<float>*> rawOn;
    std::atomic<float>* rawInput = nullptr;
    std::atomic<float>* rawInChannel = nullptr;
    std::atomic<float>* rawMaster = nullptr;
    std::vector<float> mono, outL, outR;
    juce::TimeSliceThread recThread { "SonarBass gravação" };
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> wetWriter, diWriter;
    juce::CriticalSection writerLock;
    std::atomic<juce::AudioFormatWriter::ThreadedWriter*> activeWet { nullptr }, activeDi { nullptr };
    std::atomic<juce::int64> recFrames { 0 };
    std::vector<int64_t> taps;
    float lastBpm = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SonarBassProcessor)
};
