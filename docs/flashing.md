# Flashing

**Flashing is at your own risk.** The only way to install or replace an image
over USB is the update that the running image itself provides. An image that
starts but cannot run its USB update can only be replaced with a programmer:
a debug probe for Main, a Telink programmer for the other two.

This repository builds the images. The program that writes them is
[flydigi-vader-5-pro-flasher](https://github.com/savely-krasovsky/flydigi-vader-5-pro-flasher).
Its README has the setup for each operating system and says what has been tried
on real devices with it.

## Which image goes where

| Release file | Build output | Chip | Flasher target | Connect |
| --- | --- | --- | --- | --- |
| `F5-Main.bin` | `out/main/main.bin` | Main processor of the controller | `main` | The controller with a data cable |
| `F5-RF.bin` | `out/controller/F5-RF-dev.bin` | Radio processor of the controller | `rf` | The controller with a data cable |
| `F5-Dongle.bin` | `out/dongle/F5-Dongle-dev.bin` | USB receiver | `dongle` | The receiver, with the controller awake and paired |

The devices do not check this. Each Telink chip accepts whatever passes the
checks below, the other one's image included, so the updater has to tell them
apart.

## Writing an image

1. Download the images and `SHA256SUMS` from the
   [latest release](https://github.com/savely-krasovsky/flydigi-vader-5-pro-fw/releases/latest)
   and check them with `sha256sum -c --ignore-missing SHA256SUMS`. For an image
   you built yourself, run `make -j4 check-all` on that build instead.
2. Close Steam, games, Flydigi's own software and browser tabs that use the
   controller.
3. Look at the image and the device without writing anything:

   ```sh
   ./flydigi-vader-5-pro-flasher verify main F5-Main.bin
   ./flydigi-vader-5-pro-flasher flash --dry-run main F5-Main.bin
   ```

4. Run the last command without `--dry-run`. Keep power and the cable steady
   until the device has restarted.

When you update both processors of the controller, start with `rf`.

All three images report the factory version numbers. Tell a Telink build from
the factory one by the image CRC: the build prints it, and vendor command 1
returns it from the running device. Main reports no CRC.

## Factory images

Flydigi's server has the versions this firmware is based on. To go back to one,
write it the same way.

| Image | Version | Bytes | SHA-256 |
| --- | --- | --- | --- |
| [Main](https://api-web.cdn.flydigi.com/devicefirmwares/2026/12/02/OTA_F5_MH2113_Refactor_V7228_1130.bin) | 7.2.2.8 | 218,504 | `16f5c6e953fa14758bc337e9f61c5ecad75dd7a01918b7a72a66763d82a542db` |
| [Controller radio](https://api-web.cdn.flydigi.com/devicefirmwares/2026/12/02/OTA_F5_8208_V1048_1130.bin) | 1.0.4.8 | 27,380 | `b8dae900e58b69fc6b0329bba89041042520d7aaf27860d44ca42e08a14d3eec` |
| [USB receiver](https://api-web.cdn.flydigi.com/devicefirmwares/2026/12/02/OTA_F5_Dongle_V0485_1130.bin) | 0.4.8.5 | 27,028 | `3116de578957f4745b794a75a412ab9ef6d098e3da4d639889bedc4e9edd2519` |

Keep a copy before you write anything. The files are Flydigi's: this project
does not distribute them and cannot say how long they stay on that server.

## What an update does

### Main

The running firmware contains a USB loader and shows it when the host asks for
the update mode. The loader writes the new image into a spare flash slot, so
the running firmware stays whole. Last, the host stores an activation record
with the CRC and the length of the image. At the next start the boot code,
which an update never touches, finds the record and installs the spare slot
over the application.

Settings, profiles and calibration live at the end of the flash, outside both
slots.

### Controller radio and receiver

The flash holds two 64 KiB slots. An update writes the new image into the slot
that is not running, checks the CRC of the whole image, erases the marker of
the old slot and restarts. The first 16 bytes of the new image, which include
its marker, are written last, so an interrupted transfer leaves the old image
in charge.

Pairing and settings live above the second slot and survive an update.

The [flash layouts](architecture.md#flash) have the addresses, and the
[protocol notes](protocol.md#firmware-update) the reports, the block format and
the status codes an updater has to handle.

## What the device checks

Main checks that every write stays inside the spare slot. It does not look at
what the image contains and does not report a failed write, so the updater has
to read the slot back before it activates the image.

The Telink chips check:

- The CRC-16 of every block.
- That block indexes arrive in order.
- That the image fits in the slot without reaching the stored pairing and
  settings.
- The marker `KNLT` and the length in the header.
- The CRC-32 of the whole image after the last block.
- That the session ends within 120 seconds.

None of them checks who built the image or which chip it is for.

## Recovery

A transfer that fails before the end changes nothing. On a Telink chip the slot
whose marker is intact still boots, and Main stays as it is until an activation
record names a complete image.

An image that passes every check and then does not work has no way back over
USB:

- **Main** needs a debug probe on the processor. No update file contains the
  boot code, so save it and the settings with the flasher's `dump` command while
  the controller still works.
- **The Telink chips** need Telink's single-wire programmer on the SWS pin. The
  startup code is built with `DP_THROUGH_SWIRE_DIS=0`, which leaves programming
  through USB D+ enabled, but that has not been tried on these devices.

Neither recovery has been tried, and nothing here has been tested for a failed
update on hardware. See
[what the tests cannot cover](testing.md#what-the-tests-do-not-cover).
