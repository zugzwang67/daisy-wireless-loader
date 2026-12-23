# Back up the pedal and return to stock

[Installation](setup.md) · [Wiring](hardware.md) · [Flash layout](design.md#daisy-application-and-installer)

A failed trial can roll back to a **previously confirmed wireless app**. Returning to the original TONE3000 bootloader and firmware is a separate USB procedure. The custom installer replaces the bootloader in internal flash. The stock application and presets live in external QSPI flash.

## Before installing the loader

1. **Save your sounds.** On a working stock pedal, use **Sync from pedal** in the [stock Companion](https://www.tone3000.com/diy-pedal/app) over Daisy USB. Record the four positions and the order of both blocks. Save your original NAM and IR files separately, including any models that sync cannot resolve. Sync reads a directory of model IDs, so it cannot recover missing source files.
2. **Keep a stock build.** Save the original release and bootloader files or prepare the clean stock checkout below. Record the version you used. Keep backups outside this repository.
3. **Back up internal flash.** Mute the amp and disconnect 9 V. Use the bare Seed3 over USB, isolated from the XIAO signals, or follow the [two-board USB power instructions](setup.md#2-program-and-pair-the-boards). Hold BOOT, tap RESET, then release BOOT. Run `dfu-util -l`. Check that only one DFU device is connected and alternate 0 shows **Internal Flash** at `0x08000000`. Both bootloaders can report `0483:df11`, so check the memory description too.

In a new private backup folder, use [dfu-util](https://dfu-util.sourceforge.net/dfu-util.1.html) to read the 128 KiB internal flash twice. These commands read from the device.

```sh
dfu-util -d ,0483:df11 -a 0 -s 0x08000000:131072 -U seed3-internal.bin
dfu-util -d ,0483:df11 -a 0 -s 0x08000000:131072 -U seed3-check.bin
wc -c seed3-internal.bin seed3-check.bin
cmp seed3-internal.bin seed3-check.bin
```

Each file should be 131072 bytes and `cmp` should report no differences. Stop on any error or unexpected result. Do not unprotect or erase the device to obtain a backup.

**These files exclude external flash.** For a custom app, irreplaceable bank or other QSPI data, stop until you have a verified external backup using a programmer that supports the Seed3’s external flash. The wireless build reserves offsets `0x71D000` through `0x7FFFFF`. A blank Seed3 has no stock sounds to sync.

## Return to stock

Keep the amp muted. Save any wireless preset selections and source files you want to use again. The stock firmware does not use the wireless bank slots.

1. Disconnect 9 V and USB. Remove the power jumper and isolate the add-on’s signal wires before using the Daisy alone. Keep the add-on disconnected for stock operation.
2. Connect the Seed3 by USB. Hold BOOT, tap RESET, then release BOOT to enter [STM32 ROM DFU](https://docs.daisy.audio/troubleshooting/web-programmer-troubleshooting). Verify internal flash as above.
3. In Chrome or Edge, open the **stock** [TONE3000 Companion](https://www.tone3000.com/diy-pedal/app) and choose **Install firmware**. Connect to the STM32 DFU device to restore the Daisy bootloader. When prompted, connect again to **Daisy Bootloader** to write the stock application to QSPI. If the bootloader times out, tap RESET and tap BOOT while its LED is breathing. See the [upstream installation guide](https://github.com/tone-3000/t3k-diy-pedal/blob/v0.0.2/app/README.md#installing-firmware).
4. After restart, check the stock preset positions. Rebuild and flash the bank from your saved selections if needed. Disconnect USB before returning to normal carrier power. Test at low volume.

### Restore v0.0.2 from source

For a pinned release, use this alternative to step 3. Prepare a **separate, unmodified** checkout outside the loader repository before touching the device. Use the [build tools](setup.md#1-build-the-resident-installer-and-application) and follow the [stock flashing instructions](https://github.com/tone-3000/t3k-diy-pedal/tree/v0.0.2#flashing).

```sh
git clone --branch v0.0.2 --recurse-submodules https://github.com/tone-3000/t3k-diy-pedal.git t3k-stock
make -C t3k-stock -j4
```

With the Seed3 in ROM DFU and the internal target verified, run `make -C t3k-stock program-boot`. This replaces the custom installer. Tap RESET, then tap BOOT while the LED is breathing. Check that `dfu-util -l` now lists the Daisy bootloader’s external flash at `0x90000000`. Run `make -C t3k-stock program-dfu` to install the stock application, then continue with step 4. Never run these stock write commands from the patched checkout.
