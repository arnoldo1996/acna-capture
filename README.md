# ACNA CAPTURE

**MEMORY · TRANSFORMATION · EMERGENCE**

An ambient instrument disguised as an audio effect. CAPTURE listens to what you
play, keeps a rolling archive, finds phrases, and turns those phrases into an
evolving accompaniment.

> Capture what you play. Discover what it becomes.

---

## Project status

This repository is being built in the staged plan described in
[`docs/ACNA-CAPTURE-V1-SPEC.md`](docs/ACNA-CAPTURE-V1-SPEC.md).

| Stage | Scope | Status |
| --- | --- | --- |
| **1. Memory Engine** | Plugin shell, rolling audio archive, phrase detection, protected slice pool, archive UI, export, persistence | Complete except lazy allocation and sidecar persistence |
| **2. Transformation Engine** | Reverse, grain, filter, octave, harmonics, re-color, weighted treatment matrix, stacking, per-slice plans | In progress (spectral algorithms remain) |
| **3. Generative Playback** | Host PPQ sync, grid capture, shuffle, 8 layers, hold, mute/solo, per-layer density, slow evolution | Host clock + grid + density + Drift/Memory/Tidal/Bloom/Erosion done |
| **4. Ambient Effects** | Tape, Space, Suspend, Halo, Tone, Duck, slow modulation | Foundation |
| **5. Production V1** | Presets, automation polish, compatibility, installers | In progress (Windows VST3 validated) |

The current milestone is a **functional vertical slice**: audio is archived with
a live history window, gestures and host-grid cells are streamed into protected
memory, sixteen voices across eight layers replay slices on the host clock, the
archive is visualized, and captured audio can be exported as a 24-bit WAV. The
UI is the first production-oriented layout, not the final skin.

Current validation evidence is recorded in
[`docs/VALIDATION.md`](docs/VALIDATION.md): core and end-to-end tests pass, and
the Windows x64 VST3 passes pluginval **strictness 10**.

![ACNA CAPTURE interface](docs/images/acna-capture-ui.png)

*Current interface at 1240 x 800 logical pixels, with the archive running and no
input signal. The standalone host's feedback-protection banner is outside the
plugin editor and is not shown here.*

---

## Build (Windows)

Requirements:

- Visual Studio 2022 Build Tools with **Desktop development with C++**
- CMake 3.22 or newer
- Git (the bootstrap script uses `curl.exe`, included with Windows 10/11)

```powershell
powershell -ExecutionPolicy Bypass -File scripts/bootstrap.ps1
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

The VST3 is produced under:

```text
build/ACNACapture_artefacts/Release/VST3/ACNA CAPTURE.vst3
```

The standalone instrument is under:

```text
build/ACNACapture_artefacts/Release/Standalone/ACNA CAPTURE.exe
```

Run the DSP tests with:

```powershell
ctest --test-dir build -C Release --output-on-failure
```

### macOS

Install JUCE 8.0.9 into `external/JUCE` (or let CMake fetch it), then:

```bash
cmake -S . -B build -G Xcode
cmake --build build --config Release
```

Formats are configured as VST3 + Standalone by default. AU can be added in
`CMakeLists.txt` once the VST3 build is stable.

---

## Using the current build

1. Insert **ACNA CAPTURE** on a stereo track (or open the standalone app).
2. Play or feed audio. The archive begins filling immediately.
3. Phrases are detected at the sensitivity threshold. Each phrase is streamed
   into protected slice memory while it is being captured, so later writes
   cannot destroy it and no single audio callback performs a long copy.
4. Switch Capture Mode to **Grid** to cut host-clock-aligned cells instead of
   gesture-detected phrases.
5. The eight layers schedule slices according to **Shuffle**. Use the layer
   strips to mute, solo, hold, pan, and set level.
6. Drag across the archive waveform to set the source range; double-click it to
   reset the full range. Use **DRAG** to drag a rendered WAV straight into a DAW
   or Explorer.
7. **FREEZE** stops archive writes while playback continues. **EXPORT** snapshots
   the source range, then writes the 24-bit WAV on a background thread.
8. **RANDOMIZE** re-weights enabled, unlocked treatments; **STACK** lets a second
   treatment ride on the primary one.
9. The **SLOW EVOLUTION** row controls Drift, Tidal, Memory, Bloom and Erosion.
   Per-layer density is available on each layer strip.

The history slider is live. The archive currently reserves its 10-minute ceiling
at startup; a segmented lazy allocator is the next memory optimisation.

---

## Repository map

```text
Source/
  PluginProcessor.*       Audio lifecycle, parameter wiring, capture orchestration
  PluginEditor.*          Main 1240 x 800 interface
  Parameters.*            Versioned APVTS parameter registry
  DSP/
    RollingArchive.*      Circular RAM history + peak envelope for display
    PhraseDetector.*      Attack / decay / silence phrase segmentation
    SlicePool.*           Protected copies of captured phrases
    PlaybackEngine.*      Eight voices, shuffle scheduler, treatments
    EffectsRack.*         Space / tape / tone / duck foundation
  UI/
    ArchiveView.*         Rolling waveform, playhead, slice markers
    CaptureLookAndFeel.*  Typography, colours, controls
    SectionPanel.*        Panel chrome
    TreatmentCell.*       Treatment weight / intensity controls
    LayerStrip.*          Per-layer controls
Tests/                    Headless core + end-to-end processor tests
docs/                     Engineering specification, validation log, UI image
scripts/bootstrap.ps1     Pinned JUCE download
```

---

## Licensing

JUCE is dual-licensed. This project uses JUCE under the terms appropriate to its
distribution: **AGPLv3** for an open-source release, or a commercial JUCE licence
for a closed-source product. Confirm the licence before shipping binaries.
