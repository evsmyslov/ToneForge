# Studio preview

Current implementation and operating instructions are in README.md. Each Windows package contains its own offline DSP report, baseline comparison and rendered studio screenshot. Physical Audiowave, wireless headphones and end-to-end latency remain unverified. Historical milestones follow.

# Обновление подключения и редактора

Семь пресетов, включая Hallelujah и Dream Brother. Отдельная проверка наушников, индикаторы, подбор формата и резервный MME. Личные пресеты из предыдущей версии мигрируют при чтении. Аппаратный тест Audiowave остаётся открытым.

# 0.0.2 personal preview

Windows x64 standalone first-sound / first-real-tone candidate. Five editable NAM + WAV inspired tones are available for audition. ASIO and WASAPI device selection, mono input channel to stereo output, meters, reported I/O latency, CPU, dropouts, limiter, bypass, mute, searchable library, favorites and JSON personal presets implemented.

Local checks: x64 PE cross-link and native C++ engine tests passed at 44.1/48 kHz and 32/64/128/256/512 frames. First MSVC Windows run passed the UI startup, bundled-model checks, CTest and release packaging (https://github.com/evsmyslov/ToneForge/actions/runs/46985162264). The updated Windows workflow runs the engine tests, embedded-asset DSP matrix and UI startup and publishes a preview only after they pass. Consult the run for its result. Hardware sign-off is open. No Audiowave round-trip measurements or artist-tone listening sign-off yet.

Limits: compact fixed geometry, block-updated peak readouts, classifier-free manual full-rig flag, short cabinet IR, linear conversion for 44.1/48 kHz mismatch, interruption on graph changes, zero-lookahead soft limiter. Delay and small-room reverb are mono. No pitch shifting. Physical validation and an optional dry DI from the owner are the next inputs for tone calibration.

Offline WAV and persistence checks were added after the first release. On Linux, cmake with -DTF_TEST_MODELS=ON runs the full factory model matrix. The packaged Windows report contains the measured processing times for its host. These are hardware-independent test signals, not physical latency measurements.
