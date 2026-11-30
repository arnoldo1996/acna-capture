# Validation log

## 2026-11-29 - Windows x64, Release

Environment:

- Windows 10.0.26200, Visual Studio 2022 Build Tools 17.14
- JUCE 8.0.9
- CMake 4.4.4
- pluginval 1.0.4 (hosted with JUCE 8.0.3)

### Automated tests

```text
ctest --test-dir build -C Release --output-on-failure

1/2 Test #1: ACNACaptureCoreTests ............ Passed
2/2 Test #2: ACNACaptureIntegrationTests ..... Passed
```

Coverage:

- Rolling archive, wrap, freeze, range copy, peak model, live history window
  including rings large enough to overflow 32-bit bin arithmetic.
- Gesture phrase detection.
- Bulk and incremental protected-slice capture.
- Playback scheduling and voice rendering; reverse, resonant filter and
  three-grain clouds.
- Per-slice seeded treatment plans and treatment marker feedback.
- Host PPQ tick phase and transport-jump resynchronisation.
- Drift, Memory, Tidal, Bloom and Erosion slow-evolution paths.
- Per-layer density and multi-voice layering.
- End-to-end plugin: parameter configuration, sine input, gesture detection,
  protected slice creation, wet output, locked-treatment randomisation, state
  serialization and 24-bit WAV export.
- Grid capture driven by a fake host playhead at 120 BPM.

The editor supports waveform drag-selection of the source range and a `DRAG`
button that renders the current source range for external drag-and-drop.
File export snapshots the range and writes the WAV on a background thread.

### pluginval

```powershell
pluginval --strictness-level 10 --validate "build/ACNACapture_artefacts/Release/VST3/ACNA CAPTURE.vst3"
```

Result: **SUCCESS**.

Exercised:

- Plugin scan and instantiation.
- Editor open/close while processing.
- Audio processing at 44.1, 48 and 96 kHz; block sizes 64, 128, 256, 512,
  1024.
- State save/restore.
- Automation and editor automation.
- Automatable parameter enumeration.
- Background-thread state access.
- Parameter thread safety.
- Parameter fuzzing.
- Bus layouts and enable/disable.

The standalone was also launched and the full editor rendered at 1240 x 800
logical pixels on a 2560 x 1440 display at 150% Windows scaling.

### Regression fixed during validation

An intermediate build corrupted the pluginval heap when opening the editor
during processing. The cause was 32-bit overflow in the waveform bin index
(`ring * peakBins`) on a 10-minute archive. All archive bin arithmetic now uses
64-bit intermediates. This is covered by the large-ring path in the core tests
and by the successful strictness-10 run above.

### Not yet validated

- macOS VST3/AU.
- Third-party DAW matrix (Ableton Live, Logic, Reaper, Cubase, Studio One,
  Bitwig).
- 192 kHz soak and 8-hour stability.
- Installer/signing.
- pluginval's optional Steinberg VST3 validator (path not configured).
