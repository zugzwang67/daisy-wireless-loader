# Build and install

[Overview](../README.md) · [Wiring](hardware.md) · [Flash layout](design.md#daisy-application-and-installer)

Use a fresh checkout and run all shell examples from the repository root unless indicated. Allow space for two libDaisy trees. The commands below build from source without redistributing third-party binaries or captures.

Use a **65 MB Seed3**. The installer stages firmware and the wireless app buffers banks in external SDRAM. The 1 MB version is unsupported.

**Before flashing**, follow the [backup and stock recovery guide](recovery.md). The installer replaces the internal boot path. It reserves external flash from offset `0x75F000` and the preset writer uses `0x71D000` through `0x75EFFF`. Check the wiring and power jumper before applying USB or 9 V.

## 1. Build the resident installer and application

Use Git, GNU Make, Arm GNU Toolchain 13.3.Rel1 on PATH and dfu-util for initial programming. The installer and example use their own pinned libDaisy checkout. The TONE3000 app uses its release submodule.

```sh
git clone https://github.com/daisyAudio/libDaisy.git libDaisy
git -C libDaisy checkout d74d16d43e4b3079725552ea9bbabc0114292ce7
git -C libDaisy submodule update --init --recursive
make -C libDaisy -j4
make -C firmware/installer -j4
make -C firmware/example -j4

git clone --branch v0.0.2 --recurse-submodules https://github.com/tone-3000/t3k-diy-pedal.git
bash integrations/tone3000/build.sh t3k-diy-pedal wireless-presets
```

The script checks upstream commit `b401c563331f24bdbf17d3db8d48b74444b2bbd6`, applies the firmware patch and builds `integrations/tone3000/build/tone3000-v0.0.2-wireless-presets.bin`. The default build is `wireless-presets`. The installer binary is `firmware/installer/build/daisy_installer.bin`. Only the application binary goes into the Wi-Fi upload form.

## 2. Program and pair the boards

**Start with the amp muted, pedal 9 V unplugged and the XIAO power jumper removed.** Leave the antenna connected. Choose the wiring arrangement before plugging in USB.

- **Before joining the boards (preferred)** — Leave the four signal wires disconnected. Program the XIAO over USB, disconnect it, then move the cable to the Daisy. Finish the wiring with all power off.
- **Already wired** — Connect both boards to USB for the programming session, with the jumper out. Keep both powered while using UART. If you only have one cable, isolate the signals first. Avoid leaving an active TX line connected to an unpowered board.

1. Program `firmware/xiao_loader/xiao_loader.ino` over XIAO USB. Use the Seeed XIAO ESP32S3 board, OPI PSRAM and USB CDC on boot. The tested Arduino ESP32 platform was 4.0.0. The CLI board string was `esp32:esp32:XIAO_ESP32S3:CDCOnBoot=default,USBMode=default,PSRAM=opi`.
2. Send `w` in the XIAO serial monitor at 115200 to retrieve the generated **Daisy-Updater Wi-Fi password**. Record it privately.
3. With backups complete and the Seed3 on USB, hold **BOOT**, tap **RESET**, then release **BOOT**. Run `dfu-util -l` and confirm a single target with **Internal Flash** at `0x08000000`. Stop if you see only external flash or are unsure which board is selected. Run `make -C firmware/installer program-dfu` to write the **resident installer**. Keep BOOT and RESET accessible for recovery.
4. Disconnect both USB cables. If you have not checked the 5 V supply yet, leave the four signals disconnected and the jumper out for the [meter checks](hardware.md#connections). Unplug 9 V after measuring. Finish the signal wiring and fit the jumper with **all power off**.
5. With USB disconnected, power the assembled pedal from 9 V. Connect the laptop to **Daisy-Updater**, open [the setup page](http://192.168.4.1/) and upload the wireless-presets `.bin`. Wait for the correct app to report ready.
6. Enter home Wi-Fi settings on that page and save the separate **Companion pairing code**. Return the computer to the home network. No USB or manual button sequence is needed for ordinary uploads.

## 3. Start the modified Companion

Use a current Node.js LTS with npm. Apply the Companion patch and keep local settings out of Git.

```sh
bash integrations/tone3000/prepare-companion.sh t3k-diy-pedal
```

The script applies the Companion patch, excludes local settings from Git in that checkout and copies the launcher beside the app directory. Register `http://localhost:3001` as the redirect URI in TONE3000 Settings → API Keys.

**On macOS** run the launcher. It asks for the publishable key and the pedal pairing code, installs dependencies and opens the browser. Keep its Terminal window open.

```sh
bash "t3k-diy-pedal/Start Wireless Companion.command"
```

**Manual setup** works from the `t3k-diy-pedal/app` directory. Copy `env.example` to `.env.local` on first use and fill in these values.

- `VITE_PUBLISHABLE_KEY` is your TONE3000 publishable key.
- `DAISY_PEDAL_PAIRING` is the 32-character code from the pedal setup page. Uncomment this entry.
- `DAISY_PEDAL_HOST` defaults to `daisy-pedal.local`. If discovery fails, use the pedal’s home-network IP without a URL scheme.

Run `npm ci` and then `npm run dev` from the app directory. Restart the server after changing any settings.

## First sound check

Turn down your amp before testing. Open [the local Companion](http://localhost:3001), sign in, put a 48 kHz NAM A2-Lite capture in position 1 and leave position 2 empty. Click **Send to Pedal** and wait for **Preset bank saved and active**. Switch between 1 and 2 to compare the capture with dry audio. Power-cycle the pedal to check persistence.

A send replaces all four positions. Use **Export preset bank** to save a local copy of the current selection. Keep your source selections for editing. Wireless sync back to the app is not implemented.

## Troubleshooting and recovery

| Symptom | Check |
|---|---|
| The pedal’s LAN address says to use 192.168.4.1 | This is expected. For setup join Daisy-Updater first. For preset sends open the local Companion. |
| A capture reports a missing or unsupported sample rate | Choose a 48 kHz A2-Lite capture for each NAM block. The Companion checks both blocks before sending or exporting. Cabinet IRs are converted separately. |
| Pairing fails | Use the pairing code shown on the setup page. The access-point password is separate. |
| Upload receipt or final status is missing | Check the current sound before retrying. A missing reply can occur after a successful save. Try the LAN IP in `DAISY_PEDAL_HOST`. |
| The pedal reports no wireless preset receiver | Install the wireless-presets app, check crossed TX/RX and shared ground, and confirm D12 idles HIGH. |
| A trial fails to start | Wait for a recovery reset. With no previous confirmed app, join Daisy-Updater and send a known-good compatible image. |
| Resident installer needs repair | Return to STM32 ROM DFU over USB and repeat the installer step. Preserve backups. Inspect the [reserved QSPI regions](design.md#daisy-application-and-installer) before erasing anything. |

Use Daisy-Updater for compatible Daisy applications. The modified Companion keeps **Sync from pedal (USB)** for reading the preset directory and removes the stock USB write controls. The XIAO still uses USB to update its own sketch. To remove the wireless loader, follow [Return to stock](recovery.md#return-to-stock).
