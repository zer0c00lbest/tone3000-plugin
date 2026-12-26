# Effects-slots fork

This is a personal fork of [tone-3000/tone3000-plugin](https://github.com/tone-3000/tone3000-plugin) at
`feat/effects-slots`: [zer0c00lbest/tone3000-plugin](https://github.com/zer0c00lbest/tone3000-plugin/tree/feat/effects-slots).
It starts from upstream `39e0060` and combines two upstream contributions by
[@Majkey25](https://github.com/Majkey25):

- [PR #402](https://github.com/tone-3000/tone3000-plugin/pull/402) — twelve built-in
  effect blocks: Delay, Tape Echo, Reverb, Chorus, Flanger, Phaser, Tremolo, Rotary,
  Octaver, Harmonizer, Pitch Pedal and Envelope Filter. This fork adds a thirteenth,
  **EQ**.
- [PR #409](https://github.com/tone-3000/tone3000-plugin/pull/409) — host installed
  plug-ins in slots in the desktop standalone (VST3 and LV2 on Windows; VST3, LV2 and
  Audio Unit v2 on macOS; VST3, LV2 and optional LADSPA on Linux).

## Wide mono is the default

With **Real Mono** off (default), **Mono** mode runs the wide two-voice engine: every NAM block runs two voices so stereo ping-pong Delay repeats, stereo Reverb fields and other two-channel effects keep their image through the amp. Spread is still its own normal on/off switch and defaults on in the standalone; while on it adds its ADT double and preserves that side, while off the effect stereo survives without it. Spread Offset and the advanced deck stay available, and stereo effects add a **Width** control to narrow their wet field.

**Plugin Settings → Audio processing → Real Mono** turns this off for one NAM voice with no automatic Spread (a stereo effect or stereo IR can still make its own width).

## Add an effect

1. Open **Plugin Settings → Display**. Enable **Show Effects** for the built-ins and/or
   **Show Plug-ins** for installed third-party effects.
2. Click an empty **+** in the chain. In **Select tone**, choose **Effects** (built-ins)
   or **Plug-ins** (installed plug-ins).
3. Drag the block before or after an amp. In, Mix and Out are the block's level controls.

**Effects → EQ** adds the six-band graphic EQ block, with **Sliders** and **Curve**
views, per-band frequency/gain/Q and a bypass power button. This is
now the only place the six-band EQ lives: NAM, IR and other block types no longer have
per-block EQ controls and their audio is no longer EQ-shaped. Built-in effects work offline.
Hosted plug-ins must be installed locally; a preset that names a missing or unapproved
plug-in keeps the slot offline and passes audio through until you reconnect it.

Older TONE3000 builds open an effect or plug-in slot as an empty insert. Resaving there
drops that slot's effect settings. Keep a copy of your preset before opening it in an
older build. Third-party plug-ins run in-process in the desktop standalone only.

More detail: [built-in effects](plugin/docs/chain-effects.md) and
[hosted plug-ins](plugin/docs/hosted-plugins.md).

## Windows build and checks

```powershell
cmake -B build -S . -DBUILD_AAX=OFF -DBUILD_LV2=OFF -DBUILD_CLAP=OFF -DT3K_BUILD_UI_TESTBED=ON
cmake --build build --config Release --target DspTests UiTestbed TONE3000_Standalone TONE3000_VST3 --parallel
```

On Windows x64 Release this produces the Standalone app and VST3 bundle. With the EQ
effect included, all 476 DspTests pass (60 suites) and all 324 native UI self-test
groups pass (3,453 assertions, 0 failures).
