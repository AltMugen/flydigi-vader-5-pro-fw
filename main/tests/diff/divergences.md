# Divergences from the factory image

Every case in which this image answers differently from the factory one on
purpose. A differential test that fails is either a regression, which is
fixed in the code, or one of these, recorded in the commit that makes the
change. The tests are not changed to fit the new image.

The harness reads this file. A case listed here passes when both images still
give exactly the recorded answers, and fails when either answer changes. An
entry is a level-3 heading followed by these lines, copied from the output of
the failing test:

```
### DV-<n>: <what differs, in a few words>

- Case: `<the case after DIVERGENCE>`
- Reference: `<the reference line>`
- Image: `<the image line>`
- Commit: `<short hash of the commit that changes the behaviour>`
- Why: <what was wrong in the factory image, and why the new answer is right>
```

An entry for a family of cases has `Cases` in place of `Case`. Its three
lines are regular expressions that the whole text must match, and `{name}` in
an answer stands for what the group `(?P<name>...)` of `Cases` matched, taken
literally. An entry for a single case wins over a family that also matches it:

```
### DV-<n>: <what differs, in a few words>

- Cases: `<regular expression over the case>`
- Reference: `<regular expression over the reference line>`
- Image: `<regular expression over the image line>`
- Commit: `<short hash of the commit that changes the behaviour>`
- Why: <what was wrong in the factory image, and why the new answer is right>
```

## Entries

None yet.

### DV-1: a short RADIO_CMD_VERSION is traced and turned down

- Cases: `command:dry=(True|False),slot=\d:00/(?P<size>[012])/[0-9a-f]*`
- Reference: `\(None \(\) None \(\) \(\)\)`
- Image: `\(None \(\(trace 0x00 ERR plen%u {size}\)\) None \(\) \(\)\)`
- Commit: `8899314`
- Why: The factory image reads the three bytes of the report whatever the size, so a short one takes its kind and version from the bytes after the payload (Д2). This image turns a report shorter than three bytes down and traces its size, as RADIO_CMD_TRIGGER_TYPE does. Nothing reads the version, so the trace line is all that differs.

### DV-2: an empty RADIO_CMD_LINK_FLAGS is traced and turned down

- Cases: `command:dry=(True|False),slot=\d:04/0/[0-9a-f]*`
- Reference: `\(None \(\) None \(\) \(\)\)`
- Image: `\(None \(\(trace 0x04 ERR plen%u 0\)\) None \(\) \(\)\)`
- Commit: `8899314`
- Why: The factory image counts an empty payload and, on the 50th, takes the byte after it as the flags (Д2). This image traces it and neither counts nor reads it.

### DV-3: runs of RADIO_CMD_LINK_FLAGS with empty payloads

- Cases: `flags:(?=.*/0).*`
- Reference: `\((\(\d+ None \(\(status_flags [01]\)\)\) ?)*\)`
- Image: `\((\(\d+ None \(\((trace 0x04 ERR plen%u 0|status_flags [01])\)\)\) ?)*\)`
- Commit: `8899314`
- Why: As DV-2, over a run: in this image an empty payload is traced and does not count towards the 50th, so the flags are looked at later in the run and never taken from the byte after an empty payload. The rule takes runs with at least one empty payload, and answers made only of these traces and status flags.

### DV-4: a new trigger program starts with the trigger let go

- Case: `latch:load(0,b'\x00d2\x00\x00@@@\x01\x06');latch(0,[200]);load(0,b'\x00\xc8\x96\x00\x00@@@\x01\x06');latch(0,[150,120,0,199,200,160,100])`
- Reference: `(ff ff000000ffff00)`
- Image: `(ff 00000000ffff00)`
- Commit: `fbc588a`
- Why: The factory image keeps a trigger held across a new program, so a trigger pressed under the old one reads 255 under the new one until it goes below the new release point, even above it and below the new press point (Д3). This image lets go when a program is loaded: the trigger reads 0 until it reaches the new press point.

### DV-5: imu_init() is true when the motion sensor configures

- Cases: `imu_init:6a:(None|0):[0-9a-f=,]*`
- Reference: `\(0 \((\((write|read|delay)( \d+)+\) ?)+\)\)`
- Image: `\(1 \((\((write|read|delay)( \d+)+\) ?)+\)\)`
- Commit: `2264a76`
- Why: The factory image answers imu_configure() == 0, the opposite of whether the sensor configured (Д1); start-up ignores the answer. This image answers whether it configured, and with a sensor that did not, motion_update() is never true, so the motion data are not valid. The register traffic is the same. The rule takes the sensor that identifies and powers down, the only one that configures.

### DV-6: imu_init() is false when the motion sensor does not configure

- Cases: `imu_init:(?!6a:(None|0):)[0-9a-f]{2}:\w+:[0-9a-f=,]*`
- Reference: `\(1 \((\((write|read|delay)( \d+)+\) ?)+\)\)`
- Image: `\(0 \((\((write|read|delay)( \d+)+\) ?)+\)\)`
- Commit: `2264a76`
- Why: As DV-5, for a sensor that is missing, has another identity or does not power down.

### DV-7: a version 5 to 9 layer past the limits of an expanded layer is refused

- Cases: `load:v[5-9] (?:[67] bindings|(?:33|40) activators|(?:17|20) macros|rich [1-4], .* \((?:bindings|activators|macros)\))`
- Reference: `\(0 [0-9a-f]{8}\)`
- Image: `\(5 (?:49827b0d|2954067c)\)`
- Commit: `4930728`
- Why: An activator with more than five bindings, a layer with more than 32 activators or more than 16 macros: the factory loader loads the blob anyway and reads past what it expanded. It keeps five bindings and then marks the events of all of them, taking the ones past the five from the activators after it; it expands 32 activators and reads the macros and the zones from where the 33rd starts; it expands 16 macros and reads the zones from inside the 17th. What it then runs depends on bytes read as something they are not, and with more bindings than the five it holds the engine walks into the next activator. This image refuses such a blob whole, as version 10 does in both images, and keeps the mapping it had.

### DV-8: from flash, a version 5 to 9 layer past the limits of an expanded layer gives way to the default mapping

- Cases: `flash:v[5-9] (?:6 bindings|33 activators|17 macros)`
- Reference: `\(0 \(32 5aa5a3010005[0-9a-f]{54}\) \(\) [0-9a-f]{8} \(\)\)`
- Image: `\(0 \(32 5aa5a301000500b6003eb06aaa0{36}6121\) \(mbx Mp RlFail load\) c35880cd \(\)\)`
- Commit: `401b6fa`
- Why: As DV-7, for a record the cache finds in flash at boot: the factory image runs it with what it misreads. This image's engine would refuse it and leave the controller without a mapping, so the cache traces the failed load and takes the default mapping, which is also what the host reads. The record in flash stays.

### DV-9: from the host, a version 5 to 9 layer past the limits of an expanded layer is refused

- Cases: `upload:v[5-9] (?:6 bindings|33 activators|17 macros)`
- Reference: `\(\(\(32 5aa5a40000[0-9a-f]{56}\) [0-9a-f]{8} \(32 5aa5a40200[0-9a-f]{56}\)\) \(32 5aa5a30100[0-9a-f]{56}\) \(mbx U A4full r%u len=%u\) [0-9a-f]{8} \(set dev_map_0 \d+ [0-9a-f]{8}\)\)`
- Image: `\(\(\(32 5aa5a40000[0-9a-f]{56}\) [0-9a-f]{8} \(32 5aa5a40204[0-9a-f]{56}\)\) \(32 5aa5a301000500b6003eb06aaa0{36}6121\) \(mbx U A4full r%u len=%u\) 2954067c \(\)\)`
- Commit: `pending`
- Why: As DV-7, for a record the host sends with PROFILE_WRITE. The factory image answers OK, writes it to flash and runs it with what it misreads. This image asks its engine first and answers that the record is refused. The cache, the flash and the mapping in use stay as they were. The engine runs from the cache, so a record it refuses must not get there.

### DV-10: a version 5 to 9 macro of more than 32 steps leaves the mapping as it was

