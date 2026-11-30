# ACNA CAPTURE - V1 Engineering Specification

**Status:** Living specification, revision 0.1  
**Product:** ACNA CAPTURE - Memory / Transformation / Emergence  
**Implementation:** JUCE 8.0.9, C++20, VST3 + Standalone (Windows first)  
**Last updated:** 2026-11-26

This document is the implementation contract for V1. It describes the complete
target system, not only the code that exists today. Items are marked with their
current status so that the specification remains honest during construction.

Status vocabulary:

- **Implemented** - present and exercised by the current build/tests.
- **Foundation** - architecture and a useful first algorithm exist; still short
  of the V1 quality bar.
- **Planned** - specified, not yet implemented.
- **Deferred** - intentionally outside V1.

---

## 1. Product definition

ACNA CAPTURE is an ambient instrument disguised as a stereo audio effect.

It continuously listens to its input and maintains a rolling archive of recent
performance. A phrase detector segments that history into musical fragments.
Protected copies of those fragments are transformed and scheduled by an
autonomous eight-layer playback engine. The musician continues to play; the
instrument continues to remember.

The core loop is:

```
play -> archive -> detect -> protect -> transform -> schedule -> evolve
```

### 1.1 Product principles

1. **The seed is the musician's audio.** No sample library is required.
2. **Memory must be reliable.** Playback can never read audio that the writer
   has already overwritten.
3. **The clean path comes first.** With transformations and effects off, CAPTURE
   must behave as a transparent rolling looper.
4. **Probability is musical.** Treatments are selected by weighted lottery, not
   by six independent coin flips.
5. **The instrument can be left alone.** Autoplay, hold, drift and long-cycle
   modulation must let a texture develop without intervention.
6. **Everything is recallable.** Host automation, project state, presets and
   exported audio must describe the same instrument.
7. **No audio-thread surprises.** No allocations, locks, file I/O or unbounded
   work on the audio thread.

### 1.2 Non-goals for V1

- MIDI-triggered slicing or a sampler mapping page.
- Cloud/library management.
- A full modular modulation matrix (the slow-modulation page is intentionally
  constrained).
- Windows AAX or Linux formats.
- Real-time time-stretching without pitch change (pitch-preserving mode is a
  post-V1 refinement).
- Built-in sample content.

---

## 2. System architecture

```
                         +-------------------------------+
  Audio In (stereo) ---->| RollingArchive                |
                         | circular RAM, continuous write|
                         +---------------+---------------+ 
                                         |
                                         v
                         +-------------------------------+
                         | PhraseDetector                |
                         | envelope, attack, silence     |
                         +---------------+---------------+ 
                                         | start / end
                                         v
                         +-------------------------------+
                         | SlicePool                     |
                         | 16 protected, incrementally   |
                         | filled phrase slots           |
                         +---------------+---------------+ 
                                         | active slices
                                         v
  Host tempo / transport ->+-----------------------------+
                         | PlaybackEngine              |
                         | 8 layers x 2 voices         |
                         | weighted treatment lottery  |
                         +--------------+--------------+ 
                                        |
                                        v
                         +-------------------------------+
                         | EffectsRack                  |
                         | tape / space / suspend /     |
                         | halo / tone / duck           |
                         +---------------+--------------+
                                         |
                         +---------------v--------------+
                         | Mix: dry + wet, width, gain  |----> Audio Out
                         +------------------------------+
```

The rolling archive and the playback engine are deliberately independent. A
playback voice reads only from a protected slice; it never reads live archive
memory that the writer may be overwriting.

---

## 3. Threading and memory model

### 3.1 Threads

| Thread | Responsibilities | Forbidden |
| --- | --- | --- |
| Audio | Archive write, phrase detection, incremental slice capture, playback voices, effects, metering | Allocation, locks, file I/O, unbounded copies |
| Message/UI | Editor, file chooser, export, state serialization, parameter attachments | Touching live sample memory without a freeze handshake |
| Host automation | Parameter changes through APVTS atomics | Direct DSP calls |

### 3.2 Ownership and synchronization

| Object | Writer | Reader | Synchronization |
| --- | --- | --- | --- |
| `RollingArchive::buffer` | Audio thread | Audio thread; message thread only while frozen | `frozen`, `writing`, and a settle interval before export |
| `RollingArchive` peak bins | Audio thread | UI | `std::atomic<float>` per bin |
| `SlicePool` sample memory | Audio thread | Audio thread | Published by `active` release-store after samples and metadata |
| `SlicePool` metadata | Audio thread | UI + audio | One atomic per field; `active` is the publish gate |
| `PhraseDetector` config | Audio thread | Audio thread | Plain values written at block boundaries |
| `PlaybackEngine` voices | Audio thread | Audio thread | No cross-thread access |
| Layer activity | Audio thread | UI | `std::atomic<float>` per layer |
| Parameters | Host/UI | Audio + UI | APVTS `std::atomic<float>` values |
| State XML | Message thread | Host | APVTS copy/replace |

### 3.3 Real-time capture rule

A phrase can be up to 12 seconds. Copying it in one audio callback would create
an unacceptable spike. The implementation therefore captures incrementally:

1. Detector identifies a phrase start.
2. `SlicePool::beginCapture()` reserves a slot not referenced by any voice.
3. The pre-roll plus the current block are copied from the archive once (small,
   bounded by block size + pre-roll).
4. Each following block is appended directly from the input buffer.
5. On the phrase-end event, the slot is published atomically with its final
   length.
