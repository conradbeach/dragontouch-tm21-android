# Stock Android on a DragonTouch TM 21 calendar tablet

The DragonTouch TM 21 is a wall-calendar and photo-frame tablet. Its firmware is Android 10
built around a single calendar app, with no Play Store and no updates since 2020. This repo
records how we replaced it with plain Android 12 (with the Play Store), without unlocking the
bootloader, and what had to be fixed afterwards.

If you're an AI agent, or you want every command and number, read [AGENTS.md](AGENTS.md).

## What the tablet runs now

- **Android 12.1**, from phh's generic system image (GSI) for Project Treble devices:
  release v416, the `arm32_binder64` "gogapps" build. It includes Google's lightweight Go
  apps and the Play Store, which suits the tablet's 2 GB of RAM.
- **The original hardware drivers and kernel.** Only the Android system on top was replaced,
  plus one corrected sensor config file.
- **A tiny touchscreen fix** (`touchrotate/`) that starts at boot, and a **sensor fix**
  (`sensors/`) for auto-rotate. See below.

## How it went, in short

1. **Getting connected.** The first cable was charge-only, and over USB-C to USB-C the
   tablet acted as the USB host, so the computer couldn't see it. A known data cable from a
   USB-A port fixed both problems.
2. **Backing up.** The stock firmware gives root over USB, so we copied every partition
   (and the user's photos) to the computer and verified each copy with checksums before
   changing anything.
3. **No bootloader unlock needed.** The bootloader refused every unlock command, but it
   accepts flashing while locked. The system partition isn't integrity-checked on this
   device, so a new system boots without unlocking.
4. **A way back first.** We confirmed a recovery route that doesn't depend on Android
   working: holding the reset button (next to the USB-C port) while plugging in power puts
   the chip into Allwinner's FEL mode. From there `sunxi-fel` can send it into fastboot.
5. **Flashing.** We built a new `super` partition image (new Android system plus the
   original vendor drivers) on the computer and flashed it. It took about 11 minutes.
6. **Fixing what broke** (details below).

## Things that needed fixing

| Problem | Cause | Fix |
|---|---|---|
| Touches landed in the wrong places | The touchscreen reports its axes rotated 90°; the stock firmware corrected this with custom Android code the generic image doesn't have | `touchrotate`: a 3 KB program that rotates touch coordinates before Android sees them |
| No on-screen keyboard | The built-in infrared remote receiver identifies as a full keyboard | Turned on "show on-screen keyboard while a physical keyboard is connected" |
| Setup screens in Azerbaijani | An accidental tap in the language picker (made worse by the touch problem) | Switched the language back |
| Settings opened on one page with a black left half | The tablet-style two-pane Settings layout doesn't draw its left (menu) pane on this hardware | Turned off the two-pane layout with a feature flag |
| Photo screensaver showed "No photos" | The built-in photo screensaver is never asked for storage permission | Granted it over adb; photos now arrive from a phone via LocalSend |
| No auto-rotate | Android's security policy blocked the sensor service from talking to Android 12; once fixed, the accelerometer was mounted 180° off | Added one security-policy rule, and flipped two axes in the vendor's accelerometer config |
| Microphone hears nothing | Unknown: possibly damaged by a paper clip pushed into the mic hole while looking for the reset button, or never working on this calendar device | Not fixed (not needed) |
| Wallpapers "disabled by admin" | The stock firmware switches off Android's wallpaper service | Not fixed (not needed). Don't use phh's "disable vendor overlay" switch; see AGENTS.md |

## If you have a similar tablet

Many cheap Allwinner A133 tablets and frames share this design: Android 10, a 32-bit system
on a 64-bit chip, and a bootloader that flashes while locked. The general approach should
carry over, but check your own device's partition sizes, touchscreen behavior and recovery
route before writing anything. AGENTS.md lists exactly what we checked and how.

## Credits

- [phhusson/treble_experimentations](https://github.com/phhusson/treble_experimentations)
  for the generic system images.
- [wesbos/photo-frame-dashboard](https://github.com/wesbos/photo-frame-dashboard/blob/main/docs/allwinner-a133-loofii-c3.md)
  for documenting the same approach on another A133 device, including the FEL-to-fastboot trick.
- [linux-sunxi/sunxi-tools](https://github.com/linux-sunxi/sunxi-tools) for `sunxi-fel`.