- Cases: `load:v[5-9] (?:(?:33|40) steps|rich [1-4], .* \(steps\))`
- Reference: `\(5 [0-9a-f]{8}\)`
- Image: `\(5 (?:49827b0d|2954067c)\)`
- Commit: `4930728`
- Why: Both images refuse the blob. The factory loader has by then replaced the live configuration and expanded the activators of the layer, and the engine runs with that half-loaded mapping afterwards. This image checks the whole blob before it changes anything and keeps the mapping it had.

### DV-11: from flash, a version 5 to 9 macro of more than 32 steps gives way to the default mapping

- Cases: `flash:v[5-9] 33 steps`
- Reference: `\(0 \(32 5aa5a3010005[0-9a-f]{54}\) \(mbx Mp RlFail load\) [0-9a-f]{8} \(\)\)`
- Image: `\(0 \(32 5aa5a301000500b6003eb06aaa0{36}6121\) \(mbx Mp RlFail load\) c35880cd \(\)\)`
- Commit: `401b6fa`
- Why: As DV-10, for a record the cache finds in flash at boot: the factory engine runs the half-loaded mapping, this image the default one, as in DV-8.

### DV-12: from the host, a version 5 to 9 macro of more than 32 steps is refused

- Cases: `upload:v[5-9] 33 steps`
- Reference: `\(\(\(32 5aa5a40000[0-9a-f]{56}\) [0-9a-f]{8} \(32 5aa5a40200[0-9a-f]{56}\)\) \(32 5aa5a30100[0-9a-f]{56}\) \(mbx U A4full r%u len=%u mbx Mp RlFail load\) [0-9a-f]{8} \(set dev_map_0 \d+ [0-9a-f]{8}\)\)`
- Image: `\(\(\(32 5aa5a40000[0-9a-f]{56}\) [0-9a-f]{8} \(32 5aa5a40204[0-9a-f]{56}\)\) \(32 5aa5a301000500b6003eb06aaa0{36}6121\) \(mbx U A4full r%u len=%u\) 2954067c \(\)\)`
- Commit: `pending`
- Why: As DV-10, for a record the host sends with PROFILE_WRITE. The factory image answers OK, writes it to flash and runs the half-loaded mapping. This image answers that the record is refused, as in DV-9.

### DV-13: high version bytes do not drop the zones of one layer

- Cases: `load:v0x[0-9a-f]*0[56] rich 1 as v10`
- Reference: `\(0 2c8f74da\)`
- Image: `\(0 318753d4\)`
- Commit: `eb934dc`
- Why: A blob whose version byte is 5 or 6 with a byte above it set, laid out as version 10. check_config() reads the low byte and accepts it, and both loaders measure the layers by all four bytes, as version 10. The factory loader then expands the layer with has_zones(uint8_t), which sees only the low byte, and leaves out the zones it has just measured. This image asks the same four bytes both times and reads them. Only engine_load() sees such a blob: convert_mapping() refuses a record with these bytes set in both images, so neither flash nor the host can load one.

### DV-14: high version bytes do not drop the zones of two layers

- Cases: `load:v0x[0-9a-f]*0[56] rich 2 as v10`
- Reference: `\(0 0e5be79c\)`
- Image: `\(0 1353c092\)`
- Commit: `eb934dc`
- Why: As DV-13, with two layers.

### DV-15: an erase that ends with the slot leaves the page after it

- Cases: `usb-erase:at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8}; erase [0-9a-f]{8} pages (?P<first>080[4-7][0-9a-f]000)-08080000; position [0-9a-f]{8}`
- Reference: `\(\(ok\) \(ok \(erase {first} 08080000\)\) \(04{offset}00000000\)\)`
- Image: `\(\(ok\) \(ok \(erase {first} 0807f000\)\) \(04{offset}00000000\)\)`
- Commit: `28f9ed5`
- Why: The erase takes the page after the last byte along, and the factory loader does so at the end of the slot too, where that page is not part of the slot. This image stops at the last page of the slot.

### DV-16: an erase of nothing at the end of the slot erases nothing

- Cases: `usb-erase:at 00000400=08080000; erase 00000000 pages 08080000-08080000; position 00000400`
- Reference: `\(\(ok\) \(ok \(erase 08080000 08080000\)\) \(040000040000000000\)\)`
- Image: `\(\(ok\) \(ok\) \(040000040000000000\)\)`
- Commit: `28f9ed5`
- Why: As DV-15, with no page of the slot left to erase.

### DV-17: an erase that leaves the slot is refused

- Cases: `usb-erase:at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8}; erase [0-9a-f]{8} outside pages (?P<first>[0-9a-f]{8})-(?P<last>080[0-9a-f]{2}000); position [0-9a-f]{8}`
- Reference: `\(\(ok\) \(ok \(erase {first} {last}\)\) \(04{offset}00000000\)\)`
- Image: `\(\(ok\) \(ok\) \(04{offset}00000000\)\)`
- Commit: `28f9ed5`
- Why: The factory loader adds the offset and the size to the start of the slot as they come and erases what that gives: the settings above the slot, or, with an offset that wraps around, the running application, the boot code or the activation records. This image erases nothing unless the whole range is in the slot.

### DV-18: an erase past the end of the flash is refused

- Cases: `usb-erase:at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8}; erase [0-9a-f]{8} outside pages (?P<first>[0-9a-f]{8})-(?!080)[0-9a-f]{5}000; position [0-9a-f]{8}`
- Reference: `\(\(ok\) \(ok \(erase {first} 080ff000\) \(erase failed 08100000\)\) \(04{offset}00000000\)\)`
- Image: `\(\(ok\) \(ok\) \(04{offset}00000000\)\)`
- Commit: `28f9ed5`
- Why: As DV-17, up to the first page that is not flash, where the emulated erase fails.

### DV-19: a chunk that leaves the slot is refused

- Cases: `usb-write:at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8}; write \d+ outside at (?P<to>[0-9a-f]{7}[02468ace]) (?P<data>[0-9a-f]+); position (?P<next>[0-9a-f]{8})`
- Reference: `\(\(ok\) \(ok \(write {to} {data}\)\) \(02{next}00000000\)\)`
- Image: `\(\(ok\) \(ok\) \(02{offset}00000000\)\)`
- Commit: `28f9ed5`
- Why: The factory loader programs a chunk wherever the offset points. This image programs nothing unless the whole chunk is in the slot, and keeps the offset.

### DV-20: a chunk over the running application is refused

- Cases: `usb-write:at (?P<offset>0050fcff)=08005000; write \d+ outside at 08005000 (?P<first>[0-9a-f]{4})[0-9a-f]*; position [0-9a-f]{8}`
- Reference: `\(\(ok\) \(ok \(write failed 08005000 {first}\)\) \(02{offset}00000000\)\)`
- Image: `\(\(ok\) \(ok\) \(02{offset}00000000\)\)`
- Commit: `28f9ed5`
- Why: As DV-19, where the flash is not erased: the factory loader tries, and the first halfword fails.

### DV-21: a chunk that leaves the slot at an odd address is refused

- Cases: `usb-write:at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8}; write \d+ outside at (?P<to>[0-9a-f]{7}[13579bdf]) [0-9a-f]+; position [0-9a-f]{8}`
- Reference: `\(\(ok\) \(stopped, bus error \(bus error {to}\)\)\)`
- Image: `\(\(ok\) \(ok\) \(02{offset}00000000\)\)`
- Commit: `28f9ed5`
- Why: As DV-19; the factory loader stops at the first halfword, as it does at an odd offset inside the slot. This image refuses that too, see DV-57.

### DV-22: a chunk of more than 60 bytes is refused

- Cases: `usb-chunk:at 00000000=08040000 and fill; write \d+ at 08040000 (?P<data>[0-9a-f]+); position (?P<next>[0-9a-f]{8})`
- Reference: `\(\(ok\) \(ok \(write 08040000 {data}\)\) \(02{next}00000000\)\)`
- Image: `\(\(ok\) \(ok\) \(020000000000000000\)\)`
- Commit: `28f9ed5`
- Why: A report carries 60 bytes of the image. The factory loader programs as many as the size says and takes the rest from what its report buffer holds after them. This image refuses such a size and keeps the offset.