6. If no slot is available, the phrase is dropped rather than interrupting
   playback. The next phrase is eligible again.

This keeps audio-thread work proportional to one host block, never to phrase
length.

### 3.4 Archive freeze and export handshake

`archive.freeze` stops the archive clock while playback continues. Export sets
an internal `exporting` flag, which also freezes the archive. The message thread
waits for `writing == false` and a stable write frame before copying. It then
releases the flag and writes the WAV. If the audio engine does not settle in
time, export fails with a clear message rather than racing.

### 3.5 Memory budget

| Allocation | Bound |
| --- | --- |
| Rolling archive | `min(600 s * sampleRate * channels * 4, 512 MiB)` |
| Slice pool | `min(16 * 12 s * sampleRate * channels * 4, 256 MiB)` |
| Reverb scratch | 2 x max block (>= 512 frames) |
| Dry/wet buses | 2 x max block each |

Examples at 48 kHz, stereo, 32-bit float:

| Item | Size |
| --- | --- |
| 10 min archive (allocated ceiling) | ~220 MiB |
| 16 x 12 s slice pool | ~74 MiB |
| Total default | ~294 MiB |

The archive reserves its 10-minute ceiling up front (or the 512 MiB-capped
equivalent at very high sample rates). This makes the history window live. A
future segmented allocator can reduce the initial resident cost; the public
behaviour will not change.

At high sample rates the archive and slice pool truncate their effective
lengths rather than exceeding the budgets. The UI reports the effective archive
memory.

---

## 4. Signal flow in the current implementation

For each audio block:

1. Copy input to the dry bus; clear unused output channels.
2. Compute input peak for silence detection and metering.
3. Resolve freeze/export/clear requests.
4. Append input to the rolling archive (unless frozen).
5. Append the block to any in-progress phrase slot.
6. Run the phrase detector.
7. Start, finish or reject a protected slice.
8. Read host tempo.
9. Build a playback settings snapshot from parameters.
10. Render eight layers / sixteen voices into the wet bus.
11. Apply the wet effects rack.
12. Mix dry + wet, apply width, output gain, and copy to the host buffer.
13. Publish peaks and layer activity for the UI.

---

## 5. Parameter registry

All parameters are host-automatable through APVTS. The state tree type is
`ACNA_CAPTURE`. Parameter IDs are stable and versioned with hint `1`.

### 5.1 Archive

| ID | Name | Type | Range | Default | Notes |
| --- | --- | --- | --- | --- | --- |
| `archive.historySeconds` | History | float | 30..600 s, step 1 | 300 | Live window inside the allocated 10-minute ceiling |
| `archive.freeze` | Freeze | bool | - | false | Stops writes, keeps playback |
| `archive.sourceStart` | Source Start | float | 0..1 | 0 | Normalized over available history |
| `archive.sourceLength` | Source Length | float | 0.01..1 | 1 | Normalized over available history |

### 5.2 Capture

| ID | Name | Type | Range | Default | Notes |
| --- | --- | --- | --- | --- | --- |
| `capture.mode` | Capture Mode | choice | Gesture, Grid | Gesture | Grid uses host PPQ |
| `capture.sensitivity` | Sensitivity | float | 0..100 | 55 | Maps to -18..-60 dB threshold |
| `capture.minPhraseMs` | Minimum Phrase | float | 80..2000 ms | 180 | Shorter candidates are discarded |
| `capture.preRollMs` | Pre-roll | float | 0..1000 ms | 80 | Audio retained before the attack |
| `capture.silenceMs` | Silence | float | 40..3000 ms | 350 | Hold time before a phrase closes |
| `capture.gridDivision` | Grid Division | choice | 1/4, 1/2, 1 Bar, 2 Bars, 4 Bars | 1 Bar | Used by Grid mode |
| `capture.quantize` | Quantize | bool | - | true | Grid boundaries align to bars |

### 5.3 Tempo and playback

| ID | Name | Type | Range | Default | Notes |
| --- | --- | --- | --- | --- | --- |
| `tempo.sync` | Sync to Host | bool | - | true | Falls back to `tempo.bpm` |
| `tempo.bpm` | Tempo | float | 40..240 | 90 | Standalone / host fallback |
| `playback.autoplay` | Autoplay | bool | - | true | Scheduler triggers slices |
| `shuffle.mode` | Shuffle | choice | Continuous, Bar, Silence | Continuous | Silence waits for input decay |
| `shuffle.division` | Division | choice | 1/16, 1/8, 1/4, 1/2, 1 Bar, 2 Bars | 1/4 | Clock subdivision |
| `shuffle.probability` | Probability | float | 0..100 | 55 | Per-layer chance per tick |
| `shuffle.hold` | Hold | bool | - | false | Stops new triggers |

### 5.4 Mix

| ID | Name | Type | Range | Default |
| --- | --- | --- | --- | --- |
| `mix.dry` | Dry | float | 0..100 % | 100 |
| `mix.wet` | Wet | float | 0..100 % | 65 |
| `mix.width` | Width | float | 0..200 % | 100 |
| `mix.output` | Output | float | -60..+6 dB | -3 |

Width is applied to the wet bus as mid/side scaling. Dry remains untouched.

### 5.5 Treatments

Each of the six treatments has four parameters:

