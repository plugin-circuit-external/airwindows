# Airwindows Consolidated

A WCLAP port of [Airwindows Consolidated](https://github.com/baconpaul/airwin2rack) by Chris Johnson (Airwindows) and Paul Walker
(MIT, version 2.12.0, commit `e4dcdf5`). It is not an official build. It only contains the plugin, not the module for VCV Rack.

Build: `scripts/build-port.sh ../airwindows` in `circuit-forge`. No submodules are needed.

## What works

Tried by script in the kit's test page, in Chromium, WebKit and Firefox:

- choosing an effect with the arrows, the search and the list; the host gets the new names, values and texts
- knobs, mouse wheel, double click, Delete, typing a value, levels, bypass
- favourites, colour scheme, documentation font, hiding the documentation, the manual's link. Settings and favourites are kept in
  the same files as the original's
- loading a state with the editor open, also while choosing effects quickly: the editor and the module end with the same effect
- with the audio halted after playing: choosing an effect, which gives the host the new names at once, knobs, loading a state, and
  reopening the editor

The editor was compared with pictures of the unchanged original, drawn natively. All parts are there.

## Sound

All 398 effects were compared with the unchanged original, built natively for ARM: 7 settings (the defaults, all parameters at 0,
0.25, 0.5, 0.75 and 1, and a mix) at 44.1 and 96 kHz, 5572 renders of a second. 5119 are identical to the bit, and 49 differ by
more than -100 dB, in 9 effects:

- Noise, DubSub, VoiceOfTheStarship and Ditherbox: their noise generators overflow signed integers, which C++ doesn't define, so
  that the result depends on the compiler. Here they wrap around. It is another sequence of noise. The level is the same within
  0.1 dB, except in VoiceOfTheStarship, whose noise is a random walk: there it
  is up to 4.8 dB different within the second
- CloudCoat, Pressure5, Isolator2 and Capacitor: another maths library, and very small numbers are not rounded to zero
- kChamberAR: a compressor in its feedback amplifies rounding

With other settings Recurve (-38 dB), kPlateB (-50 dB), kCathedral (-73 dB) and kPlateD (-80 dB) differ, too: another maths library,
and the constant `sin(4)`, see below.

This is the module built on Linux. Built on a Mac, 5129 are identical and 48 differ in the same effects, because the compiler
calculates the constant `sin(4)` with the maths library of the machine it runs on, and the last bit is another one.

Against the original built with the same maths library, constants and rules, all renders are the same or differ by less than
-120 dB.

## What was changed

- `AWConsolidatedProcessor`: with `AWCONSOLIDATED_HEADLESS` it has no editor. A new effect is made and the old one deleted on the
  main thread, and the audio thread only takes it over. The original did this in `processBlock`, or replaced the effect while it
  was playing when a state was loaded. A text of the host that is no number no longer throws an exception.
  A value in a state that isn't finite (`nan`, `inf`) becomes the default: some effects crash or never return with `nan`.
  It counts the choices of an effect, so that choosing the current one again reaches the module and clears its memory.
- `airwin_consolidated_base.cpp`: `nan` and `inf` as text are no numbers.
- `AWConsolidatedEditor`: Return in the search without a match read the first entry of an empty list.
- `airwin_consolidated_base.h`: the effects start with cleared memory. Some of them don't initialise all their members.
- `ConsoleXBuss` and `ConsoleXChannel`: `double` instead of `long double`, which is the same with Apple's and Microsoft's compilers.

`module.wasm` plays, `ui.wasm` holds a second processor that is only edited and shown, and contains no effect's sound code.

## What doesn't

- "Follow System Settings" is always dark.
- As in the original, a search that was left without a choice is not selected the next time: delete the old text first.
- Screen readers can't read the editor, it is a canvas.
- The input is always stereo.
- As in the original, audio that isn't finite can stop some effects for good: StudioTan, DeRez, NotJustAnotherCD and others.

Not tested: the page in a native host, long sessions, touch.
