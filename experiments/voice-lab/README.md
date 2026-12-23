# Voice Lab v1

[All experiments and upload instructions](../README.md) · [Return to TONE3000](../README.md#return-to-tone3000)

Voice Lab uses the pedal’s single analog input. The two vocoders generate their own carrier inside the Daisy, so you can try them with just a microphone and a suitable analog output. The app also includes pitch shifting and radio echo. It does not require MIDI or a computer while playing.

## Build and install

After the [initial build](../../docs/setup.md#1-build-the-resident-installer-and-application), run this from the repository root.

```sh
make -C experiments/voice-lab check
```

Upload `experiments/voice-lab/build/t3k-voice-lab-v1.bin` over **Daisy-Updater**. Look for **Running Voice Lab v1**. The app waits for 128 valid audio blocks before confirming the trial. The firmware builds and passes desktop tests. Hardware startup, gain, switching and sound still need checking.

## Connect a microphone

Use a mic preamp, an interface send or one channel of a powered microphone’s analog monitor output. A USB microphone needs its own power and a working analog monitor path. The pedal input supplies no microphone power. Start with the source level low and monitor on headphones to avoid feedback.

1. Set **Input** and **Output** fully counterclockwise. Choose position 1. Set Bass, Mid and Treble to noon and Gate to 3 o’clock.
2. Hold the footswitch for half a second to display the input meter. Speak and raise Input slowly until louder syllables light two or three LEDs. Back off at four LEDs or a flashing status light. Release to see the selector position again.
3. The app starts in bypass. Raise Output until dry speech sounds clean. Tap and release the footswitch to engage the effect. The status LED lights. Sustain a vowel and sweep Bass, then try speech with sharp consonants.

## Controls

**Input** adds up to 36 dB of digital gain. **Output** sets master volume. Both remain active in bypass. **Gate** sets the mix, fully clockwise for wet only.

| Position | Bass | Mid | Treble |
|---|---|---|---|
| 1 · Robot vocoder | Carrier pitch, 72–288 Hz | Short to lingering syllables | Breath and consonants |
| 2 · Whisper vocoder | Dark to bright noise | Short to lingering syllables | Original voice consonants |
| 3 · Pitch shift | Octave down through unison to octave up | Adds a 68 ms dry double | Dark to bright |
| 4 · Radio | Wide to narrow passband | Drive | 120 ms echo and repeats |

The vocoders split the input into 18 bands. Each band shapes a matching part of an internal sawtooth or noise signal. Background sounds can trigger them too. Pitch shifting uses moving delay taps and can wobble on sustained notes. The radio effect deliberately distorts. Short delays live in RAM. The app saves no recordings or presets.