### DV-23: a chunk longer than the report buffer is refused

- Cases: `usb-chunk:at 00000000=08040000 and fill; write \d+ at 08040000 past the buffer; position (?P<next>[0-9a-f]{8})`
- Reference: `\(\(ok\) \(ok \(write 08040000 (?:[0-9a-f]{252}|[0-9a-f]{64} \d+ [0-9a-f]{8})\)\) \(02{next}00000000\)\)`
- Image: `\(\(ok\) \(ok\) \(020000000000000000\)\)`
- Commit: `28f9ed5`
- Why: As DV-22, up to 64 KiB: the factory loader goes on into the SRAM after the buffer. What it finds there belongs to that image, so the rule leaves the data open.

### DV-24: a read that leaves the slot answers with a count of zero

- Cases: `usb-read:at (?P<low>[0-9a-f]{4})(?P<high>[0-9a-f]{4})=[0-9a-f]{8}; read outside [0-9a-f]{8} (?P<holds>[0-9a-f]{120}); position (?P<next>[0-9a-f]{8})`
- Reference: `\(\(ok\) \(013c00{holds}\) \(01{next}00000000\)\)`
- Image: `\(\(ok\) \(010000{high}0{116}\) \(01{low}{high}00000000\)\)`
- Commit: `28f9ed5`
- Why: The factory loader reads out 60 bytes of any address, SRAM included. This image answers with a count of zero, leaves the rest of the report buffer as the host filled it, and keeps the offset.

### DV-25: a read where nothing is mapped answers with a count of zero

- Cases: `usb-read:at (?P<low>[0-9a-f]{4})(?P<high>[0-9a-f]{4})=[0-9a-f]{8}; read outside [0-9a-f]{8}; position [0-9a-f]{8}`
- Reference: `\(\(ok\) \(stopped, Invalid memory read \(UC_ERR_READ_UNMAPPED\)\)\)`
- Image: `\(\(ok\) \(010000{high}0{116}\) \(01{low}{high}00000000\)\)`
- Commit: `28f9ed5`
- Why: As DV-24; the factory loader runs into a bus error.

### DV-26: a refused report does not set the offset

- Cases: `usb-(?:short|long|unknown):at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8} and fill; set \d+ length \d+: offset (?P<acts>[0-9a-f]{16}); position [0-9a-f]{8}`
- Reference: `\(\(ok\) \(ok\) \(01{acts}\)\)`
- Image: `\(\(ok\) \(stall after 0\) \(01{offset}00000000\)\)`
- Commit: `20859a4`
- Why: The factory loader takes a SET_REPORT of any length but 0xffff, for any ID, and acts on what its buffer holds then: bytes of the report before in place of those that a short one lacks, the last packet of a long one, and whatever report the first byte names. This image stalls a report that it does not have, one that is shorter than its descriptor says and one longer than the buffer.

### DV-27: a refused report does not write a chunk

- Cases: `usb-(?:short|long|unknown):at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8} and fill; set \d+ length \d+: write [1-9]\d* at (?P<to>[0-9a-f]{8}) (?P<data>[0-9a-f]+); position (?P<next>[0-9a-f]{8})`
- Reference: `\(\(ok\) \(ok \(write {to} {data}\)\) \(02{next}00000000\)\)`
- Image: `\(\(ok\) \(stall after 0\) \(01{offset}00000000\)\)`
- Commit: `20859a4`
- Why: As DV-26.

### DV-28: a refused report does not write an empty chunk

- Cases: `usb-(?:short|long|unknown):at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8} and fill; set \d+ length \d+: write 0 at [0-9a-f]{8} ; position (?P=offset)`
- Reference: `\(\(ok\) \(ok\) \(02{offset}00000000\)\)`
- Image: `\(\(ok\) \(stall after 0\) \(01{offset}00000000\)\)`
- Commit: `20859a4`
- Why: As DV-26.

### DV-29: a refused report does not write the activation record

- Cases: `usb-(?:short|long|unknown):at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8} and fill; set \d+ length \d+: record (?P<data>[0-9a-f]{24}); position (?P=offset)`
- Reference: `\(\(ok\) \(ok \(erase 08004000 08004000\) \(write 08004000 {data}\)\) \(03{offset}00000000\)\)`
- Image: `\(\(ok\) \(stall after 0\) \(01{offset}00000000\)\)`
- Commit: `20859a4`
- Why: As DV-26.

### DV-30: a refused report does not erase

- Cases: `usb-(?:short|long|unknown):at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8} and fill; set \d+ length \d+: erase [0-9a-f]{8} pages (?P<first>[0-9a-f]{8})-(?P<last>[0-9a-f]{8}); position (?P=offset)`
- Reference: `\(\(ok\) \(ok \(erase {first} {last}\)\) \(04{offset}00000000\)\)`
- Image: `\(\(ok\) \(stall after 0\) \(01{offset}00000000\)\)`
- Commit: `20859a4`
- Why: As DV-26.

### DV-31: a refused report does not restart the controller

- Cases: `usb-(?:short|long|unknown):at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8} and fill; set \d+ length \d+: restart; position 00000000`
- Reference: `\(\(ok\) \(restart\) \(0{18}\)\)`
- Image: `\(\(ok\) \(stall after 0\) \(01{offset}00000000\)\)`
- Commit: `20859a4`
- Why: As DV-26.

### DV-32: a report the loader does not have is stalled

- Cases: `usb-(?:short|long|unknown):at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8} and fill; set \d+ length \d+: nothing, report (?P<sent>[0-9a-f]{2}); position (?P=offset)`
- Reference: `\(\(ok\) \(ok\) \({sent}{offset}00000000\)\)`
- Image: `\(\(ok\) \(stall after 0\) \(01{offset}00000000\)\)`
- Commit: `20859a4`
- Why: As DV-26, for a report that neither loader acts on: the factory one takes it and says nothing, so that the host believes it was carried out.

### DV-33: a request for more than the report buffer is stalled

- Cases: `usb-get-long:at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8} and fill; get \d (?:length (?P<length>\d+)) (?P<holds>[0-9a-f]{126}); position (?P<next>[0-9a-f]{8})`
- Reference: `\(\(ok\) \(\(the same packet up to {length} 01{holds}\)\) \(01{next}00000000\)\)`
- Image: `\(\(ok\) \(stall\) \(01{offset}00000000\)\)`
- Commit: `20859a4`
- Why: The factory loader answers with the first 64 bytes of its buffer over and over. This image stalls the request, and a read does not move the offset.

### DV-34: a request for 0xffff bytes does not lock endpoint 0

- Cases: `usb-get-long:at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8} and fill; get \d length 65535 [0-9a-f]{126}; position [0-9a-f]{8}`
- Reference: `\(\(ok\) \(nak\) \(nak\)\)`
- Image: `\(\(ok\) \(stall\) \(01{offset}00000000\)\)`
- Commit: `20859a4`
- Why: The control code reads the length 0xffff as the mark of a request that the class defers, and takes every SETUP packet after it for that same request. The factory loader does not answer again until the controller restarts. This image stalls the request.

### DV-35: a report of 0xffff bytes does not lock endpoint 0

- Cases: `usb-lock:at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8} and fill; set \d length 65535; get 1 length 9; bus reset; get 1 length 9`
- Reference: `\(\(ok\) \(nak after 0\) \(nak\) \(nak\) \(nak\)\)`
- Image: `\(\(ok\) \(stall after 0\) \(01{offset}00000000\) \(1201000200000040\) \(01{offset}00000000\)\)`
- Commit: `20859a4`
- Why: As DV-34, for a report from the host. Not even a bus reset ends it in the factory loader.

### DV-36: a report that broke off does not set the offset later

