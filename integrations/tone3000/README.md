# TONE3000 v0.0.2 integration

[Build and pair the pedal](../../docs/setup.md) · [Protocol and memory map](../../docs/design.md) · [Original MIT notice](LICENSE.upstream)

The patches apply to separate parts of [t3k-diy-pedal at v0.0.2](https://github.com/tone-3000/t3k-diy-pedal/tree/v0.0.2). Both helper scripts check the source revision. Use a dedicated checkout. They apply changes in place and recognize already applied patches.

| Script | Scope |
|---|---|
| [build.sh](build.sh) | Applies the [Daisy firmware patch](tone3000-v0.0.2.patch), links against the [installer headers](../../firmware/installer), builds a BOOT_SRAM application and checks its size |
| [prepare-companion.sh](prepare-companion.sh) | Applies the [Companion patch](tone3000-preset-export.patch) and copies the Mac launcher. No firmware build required for export alone |

The local Companion supports wireless sends, bank export and read-only USB sync. It omits the stock USB write controls. Both NAM slots require a 48 kHz capture. To replace an older patched Companion, prepare a fresh v0.0.2 checkout and keep your local settings private.

The default `wireless-presets` target is the one to install for normal use. The script also retains these development builds.

- `bass-effects` is a separate four-effect demo with harmonic tremolo, envelope filter, octave-down fuzz and triangle tremolo. Switching applications requires a firmware install.
- `release` builds the basic SRAM port without the runtime bank receiver.
- `bass-check` and `bass-fx` require a developer-provided `build/bundled_presets.h` defining an aligned `uint8_t bundledPresetBank[]` with a compatible NAMP bank. Captures are excluded here.
- `hang-test` deliberately stalls a trial to exercise rollback on a bench unit.

Run `bash integrations/tone3000/build.sh t3k-diy-pedal bass-effects` from the project root to build the effects demo. Return to the default application to resume wireless bank updates.
