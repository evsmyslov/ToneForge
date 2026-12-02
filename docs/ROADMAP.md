# Roadmap

Estimates are rough person-weeks, not commitments. Complete acceptance criteria before advancing. Windows 10/11 x64 first, standalone; no cloud dependency in MVP.

| Phase | Work | Estimate | Acceptance |
|---|---|---|---|
| TF-00 | Decide license/distribution, choose pinned JUCE/CMake/MSVC, repo setup, CI, CTest, architecture ADR | 0.5–1 wk | Clean clone builds Debug and Release on Windows; CI passes; dependency licenses recorded |
| TF-01 | Device selection, ASIO where supported/WASAPI fallback, mono input to stereo output, gain/mute/meters, device recovery | 1–2 wk | Hardware smoke test at 44.1/48 kHz, 128/256 samples; 30 min clean monitoring; no one-sided output or dangerous level jump |
| TF-02 | DSP interface, gate, EQ, compressor, waveshaper overdrive/distortion, smoothing, oversampling, bypass and output limiter | 2–3 wk | Offline impulse/sine/silence tests; deterministic renders; no NaN/Inf; no clicks on gain changes or bypass |
| TF-03 | Cabinet convolution, resampling, NAM integration with format/sample-rate validation, offline model loading | 2–3 wk | Reference NAM render comparison within defined tolerance; IR impulse response check; model swap safe; no double cabinet filtering |
| TF-04 | Delay/reverb/chorus, fixed serial chain then safe reorder, parameters, gain matching | 1–2 wk | Chain topology validated; presets switch without unsafe spikes; CPU budget met |
| TF-05 | Versioned JSON presets, browser, favorites, tags, search, 10 curated presets, import/export, asset manifest | 1–2 wk | Preset roundtrip, missing asset fallback, malformed file rejected, blind A/B with own recordings; every bundled asset has license |
| TF-06 | Polished dark rack UI, device wizard, keyboard accessibility, tuning and status/CPU/latency | 2–3 wk | Responsive controls, UI at 100–200% scaling, no audio-thread UI access, settings persist |
| TF-07 | Packaging, crash recovery, CI, signed installer if signing available, QA, release v0.1 | 1–2 wk | Install/uninstall on clean Windows VM, real hardware matrix, 60 min stress, release notes and checksums; unsigned builds labelled |
| TF-08 | VST3 sharing same engine, DAW host state, automation, latency reporting | 2–4 wk | REAPER host scan/render/save/restore; plugin validation; test changing sample rate and block size |
| TF-09 | Reference-tone matching research: DI paired with target when possible; spectral features, constrained parameter search and human listening | 4–8+ wk | Compare baseline/manual/matched on held-out clips, documented error/quality metrics; honest confidence; no source-identification guarantees |

## MVP scope (v0.1)
- Windows x64 standalone, local-only, one guitar input and stereo output, safe levels.
- Device selector, tuner, DSP chain with bypass, one or more amp options, cabinet IR, delay/reverb, preset save/load/search, ten curated tones.
- Initial tone families: modern metal lead/rhythm, thrash rhythm, funk clean, alternative rock, clean chorus, classic rock, blues lead, ambient clean, grunge, crunch.
- Suggested descriptive presets: Afterlife-inspired Lead, Master of Puppets-inspired Rhythm, Can't Stop-inspired Clean, Like a Stone-inspired Lead, Change-inspired Rhythm. Exact artist equipment and parameters need verification and listening tests. No claim of identical tone.
- Excluded until later: online marketplace, user accounts, mobile, automatic arbitrary-song cloning, official artist endorsements, training models from scratch, macOS distribution.

## Definition of done
Every issue has acceptance criteria, tests, documentation for public behavior and a scoped PR. No phase is complete solely because it builds. Real-world audio verification is required. Estimates: TF-00–07 total 10.5–18 person-weeks roughly (depending on experience, hardware, models, and iteration); no promised delivery date.