- Cases: `usb-broken:at 00010000=08040100; set 1 length (?!100 [0-9a-f]+ up to data)(?:63|100) (?P<body>[0-9a-f]+) up to (?:data|packet); (?:configure|bus reset); get 1 length 9; offset (?P=body); get 1 length 9; stored record`
- Reference: `\(\(ok\) \(ok\) \((?:ok|\(ok [0-9a-fok ]+\))\) \(01{body}\) \(ok\) \(01{body}\) \(01[0-9a-f]{24}\)\)`
- Image: `\(\(ok\) \(ok\) \((?:ok|\(ok [0-9a-fok ]+\))\) \(010001000000000000\) \(ok\) \(01{body}\) \(01[0-9a-f]{24}\)\)`
- Commit: `2a33a41`
- Why: The factory loader notes at the SETUP packet that a report is on its way, and carries it out at the end of the next request without data, whichever that is. When a host gives up in the middle of a report and goes on, or resets the bus, the loader acts on whatever its buffer holds by then. This image forgets the report at the next SETUP packet and at a bus reset, so a report takes effect only at the end of its own transfer.

### DV-37: a report that broke off does not write its chunk later

- Cases: `usb-broken:at 00010000=08040100; set 2 length (?!100 [0-9a-f]+ up to data)(?:63|100) 3c00(?P<body>[0-9a-f]{120}) up to (?:data|packet); (?:configure|bus reset); get 1 length 9; write 60 at 08040100 (?P=body); get 1 length 9; stored record`
- Reference: `\(\(ok\) \(ok\) \((?:ok|\(ok [0-9a-fok ]+\)) \(write 08040100 {body}\)\) \(023c01000000000000\) \(ok \(write 0804013c {body}\)\) \(027801000000000000\) \(02[0-9a-f]{24}\)\)`
- Image: `\(\(ok\) \(ok\) \((?:ok|\(ok [0-9a-fok ]+\))\) \(020001000000000000\) \(ok \(write 08040100 {body}\)\) \(023c01000000000000\) \(02[0-9a-f]{24}\)\)`
- Commit: `2a33a41`
- Why: As DV-36. A host that starts over and sends the chunk again finds it written twice in the factory loader, and everything after it 60 bytes further on.

### DV-38: a report that broke off does not write the activation record later

- Cases: `usb-broken:at 00010000=08040100; set 3 length (?!100 [0-9a-f]+ up to data)(?:63|100) (?P<body>[0-9a-f]+) up to (?:data|packet); (?:configure|bus reset); get 1 length 9; record (?P=body); get 1 length 9; stored record`
- Reference: `\(\(ok\) \(ok\) \((?:ok|\(ok [0-9a-fok ]+\)) \(erase 08004000 08004000\) \(write 08004000 {body}\)\) \(030001000000000000\) \(ok \(erase 08004000 08004000\) \(write 08004000 {body}\)\) \(030001000000000000\) \(03{body}\)\)`
- Image: `\(\(ok\) \(ok\) \((?:ok|\(ok [0-9a-fok ]+\))\) \(030001000000000000\) \(ok \(erase 08004000 08004000\) \(write 08004000 {body}\)\) \(030001000000000000\) \(03{body}\)\)`
- Commit: `2a33a41`
- Why: As DV-36.

### DV-39: a report that broke off does not erase later

- Cases: `usb-broken:at 00010000=08040100; set 4 length (?!100 [0-9a-f]+ up to data)(?:63|100) (?P<body>[0-9a-f]+) up to (?:data|packet); (?:configure|bus reset); get 1 length 9; erase [0-9a-f]{8} pages (?P<first>[0-9a-f]{8})-(?P<last>[0-9a-f]{8}); get 1 length 9; stored record`
- Reference: `\(\(ok\) \(ok\) \((?:ok|\(ok [0-9a-fok ]+\)) \(erase {first} {last}\)\) \(040001000000000000\) \(ok \(erase {first} {last}\)\) \(040001000000000000\) \(04[0-9a-f]{24}\)\)`
- Image: `\(\(ok\) \(ok\) \((?:ok|\(ok [0-9a-fok ]+\))\) \(040001000000000000\) \(ok \(erase {first} {last}\)\) \(040001000000000000\) \(04[0-9a-f]{24}\)\)`
- Commit: `2a33a41`
- Why: As DV-36.

### DV-40: a report that broke off does not restart the controller later

- Cases: `usb-broken:at 00010000=08040100; set 5 length (?!100 [0-9a-f]+ up to data)(?:63|100) (?P<body>[0-9a-f]+) up to (?:data|packet); (?:configure|bus reset); get 1 length 9; restart; get 1 length 9; stored record`
- Reference: `\(\(ok\) \(ok\) \(restart\) \(0{18}\) \(restart\) \(0{18}\) \(00[0-9a-f]{24}\)\)`
- Image: `\(\(ok\) \(ok\) \((?:ok|\(ok [0-9a-fok ]+\))\) \(050001000000000000\) \(restart\) \(0{18}\) \(00[0-9a-f]{24}\)\)`
- Commit: `2a33a41`
- Why: As DV-36.

### DV-41: a report that broke off does not run on bytes read from the slot

- Cases: `usb-broken:at 00010000=08040100; read 08040100; set 4 length 63 00100000 up to setup; (?:configure|bus reset); get 1 length 9`
- Reference: `\(\(ok\) \(01(?P<read>[0-9a-f]{16})[0-9a-f]+\) \(ok\) \((?:ok|\(ok [0-9a-fok ]+\))\) \(01(?P=read)\)\)`
- Image: `\(\(ok\) \(01[0-9a-f]+\) \(ok\) \((?:ok|\(ok [0-9a-fok ]+\))\) \(013c01000000000000\)\)`
- Commit: `2a33a41`
- Why: As DV-36, after a read. The buffer holds the report last sent under its ID and the bytes read since, so the factory loader takes the first bytes of the slot for an offset, and the next chunk goes wherever they point.

### DV-42: a chunk whose padding reaches a second packet is written

- Cases: `usb-set:at (?P<low>[0-9a-f]{2})(?P<high>[0-9a-f]{6})=(?P<to>[0-9a-f]{8}) and fill; set 2 length 65: write 0 at (?P=to) ; position (?P=low)(?P=high)`
- Reference: `\(\(ok\) \(ok\) \(02{low}{high}00000000\)\)`
- Image: `\(\(ok\) \(ok \(write {to} [0-9a-f]{120}\)\) \(023c{high}00000000\)\)`
- Commit: `4bbd782`
- Why: The factory loader puts every packet of a report at the start of its buffer. With the 65th byte the second packet covers the ID and the byte after it, here the size of the chunk, and the host is told that all went well. This image puts each packet after the one before. The flasher's reports of 63 bytes fit in one packet.

### DV-43: an activation record whose padding reaches a second packet keeps its first byte

- Cases: `usb-set:at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8} and fill; set 3 length 65: record 00(?P<rest>[0-9a-f]{22}); position (?P=offset)`
- Reference: `\(\(ok\) \(ok \(erase 08004000 08004000\) \(write 08004000 00{rest}\)\) \(03{offset}00000000\)\)`
- Image: `\(\(ok\) \(ok \(erase 08004000 08004000\) \(write 08004000 [0-9a-f]{2}{rest}\)\) \(03{offset}00000000\)\)`
- Commit: `4bbd782`
- Why: As DV-42; the last packet holds the 65th byte and its padding, and the padding became the first byte of the record.

### DV-44: a report longer than a packet keeps its ID

- Cases: `usb-broken:at 00010000=08040100; set (?P<id>[1-5]) length 100 [0-9a-f]+ up to data; (?:(?:configure|bus reset|suspend|read 08040100); )?get 1 length 9; .*`
- Reference: `\(\(ok\) \(ok\) (?:\((?:ok|awake|\(ok [0-9a-fok ]+\)|003c00[0-9a-f]{120})\) )?\(00[0-9a-f]{16}\) \((?:ok|restart)(?: \((?:erase|write) [0-9a-f ]+\))*\) \((?:00|0{id})[0-9a-f]{16}\) \((?:00|0{id})[0-9a-f]{24}\)\)`
- Image: `\(\(ok\) \(ok\) (?:\((?:ok|awake|\(ok [0-9a-fok ]+\)|0{id}3c00[0-9a-f]{120})\) )?\(0{id}[0-9a-f]{16}\) \((?:ok|restart)(?: \((?:erase|write) [0-9a-f ]+\))*\) \((?:00|0{id})[0-9a-f]{16}\) \((?:00|0{id})[0-9a-f]{24}\)\)`
- Commit: `4bbd782`
- Why: As DV-42, for a report that broke off after its last packet. Nothing carries it out in either image; the ID in the answers after it shows what the buffer holds.

