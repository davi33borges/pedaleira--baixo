# Graph Report - pedaleira--baixo  (2026-11-30)

## Corpus Check
- 23 files · ~23,506 words
- Verdict: corpus is large enough that graph structure adds value.
- Unclassified: 10 file(s) not represented in the graph (top: .xml 6, (none) 1, .properties 1)

## Summary
- 880 nodes · 1389 edges · 52 communities (33 shown, 19 thin omitted)
- Extraction: 93% EXTRACTED · 7% INFERRED · 0% AMBIGUOUS · INFERRED: 94 edges (avg confidence: 0.85)
- Token cost: 0 input · 0 output

## Graph Freshness
- Built from commit: `42e5f691`
- Run `git rev-parse HEAD` and compare to check if the graph is stale.
- Run `graphify update .` after code changes (no API cost).

## Community Hubs (Navigation)
- SonarBassProcessor
- MainViewModel.kt
- MainScreen.kt
- Convolver
- FxPanel
- Chain
- FxModel.kt
- with
- SonarBassEditor
- Engine
- PluginProcessor.cpp
- steps
- Engine
- Composable
- MainActivity.kt
- PluginEditor.cpp
- Gate
- TunerPanel
- P
- Biquad
- Compressor
- Reverb
- Delay
- Effect
- .paramId
- SonarBassEditor::timerCallback
- Octaver
- Graphics
- PedalView
- Param
- SettingsPanel
- .savePreset
- AP
- AudioDecoder.kt
- dsp.h
- JNI
- SonarBassProcessor::toJson
- Amp
- Drive
- Special
- makeWriter
- Equalizer
- README.md

## God Nodes (most connected - your core abstractions)
1. `SonarBassProcessor` - 123 edges
2. `SonarBassEditor` - 56 edges
3. `Chain` - 39 edges
4. `Effect` - 33 edges
5. `Engine` - 32 edges
6. `FxPanel` - 32 edges
7. `Biquad` - 27 edges
8. `Reverb` - 23 edges
9. `Param` - 19 edges
10. `Convolver` - 19 edges

## Surprising Connections (you probably didn't know these)
- `SonarBassProcessor` --references--> `Chain`  [EXTRACTED]
  windows/Source/PluginProcessor.h → app/src/main/cpp/chain.h
- `formatValue()` --references--> `Param`  [EXTRACTED]
  windows/Source/PluginEditor.cpp → app/src/main/cpp/dsp.h
- `JNI()` --calls--> `dbToGain()`  [INFERRED]
  app/src/main/cpp/engine.cpp → app/src/main/cpp/dsp.h
- `FxDetail()` --calls--> `SmallButton()`  [INFERRED]
  app/src/main/java/com/rarodoce/sonarbass/ui/MainScreen.kt → app/src/main/java/com/rarodoce/sonarbass/ui/Controls.kt
- `TunerPanel()` --calls--> `SmallButton()`  [INFERRED]
  app/src/main/java/com/rarodoce/sonarbass/ui/MainScreen.kt → app/src/main/java/com/rarodoce/sonarbass/ui/Controls.kt

## Import Cycles
- None detected.

## Communities (52 total, 19 thin omitted)

### Community 0 - "SonarBassProcessor"
Cohesion: 0.03
Nodes (38): SonarBassProcessor, activeDi, activeWet, apvts, bpm, ccMap, chain, cpuLoad (+30 more)

### Community 1 - "MainViewModel.kt"
Cohesion: 0.06
Nodes (11): AudioDev, AudioDevices, connect(), disconnect(), MidiHub, MidiSource, Parser, refresh() (+3 more)

### Community 3 - "Convolver"
Cohesion: 0.06
Nodes (29): Cabinet, conv, hasIR, high, low, pendingIR, shape, Chorus (+21 more)

### Community 4 - "FxPanel"
Cohesion: 0.06
Nodes (27): FxPanel, Choice, att, c, name, choices, chooser, closeBtn (+19 more)

