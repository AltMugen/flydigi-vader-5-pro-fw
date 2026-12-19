# Flashing

**Flashing is at your own risk.** The only way to install or replace an image
is the update over USB that the running image itself provides. The boot ROM
starts the first slot that carries a valid marker and has no fallback. An
image that starts but cannot run its USB update can only be replaced with a
Telink programmer.

This repository builds the images. It does not contain a program that writes
them.

## What an update does

The flash holds two 64 KiB slots. An update writes the new image into the slot
that is not running, checks the CRC of the whole image, erases the marker of
the old slot and restarts. The first 16 bytes of the new image, which include
its marker, are written last, so an interrupted transfer leaves the old image
in charge.

Pairing and settings live above the second slot and survive an update. The
[flash layout](architecture.md#flash) has the addresses.

[Protocol notes](protocol.md#firmware-update) describe the vendor reports, the
block format and the status codes an updater has to handle.

## Which image goes where

| Image | Chip | Connect |
| --- | --- | --- |
| `out/controller/F5-RF-dev.bin` | Radio processor inside the controller | The controller with a data cable |
| `out/dongle/F5-Dongle-dev.bin` | USB receiver | The receiver |

Each chip accepts whatever passes the checks below. Nothing stops the
controller's image from being written to the receiver or the reverse, so the
updater has to tell them apart.

Both images report the factory version numbers, 1.0.4.8 and 0.4.8.5. Tell a
build from the factory one by the image CRC: the build prints it, and vendor
command 1 returns it from the running device.

## What the device checks

- The CRC-16 of every block.
- That block indexes arrive in order.
- That the image fits in the slot without reaching the stored pairing and
  settings.
- The marker `KNLT` and the length in the header.
- The CRC-32 of the whole image after the last block.
- That the session ends within 120 seconds.

It does not check who built the image or for which of the two chips.

## Before writing

- Run `make -j4 check-both` on the build you are about to write.
- Close Steam, games, Flydigi's own software and browser tabs that use the
  controller.
- Keep power and the cable steady until the device has restarted.

## Recovery

A slot whose marker is intact still boots, so a transfer that fails before the
end changes nothing.

An image that passes every check and then does not work has no way back over
USB. The remaining route is Telink's single-wire programmer on the chip's SWS
pin. The startup code is built with `DP_THROUGH_SWIRE_DIS=0`, which leaves
programming through USB D+ enabled, but that has not been tried on these
devices.

Nothing here has been tested for a failed update on hardware. See
[what the tests cannot cover](testing.md#what-the-tests-do-not-cover).
