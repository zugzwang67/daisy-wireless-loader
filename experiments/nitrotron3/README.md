# NitroTron3 for bass

[All experiments and upload instructions](../README.md) · [Return to TONE3000](../README.md#return-to-tone3000)

This port maps three NitroTron3 engines to the TONE3000 carrier. The selector replaces the mode switch, with two positions for Schism. Each position fixes the other Hothouse toggle settings and one knob parameter, leaving room for a master volume. The Hothouse preset banks, second footswitch, relay bypass and USB boot gestures are omitted.

## Build and install

After the [initial build](../../docs/setup.md#1-build-the-resident-installer-and-application), run these commands from the repository root. Clone and check out the dependency once.

```sh
git clone https://github.com/tronstoner/NitroTron3.git experiments/nitrotron3/upstream
git -C experiments/nitrotron3/upstream checkout d259c25317bd86f700f7f04817c0a0e75b3745fa
make -C experiments/nitrotron3 check
```

Upload `experiments/nitrotron3/build/nitrotron3-t3k-bass.bin` over **Daisy-Updater**. The prototype reported **Running NitroTron3 T3K Bass** after 64 valid audio blocks and trial confirmation. Desktop tests exercise all four positions and bypass. Live performance and levels still need checking.

## Play

Start with **Output** low and the other knobs at noon. The app starts in bypass. Tap and release the footswitch to engage it. The status LED lights when active. **Gate** blends dry bass into the effect, fully clockwise for wet only. **Output** sets the master volume even in bypass. **Input** now changes the character of the sound.

| Position | Input | Bass | Mid | Treble |
|---|---|---|---|---|
| 1 · Bordun | Detuned voices ← clean → FM | Octave | Interval | Low-pass ← open → high-pass |
| 2 · Sprawl | Reverb ← off → feedback | Reverse ← live → forward | Smear ← neutral → chop | Bit glitches ← clean → timing glitches |
| 3 · Schism | Octave stack ← clean → fuzz | Filter cutoff | Resonance | Swell ← static → auto-wah |
| 4 · Talking bass | Saw ensemble → pulse | Vowel | Mouth size | Envelope direction and depth |

1. **Bordun** follows single notes. Try Bass near 10:30 for an octave above and Mid at noon for no extra interval.
2. **Sprawl** scatters fragments of your playing. Try Bass at 1:30 and Mid at 9 o’clock, then sweep Bass below noon to reverse the grains. The selected processor keeps running in bypass, so Sprawl can still capture sound.
3. **Schism** uses a resonant ladder filter. Set Input to 3 o’clock and Treble to 2 for fuzz that responds to picking strength. Keep resonance low to start. At high settings the filter can sustain a tone on its own.
4. **Talking bass** runs a tracking synth through the Grendel vowel filter. Sustain a note and sweep Bass. Turn Treble away from noon to make the attack change the vowel. No microphone is needed.

## Source and license

The original [NitroTron3 project](https://github.com/tronstoner/NitroTron3/tree/d259c25317bd86f700f7f04817c0a0e75b3745fa) is by tronstoner / Nitro Mahalia. Its [GPLv3 license](https://github.com/tronstoner/NitroTron3/blob/d259c25317bd86f700f7f04817c0a0e75b3745fa/LICENSE) applies to the upstream DSP and the combined NitroTron3 application. The loader keeps its own MIT license.

[extract.py](extract.py) checks the upstream revision and reads the DSP and initialization sections into a local include. It redirects the three preset reads to the carrier controls. [engine.h](engine.h) handles the control mapping, fades and level management. The checkout, generated DSP and firmware binaries stay out of this repository.
