# WARBLE

Cassette-style pitch instability, from subtle analog movement to pronounced vaporwave warble. The scrolling screen shows modulation of the wet signal, not its audio waveform.

![Combined wow, drift and flutter](screenshots/warble_A.png)

## Select WARBLE

Open the effect selector on your sound, choose WARBLE, then turn the encoders. Hold `shift` for four secondary controls. On a compatible host, open WARBLE's effect page for the same controls. Press the third effect menu button to toggle the effect on or off; a brief FX ON / FX OFF notice appears in native text.

## Main controls

- `blue`: WOW (0–100%). Depth of the slow pitch oscillation; 0 removes wow, independently of drift and flutter.
- `ochre`: FLUTTER (0–100%). Adds faster pitch modulation.
- `grey`: DRIFT (0–100%). Adds slower upward and downward pitch movement beneath wow. It runs at a quarter of WOW RATE, with a 0.05 Hz minimum.
- `red`: MIX (0–100%). Scales the modulation depth of the entire signal, rather than blending dry and wet audio. At zero the pitch movement stops; a short fixed delay remains.

![Slow wow riding a drifting pitch baseline](screenshots/warble_C.png)

## Shift controls

Hold `shift` and turn the corresponding encoder.

- `blue`: WOW RATE (0.1–6.0 Hz). Speed of the main wow movement.
- `ochre`: FLUT RATE (1–40 Hz). Speed of flutter.
- `grey`: SURGE (0–100%). Randomizes the direction, duration and depth of wow movement. At zero wow is periodic; at high settings its motion becomes less predictable. It does not change the independent drift or flutter.
- `red`: STEREO (0–100%). Separates the modulation of the two channels. At zero both share the same pitch motion, without collapsing the original stereo signal.

## Reading the scope

Blue is left-channel pitch motion. Grey shows right-channel motion when STEREO is above zero. Higher depth gives larger variations; slower drift moves the baseline, while flutter adds closely spaced oscillations. The scope is scaled for musical feedback rather than calibrated in cents. The display averages the modulation over short windows, so the fastest flutter is less precisely drawn.

![High flutter depth](screenshots/warble_B.png)

![Irregular pitch movement with combined drift and flutter](screenshots/warble_D.png)

## Starting points

- Subtle tape: WOW 10–20%, DRIFT 15%, FLUTTER 8%, MIX 40%; WOW RATE 0.5 Hz, SURGE 30%, FLUT RATE 12 Hz, STEREO 20%.
- Vaporwave: WOW 50–80%, DRIFT 50%, FLUTTER 15%, MIX 65%; WOW RATE 0.8 Hz, SURGE 75%, FLUT RATE 8 Hz, STEREO 60%.
- For flutter alone, set WOW and DRIFT to zero, then vary FLUTTER and FLUT RATE.

> Very slow rates and deep modulation can introduce audible delay. Try lower WOW and MIX for rhythmically precise material.

## Initialization and recall

| Control | Default |
| --- | --- |
| WOW | 50% |
| FLUTTER | 50% |
| DRIFT | 50% |
| MIX | 50% |
| WOW RATE | 2.0 Hz |
| FLUT RATE | 30 Hz |
| SURGE | 50% |
| STEREO | 50% |

Main controls use the normal effect settings. From v17, secondary controls are also stored with sounds or individual hosted wagons when the firmware or host saves them.

When updating from v17 or earlier, check stored native settings and LFO assignments: the ochre and grey controls exchanged positions in v18. Shift settings remain stored by function.
