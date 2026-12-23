# Firmware experiments

These apps reuse the same Seed3, knobs, four-position selector and footswitch. The XIAO and resident installer stay in place. Moving between apps restarts the Daisy. Turning the selector changes sounds within the current app.

| Application | Positions 1 through 4 | What has been checked |
|---|---|---|
| [Bass effects](#bass-effects) | Harmonic tremolo, envelope filter, octave-down fuzz, triangle tremolo | Built and tried on the prototype |
| [NitroTron3](nitrotron3/README.md) | Bordun, Sprawl, Schism, talking bass | Desktop tests and confirmed wireless boot on the prototype. Live controls and levels still need checking. |
| [Voice Lab v1](voice-lab/README.md) | Robot, whisper, pitch shift, radio | Desktop tests and firmware build. Hardware testing pending. |

## Before you switch

Follow [setup steps 1 and 2](../docs/setup.md) first. Keep the working TONE3000 image and a copy of your presets. The experiments use the libDaisy submodule in the v0.0.2 `t3k-diy-pedal` checkout from step 1. The two standalone apps also need Python 3 and a desktop C++17 compiler (`g++` by default). Run the commands from the repository root.

1. Build an app using its instructions below or in its linked guide. Only upload the application `.bin` built for this loader.
2. Mute the amp. Join **Daisy-Updater**, open [the firmware uploader](http://192.168.4.1/) and upload the file. Leave power on until the page reports the running app.
3. Start with Output down. Bring up the level gradually. NitroTron3 and Voice Lab start in bypass. Tap and release the footswitch to engage them.

## Bass effects

This build uses the [TONE3000 integration](../integrations/tone3000/README.md) and needs no capture files.

```sh
bash integrations/tone3000/build.sh t3k-diy-pedal bass-effects
```

Upload `integrations/tone3000/build/tone3000-v0.0.2-bass-effects.bin`. Start with position 1, then compare it with 4. The first alternates emphasis between lows and highs. The fourth pulses the whole signal. Try changing your picking strength on 2 and playing single notes on 3.

The earlier `bass-check` build embeds a user-supplied bank. The `bass-fx` variant adds a 650 Hz band-pass on position 3 and a 5 Hz tremolo on 4. See the [build variants](../integrations/tone3000/README.md) for details.

## Return to TONE3000

Upload `integrations/tone3000/build/tone3000-v0.0.2-wireless-presets.bin` through the same firmware page. Rebuild it if needed.

```sh
bash integrations/tone3000/build.sh t3k-diy-pedal wireless-presets
```

The experiments leave the saved NAM banks alone. Only the wireless-presets app accepts **Send to Pedal** from the Companion. Automatic rollback covers a trial that fails before confirmation. Once the new app confirms, switching back is another firmware upload.
