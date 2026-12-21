"""Run check-layers.py over made-up trees, one for each of its rules."""
import contextlib
import importlib.util
import io
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("check_layers", HERE / "check-layers.py")
check_layers = importlib.util.module_from_spec(spec)
spec.loader.exec_module(check_layers)

# A tree that keeps every rule. Each case adds to it or changes a file.
CLEAN = {
    "base/types.h": "#include <stdint.h>\n",
    "base/bytes.h": '#include "base/types.h"\n',
    "startup/vectors.c": '#include "driver/clock.h"\n#include "base/types.h"\n',
    "driver/clock.h": '#include "base/types.h"\n',
    "driver/clock.c": '#include "driver/clock.h"\n#include "startup/vectors.h"\n',
    "driver/spl/conf.h": '#include "stm32f10x.h"\n',
    "input/stick.h": '#include "base/types.h"\n',
    "input/stick.c": '#include "input/stick.h"\n#include "input/filter.h"\n',
    "mapping/engine.c": '#include "mapping/engine.h"\n#include "base/bytes.h"\n',
    "haptics/player.c": '#include "haptics/player.h"\n',
    "lighting/presets.c": '#include "lighting/presets.h"\n',
    "storage/records.c": '#include "storage/records.h"\n#include "driver/clock.h"\n',
    "usb/device.c": '#include "usb/device.h"\n#include "startup/vectors.h"\n#include "base/types.h"\n',
    "profile/cache.h": '#include "mapping/engine.h"\n#include "storage/records.h"\n',
    "profile/cache.c": '#include "profile/cache.h"\n#include "system/state.h"\n',
    "display/icons.h": '#include "system/state.h"\n',
    "display/icons.c": '#include "display/icons.h"\n#include "driver/clock.h"\n',
    "system/state.h": '#include "profile/cache.h"\n#include "input/stick.h"\n',
    "system/state.c": '#include "system/state.h"\n#include "usb/device.h"\n',
    "system/control.h": '#include "system/state.h"\n',
    "system/control.c": '#include "system/control.h"\n#include "display/icons.h"\n'
                        '#include "protocol/command.h"\n#include "profile/cache.h"\n',
    "protocol/command.h": '#include "system/state.h"\n',
    "protocol/command.c": '#include "protocol/command.h"\n#include "lighting/presets.h"\n',
}
CLEAN_EDGES = ["profile/cache.c -> system"]
CLEAN_CONTROL = ["control"]


def findings(changes, app_edges=CLEAN_EDGES, header_exceptions=(), control=CLEAN_CONTROL):
    with tempfile.TemporaryDirectory() as root:
        for name, text in {**CLEAN, **changes}.items():
            path = Path(root, name)
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text, encoding="utf-8")
        return check_layers.check(root, app_edges=list(app_edges),
                                  header_exceptions=list(header_exceptions), control=list(control))


def expect(changes, *expected, **lists):
    found = findings(changes, **lists)
    assert len(found) == len(expected), found
    for line, (start, rule) in zip(found, expected):
        assert line.startswith(start) and rule in line, (line, start, rule)


def check_clean_tree():
    expect({})
    print("A tree that keeps the rules passed")


def check_layer_rules():
    base = check_layers.RULES["base"]
    board = check_layers.RULES["board"]
    core = check_layers.RULES["core"]
    services = check_layers.RULES["services"]
    expect({"base/bytes.h": '#include "base/types.h"\n\n#include "driver/clock.h"\n'},
           ("base/bytes.h:3: includes driver/clock.h:", base))
    expect({"base/bytes.h": '#include "system/state.h"\n'},
           ("base/bytes.h:1: includes system/state.h:", base))
    for target in ("input/stick.h", "storage/records.h", "usb/device.h", "protocol/command.h"):
        expect({"driver/clock.c": f'#include "driver/clock.h"\n#include "{target}"\n'},
               (f"driver/clock.c:2: includes {target}:", board))
    expect({"startup/vectors.c": '#include "system/state.h"\n'},
           ("startup/vectors.c:1: includes system/state.h:", board))
    for target in ("mapping/engine.h", "driver/clock.h", "storage/records.h", "profile/cache.h"):
        expect({"input/stick.c": f'#include "{target}"\n'},
               (f"input/stick.c:1: includes {target}:", core))
    expect({"lighting/presets.h": '#include "haptics/player.h"\n'},
           ("lighting/presets.h:1: includes haptics/player.h:", core))
    for target in ("usb/device.h", "input/stick.h", "system/state.h"):
        expect({"storage/records.c": f'#include "{target}"\n'},
               (f"storage/records.c:1: includes {target}:", services))
    expect({"usb/device.h": '#include "storage/records.h"\n'},
           ("usb/device.h:1: includes storage/records.h:", services))
    print("Base, board, core and service rules passed")


def check_app_headers():
    for directory, own in (("profile", "profile/cache.h"), ("system", "system/state.h")):
        for target in ("display/icons.h", "protocol/command.h"):
            changes = {own: f'#include "base/types.h"\n#include "{target}"\n'}
            expect(changes, (f"{own}:2: includes {target}:",
                             f"the headers of {directory} include nothing of display or protocol"))
            # A recorded exception lets it through, and has to go once the include does.
            edge = f"{own} -> {target.split('/')[0]}"
            expect(changes, header_exceptions=[edge])
            expect({}, ("HEADER_EXCEPTIONS:", f'"{edge}" is gone from the sources; strike it out'),
                   header_exceptions=[edge])
    # The headers of display and protocol are free to include the other three.
    expect({"display/icons.h": '#include "protocol/command.h"\n#include "profile/cache.h"\n',
            "protocol/command.h": '#include "profile/cache.h"\n'})
    print("Limits on the headers of profile and system passed")


