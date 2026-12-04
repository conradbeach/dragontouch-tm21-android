# AGENTS.md: DragonTouch TM 21 → phh GSI (Android 12.1)

Complete technical record for agents (and humans) who need to repeat, repair, or extend this
work. The human summary is in [README.md](README.md). Everything below was observed on the
device unless marked as an assumption. Work done 2026-12-03.

## Device facts (stock)

| Item | Value |
|---|---|
| Product | DragonTouch TM 21 calendar/photo frame; USB IDs `1f3a:1007` (Android), manufacturer string "joyhong" |
| SoC | Allwinner A133, `ro.hardware=sun50iw10p1`, platform `ceres`, FEL SoC ID `0x1855` |
| Kernel | Linux 4.9.170, 64-bit (`CONFIG_ARM64=y`, `CONFIG_COMPAT=y`) |
| Userspace | 32-bit (`ro.product.cpu.abilist=armeabi-v7a,armeabi`) → needs **a64 / `arm32_binder64`** GSIs |
| Stock build | `Allwinner/ceres_aw/ceres-aw:10/QP1A.191105.004/JOY111012120:eng/test-keys`, patch 2020-11-05 |
| Treble | `ro.treble.enabled=true`, `ro.vndk.version=29`, dynamic partitions, **non-A/B** |
| RAM / storage | 2 GB (`ro.config.low_ram=true`), 32 GB eMMC |
| Display | 1920×1080 panel, landscape use; stock reported native 1080×1920 with `ro.vendor.sf.rotation=270` |
| Touchscreen | `hid-over-i2c 2575:0001`, X/Y range 0–32767 |
| Bootloader | U-Boot 2018.05 with Allwinner fastboot (`1f3a:1010`); `vbmeta.device_state=locked` |
| Stock home app | `com.fujia.calendar`; OTA app `com.waophoto.fota` |
| Root | Stock `adb shell` is **already root** (`uid=0`, context `u:r:su:s0`, `ro.debuggable=1`) |
| `/data` | f2fs on `UDISK`, **not encrypted** (no `fileencryption`/`forceencrypt` in fstab; `ro.crypto.state=unsupported`) |
| Hardware buttons | Power, volume up/down, reset hole next to the USB-C port (the other hole is the microphone port, not a button), 2 DC inputs |

### Partitions (`/dev/block/by-name`, eMMC `mmcblk0`)

```
p1 bootloader 72228864   p7  cache        805306368  p13 frp         524288
p2 env        16777216   p8  vbmeta        16777216  p14 empty     16252928
p3 boot       67108864   p9  vbmeta_system 16777216  p15 dtbo       2097152
p4 super    2147483648   p10 vbmeta_vendor 16777216  p16 media_data 16777216
p5 misc       16777216   p11 metadata      16777216  p17 UDISK   27951996416 (/data)
p6 recovery   33554432   p12 private       16777216  + mmcblk0boot0/boot1 (4 MiB each), rpmb
```

Stock `super` (lpdump): metadata version 10.0, max size 65536, **2 slots**, block device first
sector 2048, groups `default` (max 0) and `sb` (max **2139095040**). Logical partitions:
`system` 1447096 sectors, `vendor` 256136 sectors (131141632 bytes), `product` 419376 sectors,
`scratch` (two small extents). Space for a GSI with `product`/`scratch` dropped:
2139095040 − 131141632 ≈ 1.87 GiB.

Stock fstab (`/vendor/etc/fstab.sun50iw10p1`): `system`, `vendor`, `product` are
`wait,first_stage_mount,logical` with **no `avb` flag**, and the running device had no verity
targets (`/sys/block/dm-*/dm/name` = `system`, `vendor`, `product`, `scratch`, all linear).
No device-tree fstab. This is why a modified system boots on a locked bootloader.

## Connection gotchas

- A USB-C↔USB-C cable left the laptop in the USB **device** role (`/sys/class/typec/portN/data_role`
  = `host [device]`) and power sink: the tablet acted as host (OTG). Nothing enumerates in that state.
- The first USB-A→C cable was charge-only (no kernel USB events at all). A known data cable fixed it.
- Use a USB-A port on the computer. The tablet cannot power on from USB alone; DC power is needed.

## Backups

Taken before any change, over root `adb exec-out dd`, each verified against an on-device
`sha256sum` (`device.sha256`). Every partition except `UDISK`, `mmcblk0` and `rpmb`, plus
`getprop`, `/proc/cmdline`, `lpdump` and the vendor fstab. User files (`/sdcard`, 353 MB, mostly
`CloudAlbum` photos) and the calendar app's data dir (tar) are in `userdata/`.