| Suffix | Name | Type | Range | Default |
| --- | --- | --- | --- | --- |
| `.enabled` | Enabled | bool | - | true |
| `.weight` | Weight | float | 0..100 % | per treatment |
| `.intensity` | Intensity | float | 0..100 % | 50 |
| `.lock` | Lock | bool | - | false |

Treatment IDs and default weights:

| ID | Display | Default weight | Engine status |
| --- | --- | --- | --- |
| `treatment.reverse` | REVERSE | 20 | Implemented (voice direction) |
| `treatment.grain` | GRAIN | 15 | Foundation (Hann re-grain) |
| `treatment.harmonics` | HARMONICS | 10 | Foundation (tanh harmonic color) |
| `treatment.filter` | FILTER | 10 | Implemented (one-pole LP) |
| `treatment.recolor` | RE-COLOR | 5 | Foundation (state-variable color) |
| `treatment.octave` | OCTAVE | 5 | Implemented (+/- 12 semitone resample) |

Global stacking parameter:

| ID | Name | Type | Default |
| --- | --- | --- | --- |
| `treatment.stack` | Stack Treatments | bool | false |

The default enabled weight is 65%, so the implicit "Original" probability is
35%. The UI displays this residual live, along with `RANDOMIZE` and `STACK`
controls.

### 5.6 Layers

Eight layers, each with six parameters:

| Suffix | Name | Type | Range | Default |
| --- | --- | --- | --- | --- |
| `.density` | Density | float | 0..100 % | 70 |
| `.enabled` | Enabled | bool | - | true for 1-4, false for 5-8 |
| `.level` | Level | float | 0..100 % | 70 |
| `.pan` | Pan | float | -100..100 | -35, 35, -15, 15, -50, 50, 0, 0 |
| `.mute` | Mute | bool | - | false |
| `.solo` | Solo | bool | - | false |
| `.hold` | Hold | bool | - | false |

Examples: `layer1.enabled`, `layer8.pan`.

### 5.7 Effects

| ID | Name | Type | Range | Default | Current algorithm |
| --- | --- | --- | --- | --- | --- |
| `fx.tape` | Tape | float | 0..100 | 15 | tanh drive + bandwidth loss |
| `fx.space` | Space | float | 0..100 | 25 | `juce::Reverb` send |
| `fx.suspend` | Suspend | float | 0..100 | 0 | Reverb freeze above 72% |
| `fx.halo` | Halo | float | 0..100 | 0 | High-passed diffuse reverb send |
| `fx.tone` | Tone | float | -100..100 | 0 | 700 Hz tilt EQ |
| `fx.duck` | Duck | float | 0..100 | 0 | Dry-input envelope ducking |

### 5.8 Slow modulation (reserved)

| ID | Range | Default | V1 intent |
| --- | --- | --- | --- |
| `mod.drift` | 0..100 | 0 | Long random walk through archive/source range |
| `mod.bloom` | 0..100 | 0 | Progressive space/brightness |
| `mod.erosion` | 0..100 | 0 | Repeat degradation and pitch drift |
| `mod.memory` | 0..100 | 0 | Older material loses dominance |
| `mod.tidal` | 0..100 | 0 | Long-cycle layer density |

These are exposed now so the state model is stable; DSP is Stage 4.

### 5.9 Performance

| ID | Name | Type | Range | Default |
| --- | --- | --- | --- | --- |
| `perf.seed` | Seed | int | 0..999999 | 12345 |

The seed makes treatment and shuffle choices reproducible. The same seed and
slice set should produce the same sequence.

---

## 6. DSP specification

### 6.1 Rolling archive

**Implemented.**

- 32-bit float, 1-2 channels, contiguous circular buffer.
- Capacity is the 10-minute ceiling, capped by the 512 MiB memory budget.
- The exposed history window is live: `setHistorySeconds` moves the oldest
  frame boundary without reallocating or interrupting audio. Growing the window
  can reveal audio that was still resident in the ceiling allocation.
- Absolute frame counter for stable phrase references.
- Write is frozen by an atomic flag; frozen writes do not advance the clock.
- `readSample(channel, absoluteFrame)` returns zero outside valid history.
- `copyRangeToBuffer` is used only while frozen or when the writer has settled.
- Peak waveform model: 8192 `std::atomic<float>` bins. The audio thread updates
  block peaks; the UI never iterates the audio buffer.
- Peak bins are reset when the write cycle wraps, preventing stale transients.
- `writing` is set around the write so export can wait for a safe window.

**Allocation note:** the current build reserves the full ceiling once. The next
memory optimisation is a segmented lazy allocator that keeps the same live-window
behaviour while reducing resident memory for short history settings. All bin
arithmetic uses 64-bit intermediates; this matters because a 10-minute ring at
48 kHz exceeds 2^31 / 8192 frames.

### 6.2 Phrase detector

**Implemented for Gesture.**

- Channel peak -> one-pole envelope: 1 ms attack, 80 ms release.
- Sensitivity mapping: `thresholdDb = map(sensitivity, 0..100, -18..-60)`.
- Stop threshold is 6 dB below the start threshold (hysteresis).
- Attack starts a phrase; pre-roll is included by referencing earlier archive
  frames.
- Silence hold closes a phrase. End = last active frame + 120 ms release tail,
  clamped to the current block and minimum length.
- Minimum phrase is user-set; maximum phrase is the slice capacity (12 s).
- A phrase closed with less than the minimum length is discarded.
- A phrase that reaches the maximum length closes automatically.
- Detector state resets on freeze.

**Grid capture (implemented).**

