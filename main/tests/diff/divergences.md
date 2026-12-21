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