### DV-45: a request for more than a packet reads on

- Cases: `usb-get:at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8} and fill; get [123] length (?P<length>65|12[678]); position (?P<next>[0-9a-f]{8})`
- Reference: `\(\(ok\) \(\(the same packet up to {length} 01[0-9a-f]{126}\)\) \(01{next}00000000\)\)`
- Image: `\(\(ok\) \(01[0-9a-f]{128,254}\) \(01{next}00000000\)\)`
- Commit: `4bbd782`
- Why: The factory loader answers with the first 64 bytes of its buffer over and over. This image goes on with the bytes after them. The report itself is in the first 63 bytes of either answer.

### DV-46: a request for more than a packet reads on until it breaks off

- Cases: `usb-broken:at 00010000=08040100; get [123] length 100 for 2 packets; (?:(?:configure|bus reset|suspend|read 08040[0-9a-f]{3}|restart); )?get 1 length 9; get [123] length 63; get 1 length 9`
- Reference: `\(\(ok\) \(\((?P<packet>[0-9a-f]{72})[0-9a-f]{56} (?P=packet)\)\)(?: \((?:ok|awake|restart|\(ok [0-9a-fok ]+\)|[0-9a-f]+)\)){3,4}\)`
- Image: `\(\(ok\) \(\((?P<packet>[0-9a-f]{72})[0-9a-f]{56} (?!(?P=packet))[0-9a-f]{72}\)\)(?: \((?:ok|awake|restart|\(ok [0-9a-fok ]+\)|[0-9a-f]+)\)){3,4}\)`
- Commit: `4bbd782`
- Why: As DV-45.

### DV-47: a GET_REPORT with data from the host is stalled

- Cases: `usb-direction:at 00010000=08040100; get (?P<id>[123]) the wrong way round; get 1 length 9`
- Reference: `\(\(ok\) \(ok\) \(0{id}(?:00|3c)01000000000000\)\)`
- Image: `\(\(ok\) \(stall after 0\) \(010001000000000000\)\)`
- Commit: `77fb7ac`
- Why: The factory loader does not compare the direction that the host gives with the request. It runs the handler, which for report 2 moves the offset on, and then takes data that nothing uses. This image stalls the request.

### DV-48: a SET_REPORT with data to the host is stalled

- Cases: `usb-direction:at 00010000=08040100; set [1-5] the wrong way round; get 1 length 9`
- Reference: `\(\(ok\) \(010001[0-9a-f]{120}\) \(010001000000000000\)\)`
- Image: `\(\(ok\) \(stall\) \(010001000000000000\)\)`
- Commit: `77fb7ac`
- Why: As DV-47. The factory loader answers with its report buffer, and has noted that a report is on its way.

### DV-49: a report under the ID of another does not set the offset

- Cases: `usb-identity:at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8} and fill; set (?!1 )\d length \d+: offset (?P<acts>[0-9a-f]{16}); position [0-9a-f]{8}; stored record`
- Reference: `\(\(ok\) \(ok\) \(01{acts}\) \(01[0-9a-f]{24}\)\)`
- Image: `\(\(ok\) \(stall\) \(01{offset}00000000\) \(01[0-9a-f]{24}\)\)`
- Commit: `5b381c0`
- Why: The factory loader takes the handler from the first byte of the data and does not compare it with the ID in the SETUP packet, and this image checked the length for that ID alone. A report could so pass the check as a short one and run as a long one, on bytes that the report before it left behind. This image stalls the status stage of a report whose first byte is not its ID and carries nothing out.

### DV-50: a report under the ID of another does not write a chunk

- Cases: `usb-identity:at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8} and fill; set (?!2 )\d length \d+: write [1-9]\d* at (?P<to>[0-9a-f]{8}) (?P<data>[0-9a-f]+); position (?P<next>[0-9a-f]{8}); stored record`
- Reference: `\(\(ok\) \(ok \(write {to} {data}\)\) \(02{next}00000000\) \(02[0-9a-f]{24}\)\)`
- Image: `\(\(ok\) \(stall\) \(02{offset}00000000\) \(02[0-9a-f]{24}\)\)`
- Commit: `5b381c0`
- Why: As DV-49.

### DV-51: a report under the ID of another does not write the activation record

- Cases: `usb-identity:at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8} and fill; set (?!3 )\d length \d+: record (?P<data>[0-9a-f]{24}); position (?P=offset); stored record`
- Reference: `\(\(ok\) \(ok \(erase 08004000 08004000\) \(write 08004000 {data}\)\) \(03{offset}00000000\) \(03{data}\)\)`
- Image: `\(\(ok\) \(stall\) \(03{offset}00000000\) \(03[0-9a-f]{24}\)\)`
- Commit: `5b381c0`
- Why: As DV-49.

### DV-52: a report under the ID of another does not erase

- Cases: `usb-identity:at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8} and fill; set (?!4 )\d length \d+: erase [0-9a-f]{8} pages (?P<first>[0-9a-f]{8})-(?P<last>[0-9a-f]{8}); position (?P=offset); stored record`
- Reference: `\(\(ok\) \(ok \(erase {first} {last}\)\) \(04{offset}00000000\) \(04[0-9a-f]{24}\)\)`
- Image: `\(\(ok\) \(stall\) \(04{offset}00000000\) \(04[0-9a-f]{24}\)\)`
- Commit: `5b381c0`
- Why: As DV-49.

### DV-53: a report under the ID of another does not restart the controller

- Cases: `usb-identity:at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8} and fill; set (?!5 )\d length \d+: restart; position 00000000; stored record`
- Reference: `\(\(ok\) \(restart\) \(0{18}\) \(00[0-9a-f]{24}\)\)`
- Image: `\(\(ok\) \(stall\) \(05{offset}00000000\) \(05[0-9a-f]{24}\)\)`
- Commit: `5b381c0`
- Why: As DV-49.

### DV-54: a report the loader does not have is stalled under the ID of another

- Cases: `usb-identity:at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8} and fill; set (?!x )\d length \d+: nothing, report (?P<sent>[0-9a-f]{2}); position (?P=offset); stored record`
- Reference: `\(\(ok\) \(ok\) \({sent}{offset}00000000\) \({sent}[0-9a-f]{24}\)\)`
- Image: `\(\(ok\) \(stall\) \({sent}{offset}00000000\) \({sent}[0-9a-f]{24}\)\)`
- Commit: `5b381c0`
- Why: As DV-49, for a first byte that names no report. Neither loader acts on it; the factory one tells the host that all went well.

### DV-55: an unknown string stalls after a response that broke off

- Cases: `usb-string:left response; string (?:[5-9]|\d{2,}); get 1 length 9`
- Reference: `\(\(left\) \(stopped, Invalid memory read \(UC_ERR_READ_UNMAPPED\)\)\)`
- Image: `\(\(left\) \(stall\) \(0{18}\)\)`
- Commit: `4da18f0`
- Why: The lookup of a string that does not exist gives no length, and the factory loader goes on with what the response before had left to send, from the address 0. The emulator has nothing there; the chip has the boot code. This image starts every request with nothing to send, so the request stalls, as it does in both images when no response broke off.

### DV-56: a report before any response is received

- Cases: `usb-first:power on, set 1 length 63 0001; position 00000000`
- Reference: `\(\(ok\) \(0{18}\)\)`
- Image: `\(\(ok\) \(010001000000000000\)\)`
- Commit: `d1cdc04`
- Why: The factory loader learns the packet size from its first response, so until then it takes a data packet for one of no bytes: the report is lost and the host is told that all went well. This image sets the size for every request. Any host reads the descriptors first.

### DV-57: a chunk at an odd offset is refused