`private.img` and `frp.img` contain device-unique data. DragonTouch publishes no factory
firmware, so these dumps are the only restore source.

**Off-device copies:** the backup folder (including the later `locksettings-backup-1925/`) was
zipped as `dragontouch-tm21-backup-2026-12-03.zip` (sha256 below) and uploaded by the owner to
their personal cloud storage. On the owner's computer the working copies are
`~/dragontouch-tm21-backup/` (dumps) and `~/dragontouch-tm21-gsi/` (GSI, built images, tools).

## Bootloader facts

- `fastboot flashing unlock` → `unknown cmd`. `fastboot oem unlock` → `the requst is invalid`.
  Unlocking does not appear possible. `getvar unlocked` → not supported; `secure: yes`;
  `max-download-size: 0x02000000` (32 MiB).
- OEM unlock *was* allowed from Android (no Developer options UI on this firmware) with
  `service call oem_lock 4 i32 1` (`setOemUnlockAllowedByUser`) → `sys.oem_unlock_allowed=1`.
  It made no difference to the bootloader.
- **U-Boot fastboot writes partitions while locked.** Verified harmlessly by rewriting `misc`
  with its own backup, then by a sparse round trip on `empty` (all zeros in stock): flash a raw
  pattern, flash a mixed random/zero image as sparse with `fastboot -S 4M`, read back over adb,
  hash matched; then restored `empty` and re-verified.
- Recovery's fastbootd (`fastboot reboot fastboot`, `is-userspace: yes`) **refuses to flash
  while locked**, so logical partitions can't be flashed individually. Build and flash the
  whole `super` image from U-Boot fastboot instead.
- Never write `bootloader`, `env`, `mmcblk0boot0/1` or `vbmeta*`. None of them needed changing.

## Recovery route without Android (FEL → fastboot), tested

1. Unplug DC (USB stays connected to the computer). Hold the **reset hole next to the USB-C
   port**, plug DC in, release after a few seconds. `lsusb`: `1f3a:efe8` (FEL). Volume-key
   combinations at power-on did not work.
2. Needs `sunxi-tools-git` (AUR; packaged 1.4.2 knows the chip ID but not the A133 SRAM
   layout, and its failed attempts leave FEL hung: re-enter FEL). udev rule for non-root access:
   `SUBSYSTEM=="usb", ATTR{idVendor}=="1f3a", ATTR{idProduct}=="efe8", TAG+="uaccess"` in
   `/etc/udev/rules.d/60-sunxi-fel.rules`.
3. `sunxi-fel version` → `soc=00001855(A133)`. Then
   `sunxi-fel writel 0x07000118 0x5f && sunxi-fel wdreset` → reboots into U-Boot fastboot
   (`1f3a:1010`). (RTC scratch register boot-mode flag; recipe from the wesbos write-up.)
4. Restore stock from there: `fastboot flash super super.img` (backup), zero the head of
   `UDISK`, reboot.

## The GSI

phh-treble v416 (AOSP 12.1, `SQ3A.220705.003.A1`, userdebug, test-keys):
`system-squeak-arm32_binder64-ab-gogapps.img.xz` from
<https://github.com/phhusson/treble_experimentations/releases/tag/v416>.
GitHub lists no digest; size 735734084 matched and `xz` integrity passed.

| File | sha256 |
|---|---|
| `…-gogapps.img.xz` | `34ff383a6ca45919fadb3d74c47225f88b193d81eeb92736cd2fd2fa3b028f8f` |
| `…-gogapps.img` (1905778688 B) | `2f7439a72d4a6cb2ef4805be2882515c9adfe11ade6b2537ebf9c26b719519a4` |
| stock `vendor.img` (from backup `super.img`) | `9b5aec36f916f6625cc756363fdc3ca563f4abae6b18f1b15c97c38f07978a48` |
| `system-touchrotate.img` (GSI + touchrotate) | `920f04ae402911c27143df295d13ae293979809998af8d8cb8d5f8a38f0118fb` |
| `super_touchrotate.raw` (superseded) | `733da7aca0016869ca09474184dbb33a8e2fb7ac30f69d71e613c82d0111cbc1` |
| `touchrotate` binary | `f3045a725f0163fac422900bca21e7add7dae8f19b5cc0bf2a5e9fd0954d9ae2` |
| `system-sensors.img` (GSI + touchrotate + sensors policy) | `20d67b230352914be1d00ac7b3197b9f22dc6fdc2872bff74c2747102b79d95f` |
| `vendor-sensors.img` (stock vendor + `sensors/gsensor.cfg`) | `f57f7eb62cfb0ad21a9c6e7e44baf2a8299de8f09394d9e5cc4a8f9c7291b08d` |
| `super_sensors.raw` (**currently flashed**) | `e147e9b6778059490bddf50c4fed8cc951f61a53626237fdb83649e47bc4ff10` |

