# Architecture

## Proposed source layout (not implemented)
```
CMakeLists.txt
CMakePresets.json
src/audio/         # DeviceManager, Engine, SignalChain, parameter handoff
src/dsp/           # IEffect, gain, gate, EQ, oversampling, delay, limiter
src/modeling/      # AmpModel, NAM adapter, IR convolution
src/presets/       # versioned schema, validation, asset resolver
src/ui/            # rack, library, audio settings, meters
src/plugin/        # later AudioProcessor wrapper
tests/unit/
tests/render/
assets/manifests/
.github/workflows/
```

## Signal path
Selected mono input -> input trim -> gate -> compressor -> drive -> amp (analytic or NAM) -> cabinet convolution (bypass for full-rig captures) -> EQ -> modulation -> delay -> reverb -> master/limiter -> stereo output. Optional reorder later; use fixed serial graph first. Preserve dry bypass semantics and align paths where necessary. Avoid summing arbitrary stereo inputs.

## Real-time constraints
- Audio callback: no allocations, locks, I/O, JSON parsing, logging, model loading or UI calls; no destruction of heap-backed graphs on callback.
- Prepare all effect buffers and coefficient/state storage in advance. Use bounded SPSC messages/atomics and smoothed parameters. Publish prepared state at block boundary, retire old state on non-real-time thread. Topology changes use crossfade or safe mute transition; capacity limits explicit.
- Device setup, asset loading, file IO, preset validation and meter drawing off callback. Meter snapshot read by GUI timer. Fail safe on disconnect/model errors, start muted.
- DSP interface: prepare(sampleRate,maxBlockSize,channels), reset(), process(block), latencySamples(); no runtime allocation. Test at variable block sizes.
- NAM captures need model rate validation, documented resampling and level calibration. Distinguish amp-only from amp+cab. IR load offline and validate lengths/format, normalize with explicit policy rather than arbitrary peaks. Retain asset provenance.
- 44.1/48 kHz baseline, 64/128/256/512 frames if device supports. At 48 kHz/128 frames, each block is 2.667 ms. Two ideal device buffers ~=5.33 ms, not measured round-trip latency. Target <=10 ms measured round trip on compatible hardware with 128-frame buffers, not guaranteed on every system.

## Preset schema
Version, stable ID, display name, inspiration metadata, ordered modules with stable type IDs and parameters with units, required asset IDs, input/output trim, optional notes, author, license. Validate numerical ranges, file size, schema version, path containment and asset hash. Reject missing/unsupported models with clear message, fall back safely without substituting a hidden model. Example JSON is conceptual and unvalidated by ear; it is not a factory preset.

## Decisions to record
ADR-001 JUCE license/distribution before implementation; ADR-002 Windows standalone first; ADR-003 classical DSP + optional NAM + IR; ADR-004 local-only presets with asset manifests; ADR-005 real-time ownership and threading; ADR-006 measured hardware latency methodology. Defer cloud, plugin hosting and ML tone matching. Use descriptive artist/song names without affiliation claims and check naming/trademark issues before distribution.