- Cases: `usb-write:at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8}; write [1-9]\d* at (?P<to>[0-9a-f]{7}[13579bdf]) [0-9a-f]+; position [0-9a-f]{8}`
- Reference: `\(\(ok\) \(stopped, bus error \(bus error {to}\)\)\)`
- Image: `\(\(ok\) \(ok\) \(02{offset}00000000\)\)`
- Commit: `5e47d43`
- Why: The flash takes halfwords at even addresses. The factory loader tries an odd one, which is a bus error on an STM32F1 and ends in the fault handler; what this controller does was not tried. At the last byte of the slot the halfword would reach past the slot as well. This image programs nothing and keeps the offset. The flasher sends chunks of 60 bytes from offset 0, and only the last one can have an odd size.

### DV-58: a chunk after one of an odd size is refused

- Cases: `usb-write:at [0-9a-f]{8}=(?P<first>[0-9a-f]{8}); write \d*[13579] at (?P=first) (?P<data>[0-9a-f]+); write \d+ at (?P<to>[0-9a-f]{7}[13579bdf]) [0-9a-f]+; position [0-9a-f]{8}; at [0-9a-f]{8}=(?P=first); read (?P=first)`
- Reference: `\(\(ok\) \(ok \(write {first} {data}\)\) \(stopped, bus error \(bus error {to}\)\)\)`
- Image: `\(\(ok\) \(ok \(write {first} {data}\)\) \(ok\) \(02[0-9a-f]{8}00000000\) \(ok\) \(013c00{data}(?:ff)*\)\)`
- Commit: `5e47d43`
- Why: As DV-57: a chunk of an odd size leaves the offset odd, and the host has to set it before it writes on.

### DV-59: the cable ends the countdown of a lost link

- Cases: `lost-link:pairing:48 run:(?:1|100|400|490),1 (?:cable:\(1,0\) run:5,1 )?cable:\(1,2\) run:700,1`
- Reference: `\(sleep 501 1 \(\)\)`
- Image: `\(state 6 \(\)\)`
- Commit: `f8ea6fc`
- Why: A Bluetooth link that is lost starts a countdown of 500 passes to sleep, and in the factory image nothing about the link ends it. A controller that lost Bluetooth shortly before the display board saw a host on the cable moved to the cable and went off there. This image ends the countdown when the link is connected again, which moving to the cable counts as.

### DV-60: a link that is back ends the countdown

- Cases: `lost-link:pairing:48 run:(?:1|100|400|490),1 (?:pairing:49|cable:\(1,2\) run:50,1 cable:\(0,0\)) run:700,1`
- Reference: `\(sleep 501 1 \(\)\)`
- Image: `\(state 8 \(\)\)`
- Commit: `f8ea6fc`
- Why: As DV-59, for Bluetooth that comes back within the countdown, and for a cable that is plugged in and pulled out again. The factory image goes to sleep on a working link.

### DV-61: a link lost again gets the whole countdown

- Case: `lost-link:pairing:48 run:490,1 pairing:49 run:50,1 pairing:48 run:700,1`
- Reference: `(sleep 501 1 ())`
- Image: `(sleep 1041 1 ())`
- Commit: `f8ea6fc`
- Why: As DV-59: the first countdown ended when the link came back, so only the second one counts, 500 passes from the second loss.

### DV-62: a stopped macro of version 6 to 9 lets the frames rest

- Cases: `load:v[6-9] (?:(?:0|1|31|32) steps|(?:15|16) macros|macro mode 0 on (?:0 held [136]|4 held [1369]))`
- Reference: `\(0 (?:28222b11|4de28d3e|50098feb|7992c4d0|94c5545c|ecc200ac)\)`
- Image: `\(0 (?:0604c936|65c1244f|66b874f2|b760df9e|e4cc136d)\)`
- Commit: `4a9186d`
- Why: In the factory image a macro of mode 0 that is stopped before its end leaves the player marked as stopping when it ends, and the engine looks at every frame until the next macro starts. A right trigger whose curve starts above zero then stays pressed after it is let go. This image clears the mark when the macro ends, so a frame at rest is skipped and is all zeros. The mark also counted as a running timer: before version 10 a macro plays its first step one sample after its key, but the one started after a stopped macro played it in the same sample. Now every start waits that sample; the times from step to step are the same. An answer is a digest of all frames of a run, and runs of different length have different ones, so the rule lists them.

### DV-63: a stopped macro of version 10 lets the frames rest

- Cases: `load:v10 macro mode 0 on (?:0 held [13]|4 held [1369])`
- Reference: `\(0 (?:084e25ce|1d6ff74c|2a4ba7fc|5a6827e7)\)`
- Image: `\(0 (?:24fb722e|5d12d4bd|736aaba2|74e162eb)\)`
- Commit: `4a9186d`
- Why: As DV-62. Version 10 plays the first step in the sample of the key in both images, so only the frames at rest differ.

### DV-64: a stopped macro of version 5 lets the frames rest

- Cases: `load:v5 (?:(?:0|1|31|32) steps|(?:15|16) macros|macro mode 0 on (?:0 held [136]|4 held [1369]))`
- Reference: `\(0 (?:18471127|419b9637|895b95b1|adf00f75|bd6e8f2d|caf934f1)\)`
- Image: `\(0 (?:20750be2|87f77fe4|8a820180|a0fd680e|b59c076b)\)`
- Commit: `4a9186d`
- Why: As DV-62. Version 5 has no trigger curve: the frames at rest differ in the code of no media key and in the flag of the motor levels, which are zero.

### DV-65: a macro after a stopped one starts one pass later

- Case: `pass:random:2,1,dev_map_0=f601f1d4584d554c07000000010000002c01900100000000000000000200000000000d00010000000001000000000100010200000101040202020100020100000303050003010000000a033204010000041e010005010000062a7f0006010000052b00810702000000280af6002901000a020000002cff00002d80000b010000002e01001601000000000d001001000000140100110100000415010001000a000400010002000000000002001e00010105002800000105003c000102006400040064ff010600000101040ac8000000000ac8010001000ac8020002000ac8030003000000000000000000000000000000000000000000000000000001000d00010000000001000000000100010200000101040202020100020100000303050003010000000a033204010000041e010005010000062a7f0006010000052b00810702000000280af6002901000a020000002cff00002d80000b010000002e01001601000000000d001001000000140000110100000415000001000a000400010002000000000002001e00010105002800000105003c000102006400040064ff010600000101040ac8000000000ac8010001000ac8020002000ac80300030000000000000000000000000000000000000000000000000000010c0000ffff01505a000000000404090000ffff01642800004d03010203ff00,sys.gcfg=0000000a0000000000000000000000000000000000000000000000000000000000000000000000010100000a000800000000000000000000000000000000000000000000000000000000000000000000:run:50,1:buttons:1024 run:2,4 axes:(11892,11302,11548,11846,18276,7090) run:1,100 host:5aa5110400000000000000000000000000000000000000000000000000000015 run:1,1 accel:(7360,-600,-1649) run:20,100 buttons:1280 run:5,100 buttons:0 axes:(11892,11302,11548,11846,7018,7090) run:12,20 host:5aa5a704010000000000000000000000000000000000000000000000000000ac run:8,1`
- Reference: `(None ((board 058081807f0230000000000000000000000000000000ffff 1) (grips 75 85 1) (board 058081807f0230000000000000000000000000000000ffff 2) (board 058080807f00240000000000000000000000000000003cff 22) (board 058080807f00250000000000000000000000000000003cff 4) (board 058080807f00240000000000000000000000000000003cff 1) (board 058081807f0230000000000000000000000000000000ffff 19)) ())`
- Image: `(None ((board 058081807f0230000000000000000000000000000000ffff 1) (grips 75 85 1) (board 058081807f0230000000000000000000000000000000ffff 2) (board 058080807f00240000000000000000000000000000003cff 22) (board 058080807f00250000000000000000000000000000003cff 5) (board 058081807f0230000000000000000000000000000000ffff 19)) ())`
- Commit: `4a9186d`
- Why: As DV-62, over whole passes: the profile is of version 7, and the second start of its macro shows one pass of 1 ms later, as its first one does in both images. This case is in the default run.