- Requires a valid, playing host PPQ clock.
- The selected grid division is converted to beats (1/4, 1/2, 1, 2 or 4 bars
  in 4/4) and capture windows are aligned to bar/beat boundaries.
- Start and end sample offsets are computed from host PPQ and BPM, so a cell can
  begin or end inside a host block.
- Cells are streamed into the protected pool with the same incremental capture
  path as gesture phrases.
- A transport jump or stop aborts the incomplete cell and waits for the next
  clean boundary.
- Grid cells use the same weighted treatment lottery and playback engine.
- If the host does not provide PPQ, Grid mode records nothing; the UI reports
  `GRID / HOST CLOCK`.

### 6.3 Slice pool

**Implemented.**

- 16 slots, each up to 12 s, stereo, 32-bit float.
- Incremental capture API:
  - `beginCapture(startFrame, seed, inUseMask)`
  - `appendCaptureFromArchive(...)`
  - `appendCaptureFromBuffer(...)`
  - `finishCapture(endFrame)` / `abortCapture()`
- Slot selection skips any slot referenced by an active voice. If all slots are
  busy, the phrase is dropped; no voice is stolen mid-note.
- Metadata (source start, length, seed, treatment, peak, serial) is published
  with the `active` release-store after all samples are written.
- The UI reads metadata atomically and draws slice markers.
- Bulk `capture()` remains available for tests and offline operations; it uses
  the same internal begin/append/finish path.

**Future:** Configure slot count vs. max phrase length based on memory budget;
add a "protected/frozen" flag that excludes a slice from reuse regardless of
voice count.

### 6.4 Treatment lottery

**Implemented / foundation.**

Weights are not independent switches. For each trigger:

1. Sum the weights of enabled treatments.
2. `totalWeight = min(100, sum)`.
3. `originalWeight = 100 - totalWeight`.
4. Roll 0..100.
5. If the roll lands in the original range, play untouched.
6. Otherwise walk the enabled treatments in matrix order and select the first
   whose cumulative weight contains the roll.
7. If `treatment.stack` is enabled, a second treatment is chosen 40% of the time
   from the remaining enabled weights and applied to the same voice.

This produces a predictable distribution (default: 35% original, 20% reverse,
15% grain, 10% harmonics, 10% filter, 5% re-color, 5% octave).

The treatment matrix has a live `RANDOMIZE` action that respects locks, plus a
`STACK` toggle. Randomise rewrites enabled/unlocked weights, keeps the residual
Original at a healthy minimum, and advances `perf.seed`.

Current per-treatment DSP:

| Treatment | Current behavior | V1 target |
| --- | --- | --- |
| Reverse | Voice reads end-to-start | Boundary-safe reverse with equal-power edges |
| Octave | Resampling at +12 or -12 semitones | Optional interval set, formant preservation mode |
| Filter | TPT state-variable LP with 18 kHz -> 150 Hz cutoff and Q 0.7 -> 6.0 | Stereo LP/HP modes, keytracking |
| Grain | Three overlapping Hann grains per voice, random source position, detune and stereo scatter | Larger clouds, density/scatter controls, reverse grains |
| Harmonics | tanh drive 1..11, wet blend | STFT harmonic emphasis/reconstruction |
| Re-Color | State-variable band emphasis | Spectral envelope tilt/formant coloration |

The chosen treatment is derived from the protected slice's seed, so a slice
keeps a stable treatment identity across repeats. The primary treatment is also
written back to the slice, so archive markers are color-coded by the treatment
that last used that material.

**Planned:** production spectral algorithms and treatment presets. Stacking,
locks, randomise, per-slice seeded plans and colour-coded markers are wired.

### 6.5 Playback engine

**Foundation.**

- 8 layers, 2 voices per layer, 16 voices total.
- Each voice: source slot, read position, increment, remaining samples,
  attack/release envelope, pan, plan flags, LP/SVF state, grain counter.
- Trigger clock:
  - Host clock: follows host PPQ at the selected division; transport jumps and
    loops resynchronise without catch-up bursts. Start/end sample offsets are
    computed within the block.
  - Free-run fallback: `samplesPerTick = sampleRate * 60 / bpm * beats` when no
    host PPQ is available.
  - Continuous: every tick.
  - Bar: one trigger opportunity per 4/4 bar.
  - Silence: only while the input envelope is below the silence gate.
- Probability is evaluated per layer per tick. A layer with two busy voices
  skips the trigger.
- Solo is exclusive across enabled layers; mute and layer hold suppress new
  triggers without cutting existing voices.
- Voice attack is 20 ms; release/fade uses the remaining source samples over a
  60 ms boundary.
- Equal-power pan per layer.
- Activity meters are published atomically for the UI.

**Slow evolution (implemented subset):**

- Drift: a 120-second LFO moves the preferred slice age between recent and old
  material; selection weights follow that target.
- Memory: age-weighting biases selection toward newer slices as the control
  rises, so older material becomes less dominant.
- Tidal: a 60-second LFO lowers trigger probability in long waves, from full
  density down to about 25% at maximum depth.
- Bloom: a 30-second LFO adds Space and Halo to the wet effects bus.
- Erosion: repeated slices progressively lose level and brightness and drift in
  pitch, scaled by repetition count.
- Constellation is still planned.

**M3 remaining:**

- Per-layer probability/density and independent hold.
- Crossfade when stealing a voice; currently a busy layer simply skips.
- Layer snapshots for state and solo/mute recall.
- Afterimage and the full erosion/constellation behaviours.

