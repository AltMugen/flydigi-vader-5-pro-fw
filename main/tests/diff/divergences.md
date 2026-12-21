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
- Commit: `ff9b4f6`
- Why: The factory image reads the three bytes of the report whatever the size, so a short one takes its kind and version from the bytes after the payload (Д2). This image turns a report shorter than three bytes down and traces its size, as RADIO_CMD_TRIGGER_TYPE does. Nothing reads the version, so the trace line is all that differs.

### DV-2: an empty RADIO_CMD_LINK_FLAGS is traced and turned down

- Cases: `command:dry=(True|False),slot=\d:04/0/[0-9a-f]*`
- Reference: `\(None \(\) None \(\) \(\)\)`
- Image: `\(None \(\(trace 0x04 ERR plen%u 0\)\) None \(\) \(\)\)`
- Commit: `ff9b4f6`
- Why: The factory image counts an empty payload and, on the 50th, takes the byte after it as the flags (Д2). This image traces it and neither counts nor reads it.

### DV-3: runs of RADIO_CMD_LINK_FLAGS with empty payloads

- Cases: `flags:(?=.*/0).*`
- Reference: `\((\(\d+ None \(\(status_flags [01]\)\)\) ?)*\)`
- Image: `\((\(\d+ None \(\((trace 0x04 ERR plen%u 0|status_flags [01])\)\)\) ?)*\)`
- Commit: `ff9b4f6`
- Why: As DV-2, over a run: in this image an empty payload is traced and does not count towards the 50th, so the flags are looked at later in the run and never taken from the byte after an empty payload. The rule takes runs with at least one empty payload, and answers made only of these traces and status flags.

### DV-4: a new trigger program starts with the trigger let go

- Case: `latch:load(0,b'\x00d2\x00\x00@@@\x01\x06');latch(0,[200]);load(0,b'\x00\xc8\x96\x00\x00@@@\x01\x06');latch(0,[150,120,0,199,200,160,100])`
- Reference: `(ff ff000000ffff00)`
- Image: `(ff 00000000ffff00)`
- Commit: `dd18cef`
- Why: The factory image keeps a trigger held across a new program, so a trigger pressed under the old one reads 255 under the new one until it goes below the new release point, even above it and below the new press point (Д3). This image lets go when a program is loaded: the trigger reads 0 until it reaches the new press point.

### DV-5: imu_init() is true when the motion sensor configures

- Cases: `imu_init:6a:(None|0):[0-9a-f=,]*`
- Reference: `\(0 \((\((write|read|delay)( \d+)+\) ?)+\)\)`
- Image: `\(1 \((\((write|read|delay)( \d+)+\) ?)+\)\)`
- Commit: `3da47d3`
- Why: The factory image answers imu_configure() == 0, the opposite of whether the sensor configured (Д1); start-up ignores the answer. This image answers whether it configured, and with a sensor that did not, motion_update() is never true, so the motion data are not valid. The register traffic is the same. The rule takes the sensor that identifies and powers down, the only one that configures.

### DV-6: imu_init() is false when the motion sensor does not configure

- Cases: `imu_init:(?!6a:(None|0):)[0-9a-f]{2}:\w+:[0-9a-f=,]*`
- Reference: `\(1 \((\((write|read|delay)( \d+)+\) ?)+\)\)`
- Image: `\(0 \((\((write|read|delay)( \d+)+\) ?)+\)\)`
- Commit: `3da47d3`
- Why: As DV-5, for a sensor that is missing, has another identity or does not power down.

### DV-7: a version 5 to 9 layer past the limits of an expanded layer is refused

- Cases: `load:v[5-9] (?:[67] bindings|(?:33|40) activators|(?:17|20) macros|rich [1-4], .* \((?:bindings|activators|macros)\))`
- Reference: `\(0 [0-9a-f]{8}\)`
- Image: `\(5 (?:49827b0d|2954067c)\)`
- Commit: `4930728`
- Why: An activator with more than five bindings, a layer with more than 32 activators or more than 16 macros: the factory loader loads the blob anyway and reads past what it expanded. It keeps five bindings and then marks the events of all of them, taking the ones past the five from the activators after it; it expands 32 activators and reads the macros and the zones from where the 33rd starts; it expands 16 macros and reads the zones from inside the 17th. What it then runs depends on bytes read as something they are not, and with more bindings than the five it holds the engine walks into the next activator. This image refuses such a blob whole, as version 10 does in both images, and keeps the mapping it had.