### DV-66: a macro after a stopped one starts one pass later, another run

- Case: `pass:random:1,0,dev_map_0=f601f1d4584d554c07000000010000002c01900100000000000000000200000000000d00010000000001000000000100010200000101040202020100020100000303050003010000000a033204010000041e010005010000062a7f0006010000052b00810702000000280af6002901000a020000002cff00002d80000b010000002e01001601000000000d001001000000140100110100000415010001000a000400010002000000000002001e00010105002800000105003c000102006400040064ff010600000101040ac8000000000ac8010001000ac8020002000ac8030003000000000000000000000000000000000000000000000000000001000d00010000000001000000000100010200000101040202020100020100000303050003010000000a033204010000041e010005010000062a7f0006010000052b00810702000000280af6002901000a020000002cff00002d80000b010000002e01001601000000000d001001000000140000110100000415000001000a000400010002000000000002001e00010105002800000105003c000102006400040064ff010600000101040ac8000000000ac8010001000ac8020002000ac80300030000000000000000000000000000000000000000000000000000010c0000ffff01505a000000000404090000ffff01642800004d03010203ff00,sys.gcfg=0000000a0000000000000000000000000000000000000000000000000000000000000000000000010100000a000800000000000000000000000000000000000000000000000000000000000000000000:run:50,1:axes:(11892,11302,11548,11846,7018,22785) run:20,1 buttons:8192 run:20,4 gyro:(-3033,8071,-6723) run:5,4 buttons:8256 run:20,1 axes:(11892,11302,10173,11846,7018,22785) run:1,4 buttons:139328 run:1,100 axes:(11892,11302,10173,11846,7018,12993) run:20,4 buttons:140352 run:5,100 buttons:664640 run:20,1 axes:(15711,11302,10173,11846,7018,12993) run:20,1 buttons:0 axes:(11892,11302,11548,11846,7018,7090) run:12,20 host:5aa5a704010000000000000000000000000000000000000000000000000000ac run:8,1`
- Reference: `(None ((grips 75 85 1) (serial 5aa5ee100508000000ff008d00c7fe0000000000000000000006000000000062 20) (serial 5aa5ee100508000000ffff8d00c7fe0000000000000000000006000000000061 45) (serial 5aa5ee100508000000ffff8d00c7fe3cdf00000000000000000600000000007c 27) (serial 5aa5ee100508000200ffff8d00c7fe3cdf00000000000000000600000000007e 1) (serial 5aa5ee100508000200ffff8d00c7fe3cdf000000000000000000000000000078 1) (serial 5aa5ee100508000200ffff8d00c7fe3cdf00000000000000000600000000007e 18) (serial 5aa5ee100508000200ffff068be8fe3cdf0000000000000000060000000000a3 11) (serial 5aa5ee100508400200ffff068be8fe3cdf0000000000000000060000000000e3 9) (serial 5aa5ee100508400000ffff7200c7fe0000008100000000000006000000000007 1) (serial 5aa5ee100508000000ffff7200c7fe03001c0000000000000006000000000065 3) (grips 0 0 1) (serial 5aa5ee100508000000ffff7200c7fe03001c0000000000000006000000000065 8) (trace mbx U A7 type=%u id=%02X post 1 0 1) (serial 5aa5a701000000000000000000000000000000000000000000000000000000a8 1) (trace CFG save t=%u id=%02X ok 1 0 1) (serial 5aa5ee100508000000ffff7200c7fe03001c0000000000000006000000000065 7)) ())`
- Image: `(None ((grips 75 85 1) (serial 5aa5ee100508000000ff008d00c7fe0000000000000000000006000000000062 20) (serial 5aa5ee100508000000ffff8d00c7fe0000000000000000000006000000000061 45) (serial 5aa5ee100508000000ffff8d00c7fe3cdf00000000000000000600000000007c 27) (serial 5aa5ee100508000200ffff8d00c7fe3cdf00000000000000000600000000007e 1) (serial 5aa5ee100508000200ffff8d00c7fe3cdf000000000000000000000000000078 1) (serial 5aa5ee100508000200ffff8d00c7fe3cdf00000000000000000600000000007e 18) (serial 5aa5ee100508000200ffff068be8fe3cdf0000000000000000060000000000a3 12) (serial 5aa5ee100508400200ffff068be8fe3cdf0000000000000000060000000000e3 8) (serial 5aa5ee100508400000ffff7200c7fe0000008100000000000006000000000007 1) (serial 5aa5ee100508000000ffff7200c7fe03001c0000000000000006000000000065 3) (grips 0 0 1) (serial 5aa5ee100508000000ffff7200c7fe03001c0000000000000006000000000065 8) (trace mbx U A7 type=%u id=%02X post 1 0 1) (serial 5aa5a701000000000000000000000000000000000000000000000000000000a8 1) (trace CFG save t=%u id=%02X ok 1 0 1) (serial 5aa5ee100508000000ffff7200c7fe03001c0000000000000006000000000065 7)) ())`
- Commit: `4a9186d`
- Why: As DV-65, in a case that `DIFF_RUNS=2000` adds.

### DV-67: a macro after a stopped one starts one pass later, another run

- Case: `pass:random:2,1,dev_map_0=f601f1d4584d554c07000000010000002c01900100000000000000000200000000000d00010000000001000000000100010200000101040202020100020100000303050003010000000a033204010000041e010005010000062a7f0006010000052b00810702000000280af6002901000a020000002cff00002d80000b010000002e01001601000000000d001001000000140100110100000415010001000a000400010002000000000002001e00010105002800000105003c000102006400040064ff010600000101040ac8000000000ac8010001000ac8020002000ac8030003000000000000000000000000000000000000000000000000000001000d00010000000001000000000100010200000101040202020100020100000303050003010000000a033204010000041e010005010000062a7f0006010000052b00810702000000280af6002901000a020000002cff00002d80000b010000002e01001601000000000d001001000000140000110100000415000001000a000400010002000000000002001e00010105002800000105003c000102006400040064ff010600000101040ac8000000000ac8010001000ac8020002000ac80300030000000000000000000000000000000000000000000000000000010c0000ffff01505a000000000404090000ffff01642800004d03010203ff00,sys.gcfg=0000000a0000000000000000000000000000000000000000000000000000000000000000000000010100000a000800000000000000000000000000000000000000000000000000000000000000000000:run:50,1:axes:(11892,11302,11548,11846,7018,17550) run:5,20 buttons:1024 run:20,20 buttons:2098176 run:2,20 axes:(11892,11302,11548,11846,7018,17485) run:2,1 axes:(11892,10587,11548,11846,7018,17485) run:5,100 buttons:2622464 run:20,20 buttons:0 axes:(11892,11302,11548,11846,7018,7090) run:12,20 host:5aa5a704010000000000000000000000000000000000000000000000000000ac run:8,1`
- Reference: `(None ((board 058081807f0230000000000000000000000000000000ffff 1) (grips 75 85 1) (board 058081807f0210000000000000000000000000000000ff54 9) (board 058081807f8210000000000000000000000000000000ff54 1) (board 058081807f0210000000000000000000000000000000ff54 15) (board 058081807f0210200000000000000000000000000000ff54 2) (board 058081807f0210200000000000000000000000000000ff55 2) (board 05805f807f1210200000000000000000000000000000ff55 2) (board 05805e807f1210200000000000000000000000000000ff55 3) (board 05805d807f1210280000000000000000000000000000ff55 1) (board 05805d807f0210280000000000000000000000000000ff55 1) (board 05805d807f1210280000000000000000000000000000ff56 1) (board 05805d807f9210280000000000000000000000000000ff56 1) (board 05805d807f1210280000000000000000000000000000ff56 4) (board 05805c807f1210280000000000000000000000000000ff56 3) (grips 0 0 1) (board 05805c807f1210280000000000000000000000000000ff56 9) (board 05807d807f1230000000000000000000000000000000ffff 2) (board 05807e807f0230000000000000000000000000000000ffff 4) (board 058080807f0230000000000000000000000000000000ffff 13)) ())`
- Image: `(None ((board 058081807f0230000000000000000000000000000000ffff 1) (grips 75 85 1) (board 058081807f0210000000000000000000000000000000ff54 9) (board 058081807f8210000000000000000000000000000000ff54 1) (board 058081807f0210000000000000000000000000000000ff54 15) (board 058081807f0210200000000000000000000000000000ff54 2) (board 058081807f0210200000000000000000000000000000ff55 2) (board 05805f807f1210200000000000000000000000000000ff55 2) (board 05805e807f1210200000000000000000000000000000ff55 3) (board 05805d807f1210280000000000000000000000000000ff55 1) (board 05805d807f0210280000000000000000000000000000ff55 1) (board 05805d807f1210280000000000000000000000000000ff56 2) (board 05805d807f9210280000000000000000000000000000ff56 1) (board 05805d807f1210280000000000000000000000000000ff56 3) (board 05805c807f1210280000000000000000000000000000ff56 3) (grips 0 0 1) (board 05805c807f1210280000000000000000000000000000ff56 9) (board 05807d807f1230000000000000000000000000000000ffff 2) (board 05807e807f0230000000000000000000000000000000ffff 4) (board 058080807f0230000000000000000000000000000000ffff 13)) ())`
- Commit: `4a9186d`
- Why: As DV-65, in a case that `DIFF_RUNS=2000` adds.

