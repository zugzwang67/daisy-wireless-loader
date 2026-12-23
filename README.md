# Daisy Wireless Loader

Daisy Wireless Loader adds Wi-Fi to the [TONE3000 DIY pedal](https://github.com/tone-3000/t3k-diy-pedal), allowing you to load NAM captures and install compatible Daisy firmware wirelessly. An ESP32 handles wireless transfers while the Daisy Seed3 processes audio and reads the pedal controls. After initial setup, no USB connection is required.

## Project status

**Working prototype.** Tested on one TONE3000 DIY pedal with a **65 MB Daisy Seed3** and a Seeed XIAO ESP32-S3. The installer and preset receiver use external SDRAM, so the [1 MB Seed3](https://daisy.audio/products/seed3) is unsupported.

You’ll need to solder the add-on, program both boards once over USB and run the modified Companion locally. Wireless presets support **48 kHz NAM A2-Lite** captures and cabinet IRs. Other Daisy apps need to be [adapted for the installer](docs/design.md#porting-another-daisy-project).

This is an independent community project. Build reports, feedback and contributions are welcome!

## Project goals

- **Change presets without a reboot.** Send Neural Amp Modeler (NAM) captures and cabinet impulse responses over home Wi-Fi.
- **Try different effects on the same hardware.** Install compatible Daisy applications from a browser and reuse the pedal’s knobs, selector and footswitch.
- **Recover from a failed update.** Automatically return to the last confirmed application if a new one fails its startup checks.
- **Help others build on the mod.** Share the wiring, source code and working examples for adapting other Daisy projects.

[Wiring and parts](docs/hardware.md) · [Build and install](docs/setup.md) · [How it works](docs/design.md) · [Firmware experiments](experiments/README.md)

![The XIAO ESP32-S3 bridges Wi-Fi to the Daisy Seed3 over UART. On home Wi-Fi, the modified Companion sends NAM presets to the modified TONE3000 firmware without a reboot. On Daisy-Updater Wi-Fi, a browser sends a compatible firmware file to the Daisy installer, which restarts the pedal and can roll back a failed startup.](docs/images/overview.png)

## How it works

A Seeed XIAO ESP32-S3 hosts the firmware upload page and transfers files over a two-way UART connection. Two transistor circuits let it request installation and reset the Seed3 without anyone pressing the pedal’s internal buttons. The Daisy still processes the audio and reads the pedal controls.

| What you want to do | Where to connect | What happens |
|---|---|---|
| **Install an application** | Join **Daisy-Updater** and open [the upload page](http://192.168.4.1/). | The ESP32 transfers a compatible `.bin` to the resident installer. The Daisy restarts and confirms the new app after startup checks. If the trial fails before confirmation, the installer can return to the last confirmed app. |
| **Change NAM presets** | On home Wi-Fi, use **Send to Pedal** in the modified TONE3000 Companion. | The running TONE3000 app verifies and saves the bank. You briefly hear dry audio, then the selected sound returns without a reboot. |

The stock v0.0.2 USB workflow uses DFU to update the preset region and reboots the pedal. Our TONE3000 firmware and Companion patches replace that step with a live bank transfer. Each send replaces all four rotary positions, including empty ones. Each position supports a 48 kHz A2-Lite capture and an optional second capture or cabinet IR. Saved banks work offline.

## What can I run?

- [TONE3000 wireless presets](integrations/tone3000/README.md) for amp captures and cabinet responses.
- [Bass effects](experiments/README.md#bass-effects) for harmonic tremolo, envelope filter, octave fuzz and triangle tremolo.
- [NitroTron3](experiments/nitrotron3/README.md) for tracking synth, granular delay, octave fuzz and talking bass.
- [Voice Lab](experiments/voice-lab/README.md) for robot and whisper vocoders, pitch shifting and radio echo.

Each is a separate application. To bring another project to the pedal, start with the [minimal example](firmware/example) and [porting guide](docs/design.md#porting-another-daisy-project). A stock Daisy binary may use a different flash layout or pin assignment.

## Build your own

1. [Check the hardware and wiring](docs/hardware.md). The add-on uses four signal wires, a shared ground and a separate 5 V supply derived from the pedal’s 9 V input.
2. [Install the loader](docs/setup.md). The first setup uses USB on both boards and replaces the Daisy bootloader. [Back up your pedal](docs/recovery.md) first and keep the stock recovery files.
3. [Pair the Companion](docs/setup.md#3-start-the-modified-companion) for NAM transfers or [build an experiment](experiments/README.md) for the browser uploader.

> Tested on one Seed3 pedal. The loader accepts unsigned firmware over HTTP. Use a trusted network and trusted builds, and keep USB recovery accessible.

## Source and contributions

The [XIAO sketch](firmware/xiao_loader) handles Wi-Fi, UART and recovery. The [Daisy installer](firmware/installer) manages application slots and trial boots. The [design notes](docs/design.md) cover the protocol, memory map and test coverage. See [Contributing](CONTRIBUTING.md) for checks and suggestions for upstream changes.

## Credits and license

The loader is an independent community project under the [MIT License](LICENSE). Thanks to [TONE3000](https://github.com/tone-3000/t3k-diy-pedal), [Daisy](https://github.com/daisyAudio/libDaisy) and [daisyConvol](https://github.com/VZtec/daisyConvol). The TONE3000 patches retain the [original MIT notice](integrations/tone3000/LICENSE.upstream). The optional [NitroTron3 port](experiments/nitrotron3/README.md#source-and-license) uses external GPLv3 code. Bring your own captures and IRs.
