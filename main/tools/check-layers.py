"""Check the rules of "Layers" in main/README.md against the #include lines.

    python check-layers.py [directory]    the default is main/

Reads every .c and .h under the directories named in LAYERS and takes each
#include "dir/name.h" as the file's directory reaching for dir. Prints
file:line and the rule for each include that breaks one, and exits with 1 if
there was any. The rules are the tables below; the code only applies them.
"""
import re
import sys
from pathlib import Path

# The layers from the bottom up and the directories of each.
LAYERS = {
    "base": ["base"],
    "board": ["startup", "driver"],
    "core": ["input", "mapping", "haptics", "lighting"],
    "services": ["storage", "usb"],
    "app": ["profile", "display", "system", "protocol"],
}

# The layers a file may include from. Its own directory is always allowed, so
# a layer that names itself here lets its directories include each other.
MAY_INCLUDE = {
    "base": [],
    "board": ["base", "board"],
    "core": ["base"],
    "services": ["base", "board"],
    "app": ["base", "board", "core", "services", "app"],
}

# How the README words what MAY_INCLUDE leaves a layer.
RULES = {
    "base": "base includes none of the others",
    "board": "a board file includes base and board files",
    "core": "a core directory includes nothing but itself and base",
    "services": "a service includes itself, base and the board, not the other service",
    "app": "the app layer includes every layer",
}

# system/ holds two halves of the app layer: the state everyone reads, and the
# control that calls everyone. These are the modules of the control, by base
# name. Any other file of system/ is state, a new one too.
CONTROL = [
    "battery_state",
    "boot",
    "calibration_port",
    "factory_test",
    "input_step",
    "link_watch",
    "main",
    "mode_switch",
    "power_requests",
    "power_state",
    "protocol_port",
    "scheduler",
    "service_sequence",
    "settings_port",
    "shortcut_actions",
    "sleep",
    "sleep_policy",
    "stage_change",
    "state",
    "state_select",
    "transitions",
]

# What the state includes nothing of, besides the control.
STATE_AVOIDS = ["display", "protocol"]

CONTROL_RULE = "only the control half of system includes the control"
STATE_RULE = "the state half of system includes nothing of display or protocol"

# The app directories a .c file may include from without an entry in APP_EDGES.
# A control file may include from all of them.
APP_MAY_INCLUDE = {
    "profile": [],
    "display": ["system"],
    "system": [],
    "protocol": ["system"],
}

# App directories whose headers include nothing of the directories listed.
HEADERS_AVOID = {
    "profile": ["display", "protocol"],
    "system": ["display", "protocol"],
}

# Headers that break HEADERS_AVOID today, as "file -> directory". Sorted. The
# README says there are none; an entry here is a fact that differs from it.
HEADER_EXCEPTIONS = [
]

# The app's other .c files that include another app directory today, as
# "file -> directory". Sorted. The list only gets shorter: an edge that is not
# here fails the check, and so does an entry whose edge is gone, until it is
# struck out.
APP_EDGES = [
    "display/dock_state.c -> protocol",
    "display/indication.c -> profile",
    "display/link.c -> protocol",
    "profile/defaults.c -> system",
    "profile/records.c -> system",
    "protocol/companion.c -> display",
    "protocol/dock.c -> display",
    "protocol/injection.c -> display",
    "protocol/injection.c -> profile",
    "protocol/profiles.c -> profile",
    "protocol/snapshot.c -> display",
    "system/live_records.c -> profile",
    "system/local_edit.c -> profile",
    "system/record_reads.c -> profile",
    "system/settings.c -> profile",
    "system/write_queue.c -> profile",
]

INCLUDE = re.compile(r'^[ \t]*#[ \t]*include[ \t]+"([^"]+)"', re.MULTILINE)
COMMENT = re.compile(r"/\*.*?\*/|//[^\n]*", re.DOTALL)


def layer_of(directory, layers):
    for layer, directories in layers.items():
        if directory in directories:
            return layer
    return None


