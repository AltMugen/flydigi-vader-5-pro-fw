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

The pairs are grouped by the test file that needs them, under a comment
with its name. A test file that adds a call to a renamed function adds the
pair here, in its own group.
"""

RENAMED = {
    # test_diff_radio.py
    # Takes the radio version that receive_frame() saw and sends one queued
    # frame. The reference's elapsed argument is not read.
    "transport_update": "reports_update",
    # Writes every pending record to flash now. The reference's also hands a
    # changed mapping cache to its writer, which no case here changes.
    "write_queue_flush": "flush_changes",

    # test_diff_input.py: the same functions under the names of the
    # reference.
    "expand_gyro_curve": "expand_motion_curve",
    "set_gyro_curve": "setup_motion_curve",
    "spi_exchange": "spi_command",
    "player_init": "effects_init",
    "player_load": "load_effect",
    "player_latch": "trigger_engaged",
    "player_reset": "reset_effect",
    "player_select": "select_effect",
}

# test_diff_smoke.py, test_diff_commands.py and test_diff_profiles.py call
# every function under the same name in both images.
