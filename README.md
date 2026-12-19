# DIAL-IN

**Learn sound design by ear on the M-VAVE FM-1.** The FM-1 plays a target sound; you turn the knobs until yours
sounds the same, then check it. Each challenge brings in one new control, later ones mix them, and the hints tell you
which way to go ("too dark", "rings too long").

<p align="center"><img src="docs/screen.png" width="240" alt="DIAL-IN's screen: BASICS 2/16, SHAPES, K1 WAVE SAW, PASSED"></p>

> **Status: first build, not released yet.** It builds, passes the host tests and runs in the host simulator; it has
> not been played on a real FM-1 yet. Installing firmware is at your own risk; hold **OCT-** while switching on for the
> USB rescue. Package identity `FM-1_946650`.

## Playing it

| | |
| --- | --- |
| **Keys** | play the side that is lit: TARGET or YOURS |
| **KNOB 1..4** | the challenge's controls, named on the screen; turning one switches to YOURS |
| **SELECT** (press) | TARGET / YOURS |
| **SELECT** (turn) | the previous / next challenge (up to the first one you have not passed) |
| **PRESETS** (turn) | the previous / next chapter |
| **PLAY** | the demo: a short phrase on the TARGET, then on YOURS |
| **REC** | check. A pass gives stars (3 on the first try, 2 on the second, 1 after) and REC again goes on; a miss shows each control as yours > target (the target in orange), marks the wrong ones in red and says which way to go, until you turn a knob |
| **ARP** | FREE PLAY: the whole synth on the knobs (WAVE, CUTOFF, RESONANCE; MASTER is the volume, as everywhere); **ENV** there swaps in the envelope (ATTACK, DECAY, SUSTAIN, RELEASE). ARP again returns to the course |
| **OCT- OCT+**, **GLO** | octave; the GLOBAL page (MIDI channel, VIBE LINK) |

MIDI in over USB and the TRS jack: notes, pitch bend, sustain, CC 7. Progress and free play's patch are kept in flash.

## The course

| Chapter | Challenges |
| --- | --- |
| BASICS | SHAPES, HOLLOW, SOFT, BY EAR |
| CUTOFF | DARKER, BRIGHTER, MUFFLED, TONE |
| RESONANCE | A PEAK, RING, A HINT, SQUELCH |
| ENVELOPE | SWELL, TAIL, PLUCK, PAD |

The first challenges of a chapter show your values as bars; the later ones are by ear only. A challenge is one row
of [firmware/src/lessons.h](firmware/src/lessons.h): the controls on the knobs, where they start, the target, and how
close counts.

## The synth

One oscillator (sine, triangle, saw, square; saw and square band-limited with polyBLEP), a resonant low-pass
(Chamberlin state variable, run twice a sample so it reaches 12 kHz) and an ADSR, in integers (the chip has no FPU).
All in [firmware/src/synth.h](firmware/src/synth.h).

## Build

As Khoomei and Dinghy: Linux x86-64 (or Docker / WSL), Python 3 with Pillow, the JieLi toolchain
(`tools/get_toolchain.sh`) and three files of the JieLi AC79 SDK (see [LICENSING.md](LICENSING.md)).

```sh
tests/run_host.sh tests/scripts/course.txt   # the sound as build/host/dialin.wav, the screen as PNGs, no FM-1 needed
./build.sh                                  # -> build/dialin.fwsc, identity FM-1_946650
sh tests/run_tests.sh                       # all the host tests
python3 tools/fm1_install.py build/dialin.fwsc   # over USB; asks before it writes
```

A tag `vX.Y` builds and releases the packages on GitHub with a build attestation (`.github/workflows/release.yml`).

## Credits and licence

GPL-3.0-only. Grown from [Khoomei](https://github.com/chughes87/khoomei-fm1), built on
[Dinghy](https://github.com/zvenson/dinghy) by zvenson, itself on the platform of
[Felucca](https://github.com/hugelton/Felucca) (Leo Kuroshita, Hügelton Instruments) and
[SLOOP](https://github.com/isod89/sloop-fm1) (isod89), with genkigenki's SMK-37 layer. Details in
[LICENSING.md](LICENSING.md). The lessons are original; DIAL-IN is not affiliated with any synth-training product.
