# How wireless loading works

[Overview](../README.md) · [Hardware](hardware.md) · [Installation](setup.md)

The [stock v0.0.2 Companion](https://github.com/tone-3000/t3k-diy-pedal/blob/v0.0.2/app/README.md#flashing) enters DFU, rewrites the preset region and reboots for a bank change. The firmware image has its own region. Here, the audio app handles preset updates directly. Only an application swap invokes the resident installer.

| | Change sounds | Change the Daisy application |
|---|---|---|
| Where | Local Companion on the home network | Browser on the pedal’s password-protected Daisy-Updater network |
| Action | **Send to Pedal** | **Upload and install** |
| File | Four-position NAMP v2 bank, up to 128 KiB | Compatible BOOT_SRAM binary, up to 256 KiB |
| Receiver | Running TONE3000 audio app | Custom resident installer in Daisy internal flash |
| What you hear | Brief dry signal, then the selected sound | Audio stops while the Daisy restarts |
| Recovery | Previous valid bank survives an interrupted write before commit | An unconfirmed trial is skipped at the next boot |

## Companion and local server

The upstream React app already handled sign-in, browsing, preview, model conversion and rotary order. The patch adds **Send to Pedal** and **Export preset bank**. Both reuse the existing bank builder. The Companion checks the effective sample rate of each NAM when selected and again before building the bank. Missing rates and rates other than 48 kHz are rejected. It converts each compatible `.nam` into a compact `.namb` payload, processes any cabinet IR and packs four entries into one bank.

The browser posts the bank to `/pedal/send` on the same computer. A local Vite handler adds the pairing code server-side and forwards the file to the XIAO. It matches the transfer ID before reporting success. When a status reply goes missing, it retries the status read for up to 40 seconds without automatically sending the bank a second time. A receipt from the ESP only means the file arrived. Success requires Daisy’s final acknowledgement.

The official hosted app does not include this local handler. A static copy of the web UI alone cannot handle paired uploads. The wireless Companion removes stock USB flashing and firmware installation. **Sync from pedal (USB)** only reads the preset directory. Use Daisy-Updater for application changes or follow [Return to stock](recovery.md#return-to-stock) to replace the installer.

## XIAO firmware

The XIAO keeps its own setup access point available while it joins the home network. It advertises `daisy-pedal.local` using mDNS, buffers a complete upload in PSRAM, checks basic file structure and allows one transfer at a time. It drives the serial protocol and reports the outcome. The two control transistors are only needed for restarting the Daisy and entering the installer.

- A paired client posts multipart field `preset` to `/presets` with `X-Daisy-Upload: 1` and `X-Daisy-Pairing`. The response is HTTP 202 with `X-Daisy-Transfer`. Poll `/presets/status` with the pairing header and check the same ID. The first response line is the state, the second is a message.
- Setup, network settings and Daisy firmware uploads use the pedal access point at [192.168.4.1](http://192.168.4.1/). The firmware form posts field `firmware` to `/update` and reads `/status`. A home-network browser visiting the root URL gets a setup-network reminder by design.
- The prototype uses plain HTTP and accepts unsigned firmware. Use a trusted network and trusted builds. Keep the pairing code and access-point password private. Never expose the endpoints to the internet. CRC checks detect damaged transfers and do not authenticate a publisher.

## Daisy application and installer

Both protocols use 3.3 V UART at 115200 baud, 8N1, with little-endian lengths and CRC-32 values. The XIAO waits for an acknowledgement after each chunk of up to 128 bytes.

**Presets.** The XIAO sends `N`. The running app passes dry audio to free CPU time for UART, replies `P`, and receives length, CRC and bank bytes. It checks bounds, checksums, model architecture, sample rate, finite values and IR limits, then tries loading every populated preset. It writes the inactive bank, verifies the readback and writes the commit marker last. It reloads the current rotary position and replies `I` on success. On startup it selects the newest valid bank. A rejected bank leaves the previous selection available.

**Firmware.** The XIAO holds D12 low, waits 5 ms, pulses NRST low for 50 ms and releases the request after the startup report. The installer announces `RX_READY_V2` and accepts a `T3K2` header, size, CRC and image. The ESP compares a full RAM readback. Daisy verifies the inactive flash copy before marking it for one trial. On normal boot the installer copies the chosen image to AXI SRAM. The TONE3000 port keeps the time-critical NAM and convolution code in ITCM.

The port confirms the trial only once its convolver initializes and eight audio callbacks run. It then reports `APP READY` over UART. During installation, if startup times out, the ESP pulses reset again. The installer skips an attempted, unconfirmed image and selects the last confirmed app. With no confirmed image, upload a replacement through the setup page. A crash after confirmation does not trigger automatic rollback.

| External flash offsets, inclusive | Purpose |
|---|---|
| 0x71D000–0x73DFFF | Bank A, 4 KiB metadata plus 128 KiB payload |
| 0x73E000–0x75EFFF | Bank B, same layout |
| 0x75F000–0x75FFFF | Installer ownership marker |
| 0x760000–0x7AFFFF | App A, image begins at 0x770000 |
| 0x7B0000–0x7FFFFF | App B, image begins at 0x7C0000 |

These are offsets from the QSPI base, 0x90000000. Back up existing code and data before first installation. Changing the resident installer replaces the current internal-flash boot path. The installer expects its unclaimed region from 0x75F000 onward to be erased. Investigate existing contents if it refuses to claim that region. The preset writer assumes exclusive ownership of its two slots.

## Porting another Daisy project

Start with `firmware/example/main.cpp` and the shared headers in `firmware/installer/`. Build for `BOOT_SRAM` at 0x24000000 with the expected initial stack at 0x20020000. Keep the image within 256 KiB, preserve the handoff area at 0x24078000 and respect the reserved QSPI region. Adapt the carrier controls and audio routing. Reserve D12, D13 and D14. After meaningful startup checks, call `update::confirmTrialBoot(seed.qspi)` and send an `APP READY <name>` line promptly over UART. The ESP waits about two seconds.

This provides wireless app installation for adapted projects. Runtime preset loading also requires an application-side receiver and a compatible data format. A stock Daisy binary cannot be assumed to work. The ESP sketch itself still uses USB for updates.

## Prototype tests

- Hardware tests covered serial echo, GPIO-controlled reset, installer entry and a deliberately stalled trial followed by recovery to the previous app.
- A browser test used two real SansAmp bass captures with a simulated catalog session and the real home-network, XIAO and Daisy transfer path. Daisy confirmed the bank was active. A corrupt bank was rejected, and a saved bank survived a firmware restart.
- A separate software test dropped a status reply and confirmed one upload with a retried status read. The revised confirmation handling still needs a repeat test on the original Mac. These tests do not establish compatibility with every model, board revision or enclosure.
