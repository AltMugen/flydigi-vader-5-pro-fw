# Stock stick option selectors in the custom Main

The original 7.1.5.4 Main and SS4 use read command `03` and option-write
command `13`, selectors 5 (stick debounce), 6 (auto-center) and 7 (stick
rebound). These commands were removed in 7.2.2.8. The original binary
oracle and archived SS4 SDK evidence are documented in the separate upstream
branch. We restore the commands, not the old algorithms or a duplicate state.

Main's full 32-byte, checksum-validated transport sends `5a a5 03 02` with
zero payload for the status query. Answer byte 5 is capability `70`, byte 6
is the effective live state (`10` debounce, `20` auto-center, `40` rebound),
and byte 9 is sleep minutes. A native write `5a a5 13 04 <selector> <0|1>`
receives `5a a5 13 01 00 <0|1>` on acceptance, checksum in byte 31 as usual.
Other selectors, malformed payloads and checksum errors are not accepted.
If a filter write is already pending or settings have not loaded,
`13` replies with `REPLY_UNAVAILABLE` instead of queuing another write.

Selectors 5/7 call the same boolean setters as the old GPA6 kind 13/14
DBCF/RBCF uploads. The keys, expected CRC, queue status, generation, factory
reset behavior and effective values are shared. There is no migration or
second state. The settings task writes and verifies the record first; the
standard status query reports the actual effect only after persistence. ACK
alone is not a durability guarantee. The old private records remain valid
for backward compatibility and give their existing pending/failure status.
Selector 6 updates the same existing global auto-center option as `a0 19`.
The 7.2.2.8 debounce and rebound algorithms themselves are unchanged.

The native checksum-framed 7.2.2.8 Telink transport forwards ordinary generic
host commands; no radio-specific protocol change is required for this frame
format. The controller radio suppresses repeated identical generic requests
for 900 ticks; a host must allow the cache to expire or interleave existing
read-only GET_CONTROL/GET_INFO requests before a repeated 03 query. Physical
cable/dongle readback and reboot persistence remain to be
verified. Do not equate this with automatic SS4/SS5 UI support: SS4 has its own
outer HID framing and SS5 has no built-in toggles for these options.