### Community 5 - "Chain"
Cohesion: 0.06
Nodes (22): Chain, dL, dR, effects, fxMeters, inPeak, kChunk, kTunerRing (+14 more)

### Community 7 - "FxModel.kt"
Cohesion: 0.07
Nodes (22): FxDef, FxState, Mapping, ParamDef, ParamType, CHOICE, KNOB, TOGGLE (+14 more)

### Community 8 - "with"
Cohesion: 0.07
Nodes (27): runs-on, steps, KEYSTORE_BASE64, KEYSTORE_PASSWORD, jobs, build, name, on (+19 more)

### Community 9 - "SonarBassEditor"
Cohesion: 0.08
Nodes (18): SonarBassEditor, audioBtn, audioLog, cpu, inLevel, look, nextBtn, outLevel (+10 more)

### Community 10 - "Engine"
Cohesion: 0.08
Nodes (20): Engine, bufferMul, bufL, bufR, chain, in, inChannels, inChannelSel (+12 more)

### Community 11 - "PluginProcessor.cpp"
Cohesion: 0.13
Nodes (8): SonarBassProcessor::createEditor(), SonarBassProcessor::getOrder(), SonarBassProcessor::newPreset(), SonarBassProcessor::presetsFolder(), SonarBassProcessor::recordingSeconds(), SonarBassProcessor::recordingsFolder(), SonarBassProcessor::stopRecording(), SonarBassProcessor::tap()

### Community 12 - "steps"
Cohesion: 0.09
Nodes (22): runs-on, steps, jobs, build, name, on, push, workflow_dispatch (+14 more)

### Community 14 - "Composable"
Cohesion: 0.29
Nodes (17): Target, MainViewModel, LearnChip(), BigButton(), BottomBar(), FxDetail(), GainReduction(), MainScreen() (+9 more)

### Community 16 - "PluginEditor.cpp"
Cohesion: 0.18
Nodes (9): FxPanel::resized(), PedalView::footswitch(), SonarBassEditor::audioMenu(), SonarBassEditor::layoutPedals(), formatValue(), FxPanel::FxPanel(), glass(), TunerPanel::TunerPanel() (+1 more)

### Community 17 - "Gate"
Cohesion: 0.13
Nodes (13): dbToGain(), Gate, att, env, envRel, gain, holdLeft, holdS (+5 more)

### Community 18 - "TunerPanel"
Cohesion: 0.13
Nodes (9): TunerPanel::resized(), TunerPanel::timerCallback(), TunerPanel, close, hz, minus, mute, plus (+1 more)

### Community 19 - "P"
Cohesion: 0.30
Nodes (3): C(), P(), T()

### Community 20 - "Biquad"
Cohesion: 0.16
Nodes (9): Biquad, a1, a2, active, b0, b1, b2, z1 (+1 more)

### Community 21 - "Compressor"
Cohesion: 0.14
Nodes (13): Compressor, att, blend, det, env, gr, knee, makeup (+5 more)

### Community 22 - "Reverb"
Cohesion: 0.13
Nodes (15): Reverb, damp, diff, dl, g, kWet, line, lowcut (+7 more)

### Community 24 - "Delay"
Cohesion: 0.18
Nodes (10): Delay, bpm, buf, cur, hp, len, lp, phase (+2 more)

### Community 25 - "Effect"
Cohesion: 0.17
Nodes (9): Effect, id, levelIdx, meter, name, params, sr, stereoOut (+1 more)

### Community 27 - "SonarBassEditor::timerCallback"
Cohesion: 0.19
Nodes (5): SonarBassEditor::closeOverlay(), SonarBassEditor::presetMenu(), SonarBassEditor::resized(), SonarBassEditor::timerCallback(), SonarBassEditor::SonarBassEditor()

### Community 28 - "Octaver"
Cohesion: 0.17
Nodes (12): Octaver, env, ff1, ff2, high, pre, s1a, s1b (+4 more)

