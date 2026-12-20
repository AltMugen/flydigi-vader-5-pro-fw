"""Names of this image that the reference image has under another name.

A name not listed here is looked up under the same name in both images. A
pair says that the two functions take the same arguments and answer the same
way at their boundary, not only that one was renamed into the other: a
function whose signature changed is compared through its caller instead.
harness.Pair checks that both names of every pair exist.

The reference image has its symbols from the tag main-reconstruction-v1, so
its names are those of that tag. `git log -S'<old name>' -- main/` finds the
commit that renamed a function. /opt/vader/fmatch.py pairs functions by their
code and is only a hint: it pairs small functions whose code happens to match
as well.

Each test file adds its pairs in a section of its own, headed by its name:

    # test_diff_<suite>.py
    RENAMED.update({
        "name_here": "name_in_reference",
    })
"""

RENAMED = {}

# test_diff_smoke.py: every function it calls has the same name in both.
