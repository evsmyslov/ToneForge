# Roadmap

1. First Sound: native Windows build and automated mono-to-stereo routing. Await physical Audiowave I/O validation.
2. First Real Tone: NAM and WAV IR embedded, Afterlife Lead candidate prepared. Verify attack, sustain, delay and usable output on the owner's guitar.
3. Personal MVP: four additional editable audition tones and personal preset storage implemented. Verify device recovery, 30-minute stability, driver latency via physical loopback and level-match all presets before declaring 0.1.0.
4. Use playing feedback to refine presets, then expand the library.
5. Refactor and consider VST3 after confirming everyday usability.

The bootstrap estimates and proposed architecture in docs/ are historical proposals. The current native frontend uses Win32 with PortAudio and cwASIO.
