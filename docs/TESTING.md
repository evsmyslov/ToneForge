# Verification plan

- Unit: gain dB conversions, filter stability, noise gate hysteresis, preset roundtrip, version mismatch, malformed JSON, path traversal, missing files; DSP silence/impulse/sine/sweep and randomized blocks; all finite outputs.
- Offline rendering: repeatable seeded inputs; compare impulse/convolution and NAM outputs to upstream references; test at 44.1/48 kHz and 64/128/256/512 frames; level-matched A/B with licensed or self-recorded DI; no copyrighted song bundles.
- Real-time: instrument callback allocations and overrun counter outside release path; measure p99 callback duration <50% of block deadline on a named reference PC, no xruns in 60 min at selected configuration. Report device, driver, rate, buffer, CPU, build and actual measurements. If target fails, tune or raise buffer and document.
- Hardware: Audiowave model/driver to be identified, mono instrument input to L/R outputs, headphones, ASIO/WASAPI where available; disconnect/reconnect, sample-rate changes, safe gain, mute and bypass; electrical/physical loopback for measured round-trip latency where supported, not inferred from buffer sizes. Start at low headphone volume, prevent feedback.
- Audio safety: no sudden full-scale signal when starting, loading, switching, bypassing or reconnecting; limiter with documented ceiling and latency; test extreme parameter values, denormals, NaN and clipping.
- UI: keyboard navigation, 100/150/200% DPI, narrow window, missing device, invalid preset, persistence and recovery.
- CI: MSVC Debug/Release, CTest, reproducible dependency pins, build logs, test reports; CI hardware-free and not proof of actual audio quality. Later pluginval and REAPER integration for VST3.
- Release: clean Windows install, verify third-party asset licenses and notices, checksums, signed if available; clearly label unsigned builds. Do not mark hardware tests passed without physical verification.
