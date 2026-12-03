# Studio interaction design

The former editor placed nine effect sliders, model file pickers, preset operations, mute and audio devices on one surface. Its error message could recommend 256 samples/shared mode even when those settings were already selected. The screen also allowed a headset microphone to be selected as the guitar input. Studio keeps the mono input, stereo output, selected driver and both meters visible during diagnosis. It offers ASIO first and exposes the driver’s channel names.

| Reference | Interaction studied | Studio implementation |
|---|---|---|
| [Neural DSP Archetype](https://neuraldsp.com/plugins) | Switching equipment views within one rig | Select a stage once to open its inspector. |
| [Fortin Nameless](https://neuraldsp.com/plugins/fortin-nameless-suite) | Distinct amp and cabinet faces | An amplifier shows the selected NAM capture. Cabinet selection exposes its IR and full-rig switch. |
| [Guitar Rig 7](https://www.native-instruments.com/en/products/komplete/guitar/guitar-rig-7-pro/) | Preset browsing alongside an editable rack | The adjustable library stays open while auditioning songs. |
| [Helix Native](https://line6.com/helix/helixnative.html) | Signal order and selected block | The strip follows the actual DSP order. Enable states belong to the preset. |
| [BIAS FX 2](https://www.positivegrid.com/products/bias-fx-2) | Identifiable signal processors | Each module has a symbol, label and activity light. |
| [AmpliTube 5](https://www.ikmultimedia.com/products/amplitube5/) | Equipment-centred editing | Only the selected unit occupies the equipment panel. Microphone position is encoded in the IR. |
| [STL ToneHub](https://www.stltones.com/products/stl-tonehub-plugin) | Artist-focused browsing | Artist folders contain playable song presets and retain their expanded state. |
| [FabFilter](https://www.fabfilter.com/products/pro-q-4-equalizer-plug-in) | Precise adjustment and contextual feedback | Values remain visible under controls. Shift-drag, keyboard arrows and numeric entry support fine edits. |

**Visual system.** Graphite surrounds and matte panels separate navigation from the instrument. Copper marks selection, green shows signal, amber marks high level and red marks overload. The interface draws its own geometry. Segoe UI handles labels and Russian text, using the Windows installation. Quick Play keeps both trims and meters in view.

**Audio boundary.** The callback reads atomic controls, renders the existing mono DSP chain and writes identical samples to the selected pair. The UI samples meters at about 12 Hz during playback. Pitch capture publishes a fixed-size buffer only when requested. Pitch analysis, device enumeration, file dialogs, model loading and settings writes run outside the callback. Device or model changes can briefly interrupt playback. The engine has a fixed order and a fixed number of processing stages.

**Verification.** The portable build contains the original Windows DSP report, a paired comparison across 70 combinations, and a screenshot captured from the application's own Direct3D surface. The desktop smoke test creates isolated preferences, checks save/rename/delete/reload, stereo pair selection and A2 detection. It exercises the five requested window sizes at both endpoint scale factors. These checks do not exercise physical hardware or establish round-trip latency.