def check_app_edges():
    changes = {"display/icons.c": '#include "display/icons.h"\n#include "protocol/command.h"\n'}
    expect(changes, ("display/icons.c:2: includes protocol/command.h:",
                     "a new edge between app directories"))
    edges = sorted(CLEAN_EDGES + ["display/icons.c -> protocol"])
    expect(changes, app_edges=edges)
    # Two includes of one directory are one edge, and both lines are named.
    twice = {"display/icons.c": '#include "protocol/command.h"\n#include "protocol/events.h"\n'}
    expect(twice, app_edges=edges)
    expect(twice, ("display/icons.c:1:", "a new edge"), ("display/icons.c:2:", "a new edge"))
    # An entry outlives its include: the list has to shrink with the code.
    expect({}, ("APP_EDGES:", '"display/icons.c -> protocol" is gone from the sources; strike it out'),
           app_edges=edges)
    expect({"profile/cache.c": '#include "profile/cache.h"\n'},
           ("APP_EDGES:", '"profile/cache.c -> system" is gone'))
    # An edge is a file and a directory: the same directory from another file is new.
    expect({"profile/other.c": '#include "system/state.h"\n'},
           ("profile/other.c:1: includes system/state.h:", "a new edge"))
    # The state in system is what display and protocol are there to use.
    expect({"display/icons.c": '#include "system/state.h"\n',
            "protocol/command.c": '#include "system/state.h"\n'})
    print("New and stale edges between app directories passed")


def check_halves():
    # Nothing but the control includes the control, from its own directory too.
    for name in ("system/state.c", "system/state.h", "display/icons.c", "display/icons.h",
                 "protocol/command.c", "protocol/command.h", "profile/cache.h"):
        expect({name: '#include "base/types.h"\n#include "system/control.h"\n'},
               (f"{name}:2: includes system/control.h:", check_layers.CONTROL_RULE))
    expect({"system/other.c": '#include "system/control.h"\n'}, control=["control", "other"])
    # An entry in the list of edges does not let the state out.
    for target in ("display/icons.h", "protocol/command.h"):
        edge = f"system/state.c -> {target.split('/')[0]}"
        expect({"system/state.c": f'#include "{target}"\n'},
               (f"system/state.c:1: includes {target}:", check_layers.STATE_RULE),
               ("APP_EDGES:", f'"{edge}" is gone'), app_edges=CLEAN_EDGES + [edge])
    # The control's headers keep the limit of the directory, and a module of
    # the same name elsewhere is not the control.
    expect({"system/control.h": '#include "display/icons.h"\n'},
           ("system/control.h:1: includes display/icons.h:", "the headers of system"))
    expect({"protocol/command.c": '#include "input/control.h"\n'})
    expect({}, ("CONTROL:", '"other" is gone from the sources; strike it out'),
           control=["control", "other"])
    print("The state and the control of system passed")


def check_lists_and_parsing():
    expect({}, ("APP_EDGES:", "sorted"), app_edges=CLEAN_EDGES * 2)
    expect({"protocol/command.c": '#include "display/icons.h"\n#include "profile/cache.h"\n'},
           ("APP_EDGES:", "sorted"),
           app_edges=["protocol/command.c -> profile", "protocol/command.c -> display"] + CLEAN_EDGES)
    # Includes in comments do not count, and the lines after a comment keep their numbers.
    expect({"input/stick.c": '/* #include "driver/clock.h"\n   more */\n// #include "usb/device.h"\n'
                             '  #  include "mapping/engine.h" /* why */\n'},
           ("input/stick.c:4: includes mapping/engine.h:", check_layers.RULES["core"]))
    expect({"input/stick.c": '#include "tests/layout.h"\n'},
           ("input/stick.c:1: includes tests/layout.h:", "tests is a directory of no layer"))
    # A file below a layer directory belongs to that directory.
    expect({"driver/spl/conf.h": '#include "usb/device.h"\n'},
           ("driver/spl/conf.h:1: includes usb/device.h:", check_layers.RULES["board"]))
    print("Order of the lists, comments and subdirectories passed")


def check_command_line():
    with tempfile.TemporaryDirectory() as root:
        Path(root, "base").mkdir()
        Path(root, "base/types.h").write_text('#include "base/bytes.h"\n', encoding="utf-8")
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            status = check_layers.main([root])
        # None of the real tree's files exist here, so every entry is stale.
        assert status == 1
        lines = output.getvalue().splitlines()
        listed = check_layers.CONTROL + check_layers.HEADER_EXCEPTIONS + check_layers.APP_EDGES
        assert len(lines) == len(listed) + 1
        assert lines[-1] == f"check-layers: {len(lines) - 1} finding(s)"

        Path(root, "base/types.h").write_text('#include "usb/device.h"\n', encoding="utf-8")
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            assert check_layers.main([root]) == 1
        assert output.getvalue().startswith("base/types.h:1: includes usb/device.h: ")
    print("Exit status and output of the command passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    check_clean_tree()
    check_layer_rules()
    check_app_headers()
    check_app_edges()
    check_halves()
    check_lists_and_parsing()
    check_command_line()