### 6.6 Effects rack

**Foundation.**

- Tape: `tanh(x * drive) / tanh(drive)`, mixed by amount; one-pole low-pass with
  cutoff `18000 * 0.16^amount`; no wow/flutter yet.
- Tone: one-pole split at 700 Hz, treble gain `2^tone`; no output compensation.
- Space: `juce::Reverb` in send configuration, parameters derived from amount;
  freeze enabled when Suspend > 72%.
- Halo: high-pass at 2.5 kHz, long diffuse reverb, mixed into wet.
- Suspend: reverb freeze. Needs a dedicated smearing algorithm for V1.
- Duck: dry input envelope (5 ms attack, 150 ms release) attenuates the wet bus.
- No oversampling; non-linear stages are intentionally gentle.

**Stage 4 target:** replace with a purpose-built ambient chain:

- Tape: saturation, hysteresis, wow/flutter delay modulation, head bump, stereo
  instability.
- Space: modulated FDN or partitioned convolution with a long, stable tail.
- Suspend: granular freeze/smear with independent pitch drift.
- Halo: octave-up shimmer network with feedback damping.
- Duck: lookahead and release shaping, sidechain source selector.
- All effects smoothed at control rate; no zipper noise.

### 6.7 Mix and output

**Implemented.**

- Dry/wet gains are ramped over 20 ms using `SmoothedValue`.
- Wet width is mid/side scaling; 0% mono, 100% normal, 200% wide.
- Output gain is dB to linear, ramped.
- Denormals are suppressed with `ScopedNoDenormals`.
- Output peak is published for UI meters.

Target: true-peak limiting and optional DC blocker on the wet bus.

### 6.8 Export

**Implemented.**

- Source range is normalized over the currently available archive.
- Export snapshots the range (freezing the archive through the internal
  `exporting` flag, waiting for the writer to settle, then copying).
- The WAV is written on a background thread for the UI; the audio engine resumes
  as soon as the snapshot is taken.
- 24-bit PCM at the prepared sample rate.
- The file chooser defaults to the user's Documents directory with a timestamp.
- A failed export shows the reason; a successful one shows a transient footer
  message.

**V1 remaining:**

- Drag-out export is available from the `DRAG` button; a progress overlay for
  very large exports is still planned.
- Optional wet/stem export (dry archive, generated wet bus, individual layers).
- Metadata (BPM, source range, seed, treatment settings) in WAV chunks or a
  sidecar JSON.

---

## 7. Interface specification

### 7.1 Canvas and scaling

| Property | Value |
| --- | --- |
| Design canvas | 1240 x 800 logical px |
| Aspect ratio | 1.55:1, fixed |
| Minimum size | 868 x 560 |
| Maximum size | 1860 x 1200 |
| Default size | 1240 x 800, reduced to fit the primary display work area |
| Scaling | One child canvas scaling all coordinates; fonts and controls scale together |
| Resizable | Yes, constrained to aspect |

The default window is reduced on small/high-DPI displays, preserving the whole
interface. The layout itself is always authored at 1240 x 800.

### 7.2 Zones

| Zone | Rect (x, y, w, h) | Contents |
| --- | --- | --- |
| Header | 20, 18, 1200, 54 | Identity, tagline, status, RAM, FREEZE/CLEAR/EXPORT |
| Rolling Archive panel | 20, 84, 776, 320 | Waveform 752 x 202, history 18 px, source row 18 px |
| Capture / Playback panel | 812, 84, 408, 320 | Mode, sensitivity, shuffle, division, probability, transport buttons |
| Treatment Matrix | 20, 420, 776, 168 | Six 118 x 92 cells plus RANDOMIZE/STACK action row |
| Generative Layers | 20, 604, 776, 140 | Eight strips, 90 x 90 each |
| Ambient Effects | 812, 420, 408, 324 | Six rotary controls in a 3 x 2 grid |
| Footer | 20, 752, 1200, 20 | Version, sample rate, format, live-history hint |

Panel chrome: 34 px header, 1 px separator, 12 px content inset.

### 7.3 Archive panel

- Mirrored waveform with a teal -> lime -> amber vertical gradient.
- 4 x 3 fine grid and a brighter center zero line.
- Time ruler at 0, 50%, 100% of the visible archive.
- Source-range overlay with brackets and translucent fill.
- Slice markers on the top edge, colored by treatment.
- Live playhead at the newest sample; `HOLD / ARCHIVE FROZEN` when frozen.
- `CAPTURING PHRASE` pulse while the detector is active.
- History slider and source start/length sliders below the waveform.
- Display updates at 30 Hz from the atomic peak model.

### 7.4 Capture / Playback panel

- Capture mode combo (Gesture/Grid). Grid mode reports `GRID / HOST CLOCK`; Gesture reports `GESTURE / ATTACK + DECAY`.
- Sensitivity slider with percentage.
- Shuffle mode, division.
- Trigger probability.
- Autoplay, Hold, Sync buttons.
- Tempo readout (`HOST 120.0 BPM` or `FREE 90.0 BPM`).
- Slow Evolution row: DRIFT, TIDAL, MEMORY, BLOOM, EROSION knobs.

### 7.5 Treatment cell

Each 118 x 92 cell contains:

| Element | Bounds relative to cell |
| --- | --- |
| Color dot + name | 6, 4, 60 x 14 |
| Lock button | right of name, 16 x 14 |
| Enable button | top right, 22 x 14 |
| Weight value | 6, 22, 43 x 24 |
| Weight bar | 6, 48, 106 x 10 |
| Intensity label/value | 6, 64 |
| Intensity bar | 6, 77, 106 x 9 |

