# Contributing

Use the [setup guide](docs/setup.md) with upstream v0.0.2. Report the Seed revision, XIAO variant, power arrangement, app build, and the steps needed to reproduce a problem. Omit credentials, network identifiers and captures you do not have permission to share.

## Keep changes reviewable

- For UART changes, check both the XIAO sender and the Daisy receiver. Document new status values and check that interrupted writes leave the previous slot usable.
- For the Companion, keep export independent of the Wi-Fi service. Preserve the stock upstream USB workflow when developing an upstream contribution. Test wireless sends only on a compatible custom installation.
- For upstream work, start from the target project's current branch. The two patches here target v0.0.2. Split out unrelated effects and hardware-specific behavior before proposing changes.

## Local checks

After installing dependencies and applying the patches, run these commands from the root. They compile and test software without writing a device.

```sh
make -C firmware/installer -j4
make -C firmware/example -j4
bash integrations/tone3000/build.sh t3k-diy-pedal
arduino-cli compile --fqbn esp32:esp32:XIAO_ESP32S3:CDCOnBoot=default,USBMode=default,PSRAM=opi firmware/xiao_loader
npm --prefix t3k-diy-pedal/app run build
node tools/check-companion.mjs
```

The last check exercises sample-rate validation for both NAM blocks and renders the wireless controls. It also starts a local simulated pedal, drops the first status reply and counts uploads. It needs the patched Companion checkout with npm dependencies. No account, capture or pedal is needed.

## Bench checks

Use a development unit with backups. A full firmware install restarts the Daisy. The example app only echoes UART data and has no audio processing.

1. Install the example image from `firmware/example/build/` over Daisy-Updater. Verify the ready report. With the bench USB power arrangement, `u` on the XIAO serial monitor checks echo. The audio app does not implement echo.
2. Install the TONE3000 wireless build. Send a bank twice, changing the selected capture between sends. Check the same bank after a power cycle.
3. After at least one confirmed boot, a separate `hang-test` build intentionally stalls during setup. Verify the XIAO reports rollback to the last confirmed app. Never distribute the hang-test image as a working application.

For optional serial diagnostics, install pyserial and run `python3 tools/uart_firmware_transfer.py --help`. The tool needs the XIAO USB port specified explicitly. Even a RAM-only transfer resets Daisy. Use the [power precautions](docs/hardware.md) and keep the serial monitor closed during a transfer.

## Optional firmware experiments

Follow the [experiment guide](experiments/README.md) and clone the pinned [NitroTron3 dependency](experiments/nitrotron3/README.md#build-and-install) before checking that port.

```sh
bash integrations/tone3000/build.sh t3k-diy-pedal bass-effects
make -C experiments/voice-lab check
make -C experiments/nitrotron3 check
```

Each standalone app check builds an SRAM image, checks its size, vectors and ready message, then runs numerical tests on the host. These checks do not install firmware or measure real-time performance on the pedal. Keep external source trees, generated includes, binaries and local test logs out of commits.