Its `/system/etc/init/config/skip_mount.cfg` lists `/product`, so dropping the `product`
logical partition is fine. Wesbos's unit booted the vanilla v416 build; this unit boots
gogapps. Both are `ab` images and boot fine on this non-A/B device.

## Building and flashing `super`

```sh
lpunpack -p vendor super.img stock/          # stock vendor from the backup
G=system-sensors.img; V=vendor-sensors.img   # current images; see the fixes below
lpmake --device-size 2147483648 --metadata-size 65536 --metadata-slots 2 \
  --super-name super --alignment 1048576 --group sb:2139095040 \
  --partition system:readonly:$(stat -c %s $G):sb --image system=$G \
  --partition vendor:readonly:$(stat -c %s $V):sb --image vendor=$V \
  --output super.raw
# verify: lpunpack super.raw and cmp both partitions against their sources
img2simg super.raw super.simg
adb reboot bootloader                      # or FEL route
fastboot flash super super.simg            # ~640 s; ignore "skip copying super image avb footer"
fastboot flash UDISK zero16M.img           # FIRST flash only: zero /data head so the GSI formats it
fastboot reboot
# verify on device: sha256sum /dev/block/by-name/super == sha256 of super.raw
```

Re-flashing `super` later (e.g. to change the system image) does not touch `/data`; apps and
settings survive. First boot took under a minute.

## Post-flash problems and fixes

### Touchscreen rotated 90° → `touchrotate/`

Calibration (raw digitizer values at screen corners): top-left (1542, 31975), top-right
(1739, 998), bottom-right (31513, 888), bottom-left (31602, 31797), center (18348, 16296).
So raw X runs top→bottom and raw Y runs right→left: `screen_x = max − raw_y`, `screen_y = raw_x`.
Two taps are not enough to tell this from a single-axis flip; an early fix built on a Y-flip
assumption was wrong. Use four corners.

Stock corrected this with Allwinner patches to InputReader (`ro.input_flinger.primary_touch.rotation=180`
in stock `/system/etc/prop.default`, with `ro.primary_display.user_rotation=90`). AOSP has
no IDC option to rotate or flip a touchscreen independently of the display.

`touchrotate` opens the device by name (`hid-over-i2c 2575:0001`), copies its capabilities to
a uinput device named `touchrotate`, `EVIOCGRAB`s the real one, and re-emits events with
`ABS_X/ABS_MT_POSITION_X` → Y and inverted `ABS_Y/ABS_MT_POSITION_Y` → X (both axes share the
0–32767 range, so no rescaling). It is freestanding C with raw ARM EABI syscalls because no ARM
libc was available on the build machine; `touchrotate/build.sh` builds it with clang + lld.

Installed into the system image (not `/data`) with `debugfs -w` on a copy of the GSI
(64 MB free in its ext4):

| File | Mode | uid:gid | SELinux label |
|---|---|---|---|
| `/system/bin/touchrotate` | 0755 | 0:2000 | `u:object_r:phhsu_exec:s0` |
| `/system/etc/init/touchrotate.rc` | 0644 | 0:0 | `u:object_r:system_file:s0` |

The service runs as `seclabel u:r:phhsu_daemon:s0`, which phh's policy declares
`typepermissive`, and init may already transition into it (phh uses it). `e2fsck -fn` passed.

Android groups the uinput device with the grabbed real one (same vendor/product, so the same
input descriptor); the real one sends nothing. Touch was verified in landscape and portrait
(`user_rotation` 1). If that grouping ever causes trouble, give the uinput device a different
product ID.

### No on-screen keyboard

`MCE IR Keyboard/Mouse (sunxi-rc-recv)` (the IR remote receiver) is classed as
`KEYBOARD | ALPHAKEY`, so Android treats a hardware keyboard as present. Fix:
`settings put secure show_ime_with_hard_keyboard 1` (lives in `/data`, so reapply after a wipe).

### Setup wizard

- Its language had been switched to Azerbaijani (`persist.sys.locale=az-Latn-AZ`), almost
  certainly a mis-registered tap while touch was wrong. "Start" worked when tapped via
  `input tap`. Changing `persist.sys.locale` didn't change the wizard; pick English in its picker.