The cell dims to 48% alpha when disabled. Lock and stack participate in the
randomise action.

### 7.6 Layer strip

Each 90 x 90 strip contains:

- Layer number `01`...`08`.
- ON/OFF enable.
- M, S, H toggles.
- Vertical level slider with percentage.
- Pan slider (`PAN`).
- Density slider (`DENS`).
- Right-edge activity meter.
- Teal dot when held.

### 7.7 Effects panel

Six rotary controls with 64 px knobs, name and value below. The panel reports
the wet mix in its header. Values are percent except Tone, which is signed.

### 7.8 Palette and type

| Token | Color | Use |
| --- | --- | --- |
| `background` | `#090C0F` | Window |
| `panel` | `#11161B` | Panels |
| `panelRaised` | `#182028` | Cells/buttons |
| `panelDeep` | `#0C1014` | Wells, arc interiors |
| `grid` | `#232C34` | Rules, grid |
| `text` | `#E7E3D8` | Primary text |
| `textMuted` | `#7D8992` | Labels |
| `textDim` | `#53606A` | Secondary |
| `accent` | `#C7F36B` | Capture / active |
| `amber` | `#E3B26B` | Freeze / probability / source start |
| `teal` | `#75C8BF` | Memory / sync / source length |
| `rose` | `#E07C86` | Filter / mute |
| `violet` | `#A89AD8` | Harmonics / space |

Typography: Segoe UI for display, Consolas for values and metadata. Letter
spacing is slightly positive. Minimum visible label size is 7.5 logical px at
design scale; the whole canvas scales on smaller displays.

### 7.9 Interaction contract

- All primary controls are real APVTS attachments; host automation updates the
  UI.
- FREEZE is a latching toggle; CLEAR is immediate and non-undoable.
- EXPORT opens a save dialog and snapshots the current source range; the WAV is
  written on a background thread.
- Drag on the archive waveform to set the source range; double-click the
  waveform to reset it to the full history.
- History changes are live. The footer reports `HISTORY LIVE`; the allocation
  note in section 6.1 explains the current ceiling reservation.
- Drag gestures on the waveform to edit source range are planned.

### 7.10 Accessibility / keyboard (planned)

- Tab order: header actions -> archive -> capture -> treatments -> layers ->
  effects.
- Accessible names for all controls.
- Keyboard shortcuts: Space = freeze, Shift+E = export, Shift+R = randomize,
  Esc = close menus.
- Focus rings and scalable UI.

---

## 8. State and persistence

### 8.1 Current state

`getStateInformation` serializes:

- APVTS state tree (`ACNA_CAPTURE`), containing all 115 parameters.
- `stateVersion = 1`.
- `preparedHistorySeconds`.

`setStateInformation` restores the APVTS tree if the tag matches.

Not yet persisted:

- Archive audio.
- Protected slices.
- Playback positions.
- Layer snapshots.
- UI size.

### 8.2 V1 target state model

```text
ACNA_CAPTURE
  stateVersion = 1
  parameters
    archive.*, capture.*, tempo.*, shuffle.*, mix.*, fx.*, mod.*
    treatment.<id>.*, layer1..8.*, perf.seed
  session
    archiveHistorySeconds
    sourceRange
    seed
    flags { frozen, hold, autoplay }
  slices[]            (metadata; audio optional)
    sourceStart, length, seed, treatment, createdOrder
  layers[]            (snapshot)
    sliceId, position, direction, treatmentPlan, gain, pan
  audioBundle         (optional, compressed or sidecar)
```

Policy:

- **Default:** parameters and slice metadata only. Audio is transient because
  projects should not silently grow by hundreds of megabytes.
- **Optional:** "Include archive in session" saves a sidecar WAV or compressed
  bundle next to the project, referenced by a stable ID. Missing sidecars
  produce a clear warning and an empty archive, never a crash.
- **Frozen material:** user-frozen slices are always included in the optional
  bundle.
- Host project recall must restore exactly the parameter state, seed and
  source range even when audio is omitted.

### 8.3 Presets

- Factory bank: 12-16 presets grouped by use case (Piano Bloom, Guitar Halo,
  Vocal Drift, Sparse Grid, Tidal, Afterimage, Clean Looper).
- User presets in the standard JUCE application data directory.
- A preset stores the full APVTS tree plus treatment and layer matrices.
- Randomize has a seed parameter and respects treatment locks (Stage 2).

### 8.4 Automation

All 115 parameters are automatable. Performance actions (Clear, Export,
Randomize, Freeze) are UI-only except Freeze and Hold, which are parameters.
Audio-thread smoothing is required for every continuous parameter that can
cause clicks; the current dry/wet/output/width gains are ramped.

---

## 9. Performance and reliability budgets

| Metric | Target |
| --- | --- |
| Audio callback allocation | Zero |
| Audio callback locks | Zero |
| Capture work per block | O(block size) |
| Voice CPU at 48 kHz | < 8% of one core for 16 voices on a 2020-class CPU |
| Full plugin CPU | < 15% with effects at default |
| Archive UI update | 30 Hz, atomic reads only |
| State save size | < 2 MB without audio |
| Export | 24-bit, sample-accurate, no dropouts during freeze |
| Maximum memory | ~800 MB worst case at 192 kHz with budget caps |
| Denormals | Suppressed |