### DV-68: a macro after a stopped one starts one pass later, another run

- Case: `pass:random:2,1,dev_map_0=f601f1d4584d554c07000000010000002c01900100000000000000000200000000000d00010000000001000000000100010200000101040202020100020100000303050003010000000a033204010000041e010005010000062a7f0006010000052b00810702000000280af6002901000a020000002cff00002d80000b010000002e01001601000000000d001001000000140100110100000415010001000a000400010002000000000002001e00010105002800000105003c000102006400040064ff010600000101040ac8000000000ac8010001000ac8020002000ac8030003000000000000000000000000000000000000000000000000000001000d00010000000001000000000100010200000101040202020100020100000303050003010000000a033204010000041e010005010000062a7f0006010000052b00810702000000280af6002901000a020000002cff00002d80000b010000002e01001601000000000d001001000000140000110100000415000001000a000400010002000000000002001e00010105002800000105003c000102006400040064ff010600000101040ac8000000000ac8010001000ac8020002000ac80300030000000000000000000000000000000000000000000000000000010c0000ffff01505a000000000404090000ffff01642800004d03010203ff00,sys.gcfg=0000000a0000000000000000000000000000000000000000000000000000000000000000000000010100000a000800000000000000000000000000000000000000000000000000000000000000000000:run:50,1:buttons:128 run:5,1 gyro:(-3141,6237,8768) run:20,1 buttons:1152 run:20,1 buttons:66688 run:2,4 axes:(11892,11302,20266,11846,7018,7090) run:2,4 gyro:(449,4901,-8493) run:5,1 host:5aa5a304010500000000000000000000000000000000000000000000000000ad run:5,20 gyro:(4123,2366,-6400) run:1,20 accel:(7788,-5633,5819) run:20,1 buttons:590976 run:2,20 buttons:0 axes:(11892,11302,11548,11846,7018,7090) run:12,20 host:5aa5a704010000000000000000000000000000000000000000000000000000ac run:8,1`
- Reference: `(None ((board 058081807f0230000000000000000000000000000000ffff 1) (grips 75 85 1) (board 058081807f0230000000000000000000000000000000ffff 45) (board 058081807f0230010000000000000000000000000000ffff 2) (board 058081ff7f0230010000000000000000000000000000ffff 1) (board 058081ff7f8230010000000000000000000000000000ffff 7) (board 058081ff7f0230010000000000000000000000000000ffff 25) (board 058081ff7f0230090000000000000000000000000000ffff 2) (board 058081807f0230000000000000000000000000000000ffff 1) (board 058081807f8230000000000000000000000000000000ffff 1) (board 058081807f0230000000000000000000000000000000ffff 17)) ())`
- Image: `(None ((board 058081807f0230000000000000000000000000000000ffff 1) (grips 75 85 1) (board 058081807f0230000000000000000000000000000000ffff 45) (board 058081807f0230010000000000000000000000000000ffff 2) (board 058081ff7f0230010000000000000000000000000000ffff 1) (board 058081ff7f8230010000000000000000000000000000ffff 7) (board 058081ff7f0230010000000000000000000000000000ffff 25) (board 058081ff7f0230090000000000000000000000000000ffff 2) (board 058081807f0230000000000000000000000000000000ffff 2) (board 058081807f8230000000000000000000000000000000ffff 1) (board 058081807f0230000000000000000000000000000000ffff 16)) ())`
- Commit: `4a9186d`
- Why: As DV-65, in a case that `DIFF_RUNS=2000` adds.

### DV-69: a stopped macro of a damaged blob lets the frames rest

- Case: `load:v9 rich 1, 16=8c, 114=0a, 225=d9`
- Reference: `(0 bebc1ca9)`
- Image: `(0 04d33768)`
- Commit: `4a9186d`
- Why: As DV-62, in a case that `DIFF_RUNS=2000` adds.

### DV-70: from flash, a version 10 mapping that the engine refuses gives way to the default one

- Cases: `flash:v10 (?:6 bindings|33 activators|17 macros|33 steps|source 24)`
- Reference: `\(0 \(32 5aa5a3010005[0-9a-f]{54}\) \(mbx Mp RlFail load\) 2954067c \(\)\)`
- Image: `\(0 \(32 5aa5a301000500b6003eb06aaa0{36}6121\) \(mbx Mp RlFail load\) c35880cd \(\)\)`
- Commit: `401b6fa`
- Why: The cache accepts the record in both images and the engine refuses it. The factory image then runs no mapping at all, so the buttons do nothing until another profile is chosen or written. This image takes the default mapping, as in DV-8.

### DV-71: from the host, a version 10 mapping that the engine refuses is refused

- Cases: `upload:v10 (?:6 bindings|33 activators|17 macros|33 steps|source 24)`
- Reference: `\(\(\(32 5aa5a40000[0-9a-f]{56}\) [0-9a-f]{8} \(32 5aa5a40200[0-9a-f]{56}\)\) \(32 5aa5a30100[0-9a-f]{56}\) \(mbx U A4full r%u len=%u mbx Mp RlFail load\) 2954067c \(set dev_map_0 \d+ [0-9a-f]{8}\)\)`
- Image: `\(\(\(32 5aa5a40000[0-9a-f]{56}\) [0-9a-f]{8} \(32 5aa5a40204[0-9a-f]{56}\)\) \(32 5aa5a301000500b6003eb06aaa0{36}6121\) \(mbx U A4full r%u len=%u\) 2954067c \(\)\)`
- Commit: `pending`
- Why: The factory image answers OK and writes the record to flash, but its engine refuses it, and after a restart there is no mapping (DV-70). This image answers that the record is refused, as in DV-9.

### DV-72: from flash, a mapping that cannot be upgraded gives way to the default one

- Cases: `flash:(?:XMUL alone|v(?:0x[0-9a-f]+ rich 2|[6-9] rich 2 \+ gyro (?:14|22) target \d|[6-9] rich 1 \+ gyro (?:24 axes (?:0 1|1 4) invert \d|21 gates (?:0/1 0/2 0/3|2/1|0/24)|24 (?:without end|\+ 00|twice|\+ tilt))))`
- Reference: `\([23] \(32 5aa5a3010405[0-9a-f]{54}\) \(mbx Mp RlFail null\) 2954067c \(\)\)`
- Image: `\(0 \(32 5aa5a301000500b6003eb06aaa0{36}6121\) \(mbx Mp RlFail load\) c35880cd \(\)\)`
- Commit: `pending`
- Why: The record is whole, but it has a gyro record without a version 10 form, high version bytes or nothing after the magic. The host cannot store such a one. The factory cache then holds nothing, no mapping runs, and the first profile is tried again on every pass. A change to such a slot also left the engine running from a cache that had been overwritten. This image takes the default mapping, as in DV-8.
