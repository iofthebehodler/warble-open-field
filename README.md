# WARBLE

Cassette-style pitch modulation for the Teenage Engineering OP-1 Field running [open-field](https://lap0573.github.io/open-field/) on OS 1.7.3.

**[Download warble.pack (v20, current build)](https://github.com/iofthebehodler/warble-open-field/raw/main/warble.pack)** · [Tagged releases](https://github.com/iofthebehodler/warble-open-field/releases)

![WARBLE with combined wow, flutter and drift](screenshots/warble_A.png)
![WARBLE with strong drift and minimal flutter](screenshots/warble_C.png)

WARBLE recreates the unstable pitch character of imperfect tape playback. Slow wow, independent drift, fast flutter and randomized surge work together to produce anything from subtle movement to pronounced vaporwave-style pitch bending. The blue and grey traces show the left and right channels' modulation in real time.

## Controls

| Encoder | Main | Hold Shift |
| --- | --- | --- |
| Blue | WOW | WOW RATE |
| Ochre | FLUTTER | FLUT RATE |
| Grey | DRIFT | SURGE |
| Red | MIX | STEREO |

Press the third effect menu button to toggle the effect. A brief native-font FX ON / FX OFF notice confirms the change.

[Read the complete playing manual](manual.md) for ranges, defaults, screenshots and suggested settings.

## Installation

Install open-field on a supported OP-1 Field first. Download the compiled pack above and use the open-field install page's pack installation workflow. Once the catalog listing is approved, WARBLE can also be selected directly in the effects category.

This is an independent community pack, not affiliated with or endorsed by Teenage Engineering. Custom firmware has risks; read the [open-field guide](https://github.com/LaP0573/open-field/blob/main/docs/guide.md) before installing.

## Compatibility

- Target: OP-1 Field OS 1.7.3, open-field level 10.
- Native sound and master effect; separate stereo delay paths.
- Declares wagon support for host packs including FX TRAIN and INSERT, with independent Shift settings stored per wagon. Actual INSERT integration still needs device testing.
- No stock firmware patches or copied stock assets. Uses the SDK's native text rendering.
- Since v17, Shift settings persist; settings held only in RAM in older development versions do not migrate.
- v18 swapped the ochre and grey control pairs. Check saved native settings and LFO assignments when updating from v17 or earlier.

## Build from source

Install the open-field SDK and Blackfin toolchain according to [the SDK build guide](https://github.com/LaP0573/open-field/blob/main/docs/build.md).

```bash
bash build_warble.sh ~/Music/op1-development/open-field
```

The script generates the card and artwork, checks imports and replaces the SDK's `out/warble.pack` only after a successful build. The committed binary is the user-supplied v20 build; the corresponding source, recipe, tests and build script are included.

See [development notes](docs/development.md) for DSP, scope and host-test details. [Release history](changes.json).

## Credits

WARBLE by [iofthebehodler](https://github.com/iofthebehodler). Built on the [open-field](https://github.com/LaP0573/open-field) SDK by Faust and contributors.