---

## 10. Test strategy

### 10.1 Current automated coverage

`ACNACaptureTests` (headless, CTest):

- Archive prepare, write, wrap, absolute reads, freeze, copy, peaks, invalid
  ranges, live history window grow/shrink while preserving resident audio.
- Phrase detection on a synthetic 440 Hz burst: start/end bounds, minimum length,
  no re-trigger in silence.
- Slice pool bulk and incremental capture, metadata publication, treatment
  assignment, clear, full-pool rejection.
- Playback engine: slice capture, trigger, layer activity, non-silent output,
  hold behavior, host-PPQ tick phase and transport-jump resynchronisation.

`ACNACaptureIntegrationTests` (headless processor, CTest):

- Configures the real APVTS parameters, prepares the plugin, feeds a sine burst
  and silence, and verifies gesture detection, protected slice creation, wet
  playback, state serialization/restoration, locked-treatment randomisation and
  a 24-bit WAV export.
- Drives a fake host playhead at 120 BPM to verify PPQ-aligned Grid capture.

### 10.2 Acceptance criteria by subsystem

**Memory engine**

- [x] 30 s-10 min configurable capacity (bounded by memory).
- [x] Continuous overwrite without playback reading overwritten memory.
- [x] Freeze stops writes and keeps playback.
- [x] Phrase capture is bounded per block.
- [x] Waveform display reads no live samples.
- [x] Source range export.
- [x] Live history window without reallocation.
- [ ] Segment/lazy allocation to reduce resident memory.
- [x] Archive selection drag gesture.
- [x] Drag-out export.
- [x] Background WAV render.
- [ ] Archive sidecar persistence.

**Transformation**

- [x] Weighted lottery with residual original.
- [x] Stacking and treatment locks.
- [x] Randomise weights while preserving locked treatments.
- [x] Reverse, octave, filter, grain, harmonics, re-color produce audible,
      distinct results.
- [x] Resonant TPT filter and overlapping stereo grain cloud.
- [ ] FFT harmonics / spectral re-color quality bar.
- [ ] Treatment presets.

**Generative playback**

- [x] Eight layers, two voices each.
- [x] Probability, hold, mute, solo.
- [x] Continuous/bar/silence shuffle modes.
- [x] Host PPQ phase lock with transport-jump resynchronisation.
- [x] Sample-accurate trigger offsets inside a block.
- [x] Grid capture.
- [ ] Voice crossfade on steal.
- [x] Per-layer density and independent hold.
- [x] Drift / memory decay / erosion / bloom / tidal.
- [ ] Constellation / afterimage.

**Effects**

- [x] Tape, space, suspend, halo, tone, duck placeholders with real signal.
- [ ] Production algorithms and smoothing.
- [ ] True-peak limiting.

**Production**

- [x] VST3 validation with pluginval (strictness 10) on Windows x64.
- [ ] pluginval on macOS.
- [ ] Windows 10/11, macOS 13+.
- [ ] Ableton Live, Logic, Reaper, Cubase, Studio One, Bitwig.
- [ ] 44.1/48/88.2/96/192 kHz, block sizes 1-4096.
- [ ] Mono-in/stereo-out and stereo-in/stereo-out.
- [ ] State recall across host restart.
- [ ] Automation write/read for all continuous parameters.
- [ ] Installer and uninstaller.
- [ ] Code signing/notarization.

See [`VALIDATION.md`](VALIDATION.md) for the current evidence and remaining
gaps.

### 10.3 Manual test signals

- Solo piano chords with sustain.
- Sparse guitar harmonics.
- Legato vocal (tests pre-roll and tail).
- Very short plucks below minimum phrase (must discard).
- Dense loop (tests slot exhaustion and no voice stealing).
- Silence-only input (must not create slices).
- Full-scale transient (test headroom).
- Host tempo changes and transport jumps.

---

## 11. Implementation plan and task breakdown

### Stage 1 - Memory Engine (foundation complete)

| ID | Task | Status |
| --- | --- | --- |
| M1-01 | JUCE/CMake/VST3/Standalone shell | Done |
| M1-02 | Versioned APVTS parameter registry | Done |
| M1-03 | Rolling archive with atomic freeze and peak model | Done |
| M1-04 | Gesture phrase detector | Done |
| M1-05 | Protected slice pool with incremental capture | Done |
| M1-06 | Archive waveform UI and source/history controls | Done |
| M1-07 | 24-bit source-range WAV export | Done |
| M1-08 | State save/recall for parameters | Done |
| M1-09 | Core CTest suite | Done |
| M1-10 | Live history window without reallocation | Done |
| M1-11 | Segment/lazy allocation to reduce resident memory | Planned |
| M1-12 | Background WAV render | Done |
| M1-13 | Drag-out export | Done |
| M1-14 | Optional archive sidecar persistence | Planned |
| M1-15 | Archive selection drag gesture | Done |
| M1-16 | Real-time capture stress test at 16k blocks | Planned |

**Stage 1 exit:** the plugin can archive, detect, protect, display, play a basic
slice, export and recall parameters for 30 minutes at 48 kHz without a dropout.

### Stage 2 - Transformation Engine