### DV-8: from flash, a version 5 to 9 layer past the limits of an expanded layer is refused

- Cases: `flash:v[5-9] (?:6 bindings|33 activators|17 macros)`
- Reference: `\(0 \(32 5aa5a3010005[0-9a-f]{54}\) \(\) [0-9a-f]{8} \(\)\)`
- Image: `\(0 \(32 5aa5a3010005[0-9a-f]{54}\) \(mbx Mp RlFail load\) 2954067c \(\)\)`
- Commit: `4930728`
- Why: As DV-7, for a record the cache finds in flash at boot: the cache accepts it in both images, and this image's engine refuses it, traces the failed load and runs no mapping.

### DV-9: from the host, a version 5 to 9 layer past the limits of an expanded layer is refused

- Cases: `upload:v[5-9] (?:6 bindings|33 activators|17 macros)`
- Reference: `\(\(\(32 5aa5a40000[0-9a-f]{56}\) [0-9a-f]{8} \(32 5aa5a40200[0-9a-f]{56}\)\) \(32 5aa5a30100[0-9a-f]{56}\) \(mbx U A4full r%u len=%u\) [0-9a-f]{8} \(set dev_map_0 \d+ [0-9a-f]{8}\)\)`
- Image: `\(\(\(32 5aa5a40000[0-9a-f]{56}\) [0-9a-f]{8} \(32 5aa5a40200[0-9a-f]{56}\)\) \(32 5aa5a30100[0-9a-f]{56}\) \(mbx U A4full r%u len=%u mbx Mp RlFail load\) 2954067c \(set dev_map_0 \d+ [0-9a-f]{8}\)\)`
- Commit: `4930728`
- Why: As DV-7, for a record the host sends with PROFILE_WRITE. The cache accepts it, answers OK and writes it to flash in both images; this image's engine then refuses it, traces the failed load and keeps the mapping it had.

### DV-10: a version 5 to 9 macro of more than 32 steps leaves the mapping as it was

- Cases: `load:v[5-9] (?:(?:33|40) steps|rich [1-4], .* \(steps\))`
- Reference: `\(5 [0-9a-f]{8}\)`
- Image: `\(5 (?:49827b0d|2954067c)\)`
- Commit: `4930728`
- Why: Both images refuse the blob. The factory loader has by then replaced the live configuration and expanded the activators of the layer, and the engine runs with that half-loaded mapping afterwards. This image checks the whole blob before it changes anything and keeps the mapping it had.

### DV-11: from flash, a version 5 to 9 macro of more than 32 steps leaves no mapping

- Cases: `flash:v[5-9] 33 steps`
- Reference: `\(0 \(32 5aa5a3010005[0-9a-f]{54}\) \(mbx Mp RlFail load\) [0-9a-f]{8} \(\)\)`
- Image: `\(0 \(32 5aa5a3010005[0-9a-f]{54}\) \(mbx Mp RlFail load\) 2954067c \(\)\)`
- Commit: `4930728`
- Why: As DV-10, for a record the cache finds in flash at boot: the factory engine runs the half-loaded mapping, this one none.

### DV-12: from the host, a version 5 to 9 macro of more than 32 steps leaves the mapping as it was

- Cases: `upload:v[5-9] 33 steps`
- Reference: `\(\(\(32 5aa5a40000[0-9a-f]{56}\) [0-9a-f]{8} \(32 5aa5a40200[0-9a-f]{56}\)\) \(32 5aa5a30100[0-9a-f]{56}\) \(mbx U A4full r%u len=%u mbx Mp RlFail load\) [0-9a-f]{8} \(set dev_map_0 \d+ [0-9a-f]{8}\)\)`
- Image: `\(\(\(32 5aa5a40000[0-9a-f]{56}\) [0-9a-f]{8} \(32 5aa5a40200[0-9a-f]{56}\)\) \(32 5aa5a30100[0-9a-f]{56}\) \(mbx U A4full r%u len=%u mbx Mp RlFail load\) 2954067c \(set dev_map_0 \d+ [0-9a-f]{8}\)\)`
- Commit: `4930728`
- Why: As DV-10, for a record the host sends with PROFILE_WRITE: the factory engine runs the half-loaded mapping after the failed load, this one keeps the mapping it had.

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