### Community 30 - "PedalView"
Cohesion: 0.20
Nodes (3): PedalView, fxIndex, position

### Community 31 - "Param"
Cohesion: 0.18
Nodes (10): Param, choices, def, key, log, max, min, name (+2 more)

### Community 32 - "SettingsPanel"
Cohesion: 0.35
Nodes (7): Knob(), KnobCell(), LevelMeter(), SectionTitle(), SmallButton(), SettingsColumn(), SettingsPanel()

### Community 33 - ".savePreset"
Cohesion: 0.18
Nodes (3): SonarBassEditor::recMenu(), SonarBassEditor::toggleRec(), SonarBassProcessor::listPresets()

### Community 34 - "AP"
Cohesion: 0.20
Nodes (4): AP, b, i, k

### Community 36 - "dsp.h"
Cohesion: 0.22
Nodes (4): ParamType, CHOICE, KNOB, TOGGLE

### Community 40 - "Amp"
Cohesion: 0.29
Nodes (6): Amp, bass, mid, presence, treble, voice

### Community 41 - "Drive"
Cohesion: 0.33
Nodes (4): Drive, lowcut, tone, tone2

### Community 42 - "Special"
Cohesion: 0.29
Nodes (7): Special, NONE, PRESET_NEXT, PRESET_PREV, RECORD, TAP, TUNER

### Community 45 - "Equalizer"
Cohesion: 0.40
Nodes (4): Equalizer, band, hp, lp

## Knowledge Gaps
- **263 isolated node(s):** `kChunk`, `kTunerRing`, `lock`, `effects`, `order` (+258 more)
  These have ≤1 connection - possible missing edges or undocumented components. (Counts symbols only; 508 node(s) total have ≤1 connection when file, concept and rationale nodes are included.)
- **19 thin communities (<3 nodes) omitted from report** — run `graphify query` to explore isolated nodes.

## Suggested Questions
_Questions this graph is uniquely positioned to answer:_

- **Why does `SonarBassEditor` connect `SonarBassEditor` to `SonarBassProcessor`, `.savePreset`, `FxPanel`, `PluginEditor.h`, `PluginEditor.cpp`, `TunerPanel`, `SonarBassEditor::timerCallback`, `Graphics`, `PedalView`?**
  _High betweenness centrality (0.424) - this node is a cross-community bridge._
- **Are the 6 inferred relationships involving `SonarBassProcessor` (e.g. with `SonarBassEditor::audioMenu()` and `SonarBassEditor::layoutPedals()`) actually correct?**
  _`SonarBassProcessor` has 6 INFERRED edges - model-reasoned connections that need verification._
- **What connects `kChunk`, `kTunerRing`, `lock` to the rest of the system?**
  _263 weakly-connected nodes found - possible documentation gaps or missing edges._
- **Should `SonarBassProcessor` be split into smaller, more focused modules?**
  _Cohesion score 0.03125 - nodes in this community are weakly interconnected._
- **Why does `SonarBassProcessor` connect `SonarBassProcessor` to `.savePreset`, `Chain`, `SonarBassProcessor::toJson`, `.onErrorAfterClose`, `SonarBassEditor`, `Special`, `PluginProcessor.cpp`, `makeWriter`, `PluginEditor.h`, `.isBusesLayoutSupported`, `PluginEditor.cpp`, `.paramId`, `SonarBassEditor::timerCallback`, `PedalView`?**
  _High betweenness centrality (0.312) - this node is a cross-community bridge._
- **Should `MainViewModel.kt` be split into smaller, more focused modules?**
  _Cohesion score 0.06086956521739131 - nodes in this community are weakly interconnected._
- **Why does `Chain` connect `Chain` to `SonarBassProcessor`, `Convolver`, `.onErrorAfterClose`, `Engine`, `PluginProcessor.cpp`, `TunerPanel`, `engine.cpp`, `Effect`?**
  _High betweenness centrality (0.155) - this node is a cross-community bridge._