| ID | Task | Status |
| --- | --- | --- |
| M2-01 | Per-slice treatment plans and seeded RNG | Done (seeded per slice) |
| M2-02 | Reverse buffers with equal-power boundaries | Implemented (basic) |
| M2-03 | Stereo grain cloud with overlap and density | Implemented (3-grain cloud) |
| M2-04 | TPT state-variable filter per voice | Done |
| M2-05 | STFT harmonic emphasis and reconstruction | Foundation (tanh) |
| M2-06 | Spectral re-color (envelope tilt/formants) | Foundation (SVF) |
| M2-07 | Octave interval set and pitch-preserving mode | Partial (+/- 12) |
| M2-08 | Stacking mode and per-treatment lock/randomize | Done |
| M2-09 | Treatment preset bank and UI matrix polish | In progress |
| M2-10 | Null tests and aliasing measurements | Planned |

### Stage 3 - Generative Playback

| ID | Task | Status |
| --- | --- | --- |
| M3-01 | Host PPQ / transport phase lock | Done |
| M3-02 | Sample-accurate scheduler and bar capture | Done |
| M3-03 | Grid capture and quantization | Done |
| M3-04 | Voice stealing with equal-power crossfade | Planned |
| M3-05 | Per-layer density/probability and independent hold | Done |
| M3-06 | Evolving archive position (Drift) | Done |
| M3-07 | Memory decay and age-weighted selection | Done |
| M3-08 | Erosion / bloom / tidal / constellation modes | Partial (constellation pending) |
| M3-09 | Afterimage layer | Planned |
| M3-10 | Autonomous evolution regression suite | Planned |

### Stage 4 - Ambient Effects

| ID | Task |
| --- | --- |
| M4-01 | Tape wow/flutter and head bump |
| M4-02 | Space FDN with modulation and damping |
| M4-03 | Suspend granular freeze |
| M4-04 | Halo shimmer network |
| M4-05 | Duck lookahead and sidechain source |
| M4-06 | Tone/width compensation |
| M4-07 | Slow modulation routings |
| M4-08 | Effect CPU and stability profiling |

### Stage 5 - Production V1

| ID | Task |
| --- | --- |
| M5-01 | Factory and user presets |
| M5-02 | Full automation/smoothing audit |
| M5-03 | DAW compatibility matrix |
| M5-04 | pluginval strictness 10 |
| M5-05 | Windows installer, macOS VST3/AU builds |
| M5-06 | Code signing and notarization |
| M5-07 | Manual and quick-start guide |
| M5-08 | Crash/logging and support bundle |
| M5-09 | Release candidate soak test |

---

## 12. Risks and open decisions

| Risk | Impact | Mitigation |
| --- | --- | --- |
| High sample-rate memory growth | Allocation failure, host instability | Budget caps, effective-length reporting, segmented archive |
| Phrase copy real-time cost | Dropouts | Incremental capture (implemented), per-block budget tests |
| High-DPI layout | Clipped or tiny UI | Single-canvas scaling, display-aware default size, min size |
| Host PPQ differences | Off-grid triggers | Fallback free-run clock, M3 phase lock tests |
| Treatment complexity | Unpredictable sonics | Weighted lottery with residual original, intensity, locks |
| FFT cost on 16 voices | CPU spikes | Per-slice offline transforms or shared STFT (decision in M2) |
| State size with audio | Huge projects | Default metadata-only, opt-in sidecar |
| JUCE licensing | Distribution blocker | AGPL or commercial license before release |

**Open decisions:**

1. Archive hot swap: segmented lazy allocation vs. double-buffered full rebuild.
2. Harmonics/re-color: per-voice STFT vs. per-slice offline spectral processing.
3. Sidecar audio format: WAV, FLAC, or chunked compressed blob.
4. Shimmer: granular pitch shift vs. dual-delay feedback network.
5. Whether "Original" is an explicit treatment slot or the residual probability
   (current choice: residual).

---

## 13. Build, test and release

### 13.1 Build

```powershell
powershell -ExecutionPolicy Bypass -File scripts/bootstrap.ps1
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Artifacts:

- `build/ACNACapture_artefacts/Release/VST3/ACNA CAPTURE.vst3`
- `build/ACNACapture_artefacts/Release/Standalone/ACNA CAPTURE.exe`

### 13.2 Format policy

VST3 is the compatibility baseline. Standalone is the development and
sound-design harness. AU is added only after VST3 state and automation are
frozen. AAX is deferred.

### 13.3 Release checklist

- [ ] Version and bundle IDs consistent.
- [ ] Parameter IDs frozen; state migration tested from 0.1.
- [ ] pluginval strictness 10 on Windows and macOS.
- [ ] 8-hour soak at 48 kHz / 128 samples.
- [ ] No allocations in the audio callback (instrumented).
- [ ] Installer signed.
- [ ] Third-party licenses included.
- [ ] Manual and preset bank shipped.

---

## 14. Known limitations of the current build

These are explicit so the next development session starts from truth:

1. The archive reserves its 10-minute ceiling up front; a segmented lazy
   allocator is still to come.
2. Grain, harmonics and re-color are useful foundations, not final spectral
   algorithms.
3. Suspend is reverb freeze, not a dedicated granular suspension.
4. Effects lack oversampling and final smoothing.
5. Archive audio and slice audio are not saved in project state.
6. Voice stealing still skips a busy layer rather than crossfading.
7. Constellation and Afterimage are not implemented.
8. No installer, code signing, AU build, or DAW compatibility matrix yet.

The next milestone is to close the remaining Stage 1 items (lazy allocation,
archive sidecar persistence), then finish the Stage 2 spectral algorithms and
the remaining Stage 3 evolution modes.