def includes(text):
    """Yield (line, path) of each quoted include outside a comment."""
    # A comment gives way to its line breaks, so that line numbers hold.
    text = COMMENT.sub(lambda found: "\n" * found.group().count("\n"), text)
    for found in INCLUDE.finditer(text):
        yield text.count("\n", 0, found.start(1)) + 1, found.group(1)


def is_control(name, control):
    """Whether a path below main/ belongs to the control half of system/."""
    directory, _, rest = name.partition("/")
    return directory == "system" and rest.rsplit(".", 1)[0] in control


def sources(root, layers):
    for directories in layers.values():
        for directory in directories:
            for path in sorted((root / directory).rglob("*.[ch]")):
                yield directory, path.relative_to(root).as_posix(), path


def check(root, layers=None, may_include=None, headers_avoid=None,
          header_exceptions=None, app_edges=None, control=None):
    """Return the findings for the tree at root, one line each."""
    layers = LAYERS if layers is None else layers
    may_include = MAY_INCLUDE if may_include is None else may_include
    headers_avoid = HEADERS_AVOID if headers_avoid is None else headers_avoid
    header_exceptions = HEADER_EXCEPTIONS if header_exceptions is None else header_exceptions
    app_edges = APP_EDGES if app_edges is None else app_edges
    control = CONTROL if control is None else control

    findings = []
    seen_exceptions, seen_edges, seen_control = set(), set(), set()
    for name, entries in (("CONTROL", control), ("HEADER_EXCEPTIONS", header_exceptions),
                          ("APP_EDGES", app_edges)):
        if list(entries) != sorted(set(entries)):
            findings.append(f"{name}: keep the entries sorted and without repeats")

    for directory, name, path in sources(Path(root), layers):
        layer = layer_of(directory, layers)
        controls = is_control(name, control)
        if controls:
            seen_control.add(path.stem)
        for line, included in includes(path.read_text(encoding="utf-8", errors="replace")):
            target = included.split("/")[0]
            where = f"{name}:{line}: includes {included}:"
            if layer == "app" and is_control(included, control) and not controls:
                findings.append(f"{where} {CONTROL_RULE}")
                continue
            if "/" not in included or target == directory:
                # Whether an include carries its directory is convention 2,
                # not a layer rule; one without a directory names no layer.
                continue
            target_layer = layer_of(target, layers)
            if target_layer is None:
                findings.append(f"{where} {target} is a directory of no layer")
                continue
            if target_layer not in may_include[layer]:
                findings.append(f"{where} {RULES[layer]}")
                continue
            if layer != "app" or target_layer != "app":
                continue
            edge = f"{name} -> {target}"
            if name.endswith(".h"):
                if target in headers_avoid.get(directory, []):
                    if edge in header_exceptions:
                        seen_exceptions.add(edge)
                    else:
                        findings.append(f"{where} the headers of {directory} include nothing "
                                        f"of {' or '.join(headers_avoid[directory])}")
            elif controls or target in APP_MAY_INCLUDE[directory]:
                continue
            elif directory == "system" and target in STATE_AVOIDS:
                findings.append(f"{where} {STATE_RULE}")
            elif edge in app_edges:
                seen_edges.add(edge)
            else:
                findings.append(f"{where} a new edge between app directories; "
                                f"APP_EDGES only gets shorter")

    for module in sorted(set(control) - seen_control):
        findings.append(f"CONTROL: \"{module}\" is gone from the sources; strike it out")
    for edge in sorted(set(header_exceptions) - seen_exceptions):
        findings.append(f"HEADER_EXCEPTIONS: \"{edge}\" is gone from the sources; strike it out")
    for edge in sorted(set(app_edges) - seen_edges):
        findings.append(f"APP_EDGES: \"{edge}\" is gone from the sources; strike it out")
    return findings


def main(arguments):
    root = Path(arguments[0]) if arguments else Path(__file__).resolve().parent.parent
    findings = check(root)
    for finding in findings:
        print(finding)
    if findings:
        print(f"check-layers: {len(findings)} finding(s)")
    return 1 if findings else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