- The setup wizard locks rotation (`ro.setupwizard.rotation_locked=true`); orientation tests
  only work after setup.

### No sensors → SELinux rule + `sensors/`

`dumpsys sensorservice` reported "No Sensors on the device" although the vendor HAL
(`android.hardware.sensors@2.0-service`, domain `hal_sensors_default`) was running. The blocking
denial: `avc: denied { use } … scontext=u:r:hal_sensors_default:s0 tcontext=u:r:system_server:s0 tclass=fd`
(the Sensors 2.0 HAL can't use the shared-memory fd system_server passes it; the Android 10
vendor policy predates this). Other denials (`sysfs_sound` search/read, `default_prop` read,
`system_prop` set for `sys.sensors`) don't stop the sensors and were left alone.

Fix: append `sensors/sensors-sepolicy.cil` to `/system/system_ext/etc/selinux/system_ext_sepolicy.cil`
in the system image (0644, 0:0, `u:object_r:system_file:s0`). The type is re-declared there the
same way phh's own policy re-declares vendor types (init compiles with `secilc -m`, which allows
duplicate declarations). The vendor ships no precompiled policy matching this GSI, so init always
compiles at boot and picks up the change.

Validated before flashing, on the device:
- `/system/bin/secilc` with init's arguments reproduced the live policy byte-for-byte in size
  (607738), and the modified policy compiled too:
  ```sh
  secilc /system/etc/selinux/plat_sepolicy.cil -m -M true -G -N -c 30 \
    /system/etc/selinux/mapping/29.0.cil /system/etc/selinux/mapping/29.0.compat.cil \
    <system_ext_sepolicy.cil> /system/system_ext/etc/selinux/mapping/29.0.compat.cil \
    /vendor/etc/selinux/plat_pub_versioned.cil /vendor/etc/selinux/vendor_sepolicy.cil \
    -o out.policy -f /dev/null
  ```
- `load_policy out.policy`, `setenforce 1`, restart the HAL and framework → both sensors
  registered (`Mi3da 3-axis Accelerometer`, `pt3r850 light sensor`).

Auto-rotate then turned the screen upside down in every orientation: the accelerometer is 180°
off from the display. The Allwinner HAL reads axis directions from `/vendor/etc/gsensor.cfg`,
which lists `mir3da` **twice** with opposite settings. `sensors/gsensor.cfg` flips
`gsensor_direct_x` and `gsensor_direct_y` in both entries (a 180° correction whichever one the
HAL uses). Tested first by bind-mounting it over the vendor file and restarting the HAL; then
written into the vendor image (0644, 0:0, `u:object_r:vendor_configs_file:s0`). The mir3da
driver itself exposes no orientation control in sysfs.

The light sensor registers too, but adaptive brightness didn't respond to changing light when
the owner tried it, so brightness is manual (`screen_brightness_mode 0`). Not investigated:
`dumpsys display` showed `mAmbientLuxValid=false` with the vendor's auto-brightness curve loaded.

Auto-rotate is on (`accelerometer_rotation 1`). Before this fix the display once switched to
portrait by itself (`user_rotation` became 3 with auto-rotate off) after the screensaver ran;
the cause was not found.

### Microphone: no signal

Android lists `AUDIO_DEVICE_IN_BUILTIN_MIC` ("Built-In Mic", address `bottom`), and the codec
(`sun50iw10-codec`, card 0) has one capture PCM. Gboard voice typing opens an input stream
without errors (HAL routes to `IN_AMIC`, path `media-main-mic`, which only sets
`ADCL Input MIC1 Boost Switch`=1), but no words are recognized.

Raw capture bypassing Android, while the owner talked continuously:
`tinycap … -D 0 -d 0 -c 2 -r 48000 -b 16 -T 15` with both MIC1 and MIC2 boost on,
`MIC1/MIC2 gain volume` 31 (max), `ADC volume` 160. Both channels stayed at the noise floor
(RMS ≈ 2–3 and ≈ 1 of 32767, peaks < 45). Recording path, HAL, kernel and mixer values are the
stock vendor's, so a software cause is unlikely.

Possible cause: during the hunt for the reset button the owner pushed a paper clip firmly into
the hole that turned out to be the microphone port (it felt like hard plastic). The mic may
have been damaged then, or it may never have worked or been fitted on this calendar device;
not tested on stock firmware. The owner doesn't need a mic, so it was left as is.

### Wallpapers disabled — and a warning

