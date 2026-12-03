# Foundation and tone decisions

| Approach | Candidate | Decision |
|---|---|---|
| Compose a standalone from libraries | Win32, PortAudio and NAM Core | Selected. One executable, native ASIO via cwASIO, WASAPI, own choice of input and FX, independently licensed content. |
| Fork an existing application | NAM Plugin (iPlug2), AIDA-X, BYOD, Guitarix | NAM Plugin is the closest reference for model playback. Its README calls out standalone routing limitations. AIDA-X uses its own model workflow. BYOD provides a larger modular rig. Guitarix targets JACK/Linux. A fork would carry UI, host and packaging choices beyond this first release. |
| Put a new interface over an existing host | Frontend controlling an external plugin host | Useful for auditioning in REAPER. Adds host discovery, plugin installation and a second settings lifecycle for a standalone deliverable. |

JUCE provides GUI, devices and convolution under AGPL or commercial terms. iPlug2 is the framework behind NAM Plugin. A native window and the small PortAudio API cover this build without either framework. RTNeural is general neural inference, while NAM Core implements the model format directly. CHOW's modules and BYOD remain references for later circuit modelling. TONE3000/ToneHunt can supply user-selected captures; redistributable rights must be checked per capture. No browsing or service credentials are required by the app. No comparative CPU figures were measured across these alternative hosts.

Primary references: https://github.com/juce-framework/JUCE , https://www.neuralampmodeler.com/the-code , https://github.com/sdatkinson/NeuralAmpModelerPlugin , https://github.com/iPlug2/iPlug2 , https://github.com/AidaDSP/AIDA-X , https://github.com/brummer10/guitarix , https://github.com/jatinchowdhury18/RTNeural , https://github.com/Chowdhury-DSP/chowdsp_utils , https://github.com/Chowdhury-DSP/BYOD , https://github.com/tone-3000/tone3000-plugin .

## Listening targets

- Afterlife Lead and Rhythm: the lead targets sustain and note separation, the rhythm targets dry, tight attacks. Session-specific settings for the 2007 recording were not verified. Guitar World's similarly titled interview discusses the later Nightmare sessions. The programmed sounds use Comet and Forge by choice. https://www.guitarworld.com/features/avenged-sevenfold-afterlife
- Change: the White Pony rig retrospective describes programmable preamps and layered guitars. The preset targets the heavier part with the Basalt voice. https://guitar.com/reviews/album/the-genius-of-white-pony-by-deftones/
- Can't Stop: Frusciante discusses the rhythm part and separate overdubs. Keep the primary single-note attacks audible with little ambience. https://rockcellarmagazine.com/john-frusciante-red-hot-chili-peppers-archival-interview-guitar-technique/
- Like a Stone: accompaniment is the target for this preview. The octave-shifting solo requires a different chain. https://faderandknob.com/recipe/morello-like-a-stone-solo

The level and time values are original audition settings. No source establishes the exact knob positions or isolated reference audio.

## Song-specific revisions

- Hallelujah targets the solo guitar on Grace. Producer Andy Wallace discusses the guitar in [Mix With The Masters](https://www.youtube.com/watch?v=vUiW3mUeXJw). [Steven Wilson](https://immersiveaudioalbum.com/qa-steven-wilson-on-touring-the-overview-remixing-jeff-buckleys-grace-in-dolby-atmos-and-more/) describes the stereo source and its existing ambience. Our interpretation uses a clean capture into an original open-combo filter with a damped four-line hall and an immediate dry attack. The old 4x12, soft drive and discrete delay were poor starting points for exposed arpeggios.
- Dream Brother targets the opening guitar figure. [Guitarguitar](https://www.guitarguitar.co.uk/news/143069/) discusses the Telecaster, amps and rack effects. Exact session settings are unknown. The shorter repeat, lower modulation and smaller wet mix leave space between notes.
- Change needs separate sounds for the rolling intro and heavy chord part. [Chino Moreno in Alternative Press](https://www.deftonesworld.com/alternative-press-august-2000-deftones-interviewed/) describes writing with both guitars and Frank. The intro uses an attenuated crunch capture and slow modulation. The heavy preset uses Basalt, more preamp drive and a dry attack. One guitar does not reproduce the keyboards, bass and second guitar.
- Afterlife targets one rhythm or lead performance. [The band's 2007 BMI interview](https://www.bmi.com/advice/avenged_sevenfold) identifies the strings and dual-guitar arrangement. The rhythm is dry and tight. The lead has a rounder cabinet, less compression and quieter repeats. These are engineering choices, with no verified session knob settings.

The release comparison uses identical original synthesized plucks and matches active RMS across each pair. Late-tail measurements check decay separately from loudness. Listening against a commercial master and level calibration on the player's instrument remain open.
