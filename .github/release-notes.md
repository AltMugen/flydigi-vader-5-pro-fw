| File | Goes to | Flasher target |
| --- | --- | --- |
| `F5-Main.bin` | Main processor of the controller | `main` |
| `F5-RF.bin` | Radio processor of the controller | `rf` |
| `F5-Dongle.bin` | USB receiver | `dongle` |

Write them with [flydigi-vader-5-pro-flasher](https://github.com/savely-krasovsky/flydigi-vader-5-pro-flasher).
**Flashing is at your own risk**: read
[Flashing](https://github.com/savely-krasovsky/flydigi-vader-5-pro-fw/blob/master/docs/flashing.md)
first. It also says how to return to the factory firmware.

`SHA256SUMS` holds the checksums of the images. They still report the factory
version numbers.