The stock vendor overlay `/vendor/overlay/framework-res__auto_generated_rro_vendor.apk` sets
`config_enableWallpaperService=false` (also `config_supportsSplitScreenMultiWindow=false`,
`config_showNavigationBar=false`, brightness curves, power profile, LMK tuning; full list in
`vendor-overlay-resources.txt`, taken from `idmap2 dump`).

**Do not set `persist.sys.phh.no_vendor_overlay=true`.** We tried it: system_server crashed
during boot, and after reverting the property LockSettingsService crash-looped with
`IllegalStateException: Failed to decrypt blob` caused by `UserNotAuthenticatedException` in
`SyntheticPasswordCrypto.decryptBlob` (from `tryDeriveAuthTokenForUnsecuredPrimaryUser`). The
exact mechanism is unknown. Recovery (root adb works on this userdebug GSI: `adb root`):

```sh
adb shell 'cd /data && tar -cf - system_de/0/spblob system/locksettings.db*' > locksettings.tar
adb shell 'stop; rm -rf /data/system_de/0/spblob /data/system/locksettings.db*; start'
```

That resets the screen lock only; `/data` is unencrypted, so nothing else is lost. The
crash-time copy is in the backups as `locksettings-backup-1925/`.

Not done: re-enabling wallpapers safely would mean a product-partition RRO (product overlays
take precedence over vendor ones) setting only `config_enableWallpaperService=true`. That needs
`aapt2` to build and a reflash of `super`. The owner decided wallpapers weren't needed.

### Settings opened on a sub-page with a black left half

Android 12L's two-pane Settings (activity embedding) put the homepage in the left half
(bounds 0–960) and a sub-page in the right half; the left pane never rendered (solid black),
and Back from the sub-page closed Settings, so the main menu was unreachable. Fix (as root,
persists across reboots; `/data`): `setprop persist.sys.fflag.override.settings_support_large_screen false`
then `am force-stop com.android.settings`. Settings now opens full-screen on its main list.

### Photo-frame screensaver

The tablet is mainly a photo frame. Setup (all in `/data`, reapply after a wipe):

- Photos arrive wirelessly via **LocalSend** (`org.localsend.localsend_app`, Play Store): open it
  on the tablet, send from a phone on the same Wi-Fi. It saves to `Pictures/`, which MediaStore
  indexes as the `Pictures` album.
- Screensaver: AOSP PhotoTable package (`/system/product/app/PhotoTable`), **Photo Frame**
  component (`com.android.dreams.phototable/.FlipperDream`), one photo at a time. Any touch
  exits it. The other component, Photo Table (`.PhotoTableDream`), is interactive (drag/fling
  photos) but scatters several at once; the owner preferred one at a time.
- PhotoTable is never prompted for storage access and showed "No photos on the device" until
  `pm grant com.android.dreams.phototable android.permission.READ_EXTERNAL_STORAGE`.
- Albums are chosen per component in its settings activity (`.FlipperDreamSettings` /
  `.PhotoTableDreamSettings`): **Pictures** is ticked for both.
- `settings put secure screensaver_components com.android.dreams.phototable/com.android.dreams.phototable.FlipperDream`,
  `screensaver_enabled 1`, `screensaver_activate_on_sleep 1` (start while powered; the tablet is
  always on DC). Screen timeout is 60 s. The stock value pointed at
  `com.android.deskclock/...Screensaver`, which doesn't exist on the GSI (its clock is
  `com.google.android.deskclock`), so the screen simply turned off.
- Start it manually for testing: `am start -n com.android.systemui/.Somnambulator`.

### Removed apps

- YouTube: `pm uninstall --user 0 com.google.android.youtube` (the owner doesn't want it; also
  frees ~70 MB of RAM). Restore with `cmd package install-existing com.google.android.youtube`.
  Removal lives in `/data`, so it returns after a wipe.

### Play Protect

The build uses public test keys, so the device is uncertified. If the Play Store complains,
register the GSF ID at google.com/android/uncertified.

## Backup archive

| File | sha256 |
|---|---|
| `dragontouch-tm21-backup-2026-12-03.zip` | `6aa120cc9181a6ec8e07b77956c0283ef59c719bcdace60b383647cb6f604f3d` (1083764450 bytes, 577 entries) |

Contents: `dragontouch-tm21-backup/` (partition dumps, `device.sha256`, `getprop.txt`,
`cmdline.txt`, `lpdump.txt`, `fstab.txt`, `userdata/`, `locksettings-backup-1925/`).
Stored in the owner's personal cloud storage. It contains personal photos and device-unique
data; never commit it to this repo.
