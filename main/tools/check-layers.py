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
    "app": "the app layer includes everything",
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

# The app's .c files that include another app directory today, as
# "file -> directory". Sorted. The list only gets shorter: an edge that is not
# here fails the check, and so does an entry whose edge is gone, until it is
# struck out.
APP_EDGES = [
    "display/board_client.c -> system",
    "display/board_output.c -> system",
    "display/board_pairing.c -> system",
    "display/display.c -> system",
    "display/dock_state.c -> protocol",
    "display/indication.c -> profile",
    "display/indication.c -> system",
    "display/link.c -> protocol",
    "display/link.c -> system",
    "profile/defaults.c -> system",
    "profile/records.c -> system",
    "protocol/companion.c -> display",
    "protocol/companion.c -> system",
    "protocol/control_claim.c -> system",
    "protocol/diagnostic_commands.c -> system",
    "protocol/dock.c -> display",
    "protocol/dock.c -> system",
    "protocol/factory_commands.c -> system",
    "protocol/info_commands.c -> system",
    "protocol/injection.c -> display",
    "protocol/injection.c -> profile",
    "protocol/injection.c -> system",
    "protocol/option_commands.c -> system",
    "protocol/power_commands.c -> system",
    "protocol/profile_upload.c -> system",
    "protocol/profiles.c -> profile",
    "protocol/profiles.c -> system",
    "protocol/protocol.c -> system",
    "protocol/radio_commands.c -> system",
    "protocol/record_transfer.c -> system",
    "protocol/reports.c -> system",
    "protocol/rumble.c -> system",
    "protocol/signals.c -> system",
    "protocol/snapshot.c -> display",
    "protocol/snapshot.c -> system",
    "protocol/trace.c -> system",
    "protocol/transport.c -> system",
    "system/boot.c -> display",
    "system/boot.c -> protocol",
    "system/calibration_port.c -> display",
    "system/calibration_port.c -> protocol",
    "system/factory_test.c -> display",
    "system/link_watch.c -> protocol",
    "system/live_records.c -> display",
    "system/live_records.c -> profile",
    "system/live_records.c -> protocol",
    "system/local_edit.c -> profile",
    "system/local_edit.c -> protocol",
    "system/mode_switch.c -> display",
    "system/power_requests.c -> protocol",
    "system/record_reads.c -> profile",
    "system/scheduler.c -> display",
    "system/scheduler.c -> protocol",
    "system/service_sequence.c -> display",
    "system/service_sequence.c -> protocol",
    "system/settings.c -> display",
    "system/settings.c -> profile",
    "system/settings.c -> protocol",
    "system/shortcut_actions.c -> display",
    "system/shortcut_actions.c -> protocol",
    "system/sleep.c -> display",
    "system/state.c -> display",
    "system/transitions.c -> display",
    "system/transitions.c -> protocol",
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


def sources(root, layers):
    for directories in layers.values():
        for directory in directories:
            for path in sorted((root / directory).rglob("*.[ch]")):
                yield directory, path.relative_to(root).as_posix(), path


def check(root, layers=None, may_include=None, headers_avoid=None,
          header_exceptions=None, app_edges=None):
    """Return the findings for the tree at root, one line each."""
    layers = LAYERS if layers is None else layers
    may_include = MAY_INCLUDE if may_include is None else may_include
    headers_avoid = HEADERS_AVOID if headers_avoid is None else headers_avoid
    header_exceptions = HEADER_EXCEPTIONS if header_exceptions is None else header_exceptions
    app_edges = APP_EDGES if app_edges is None else app_edges

    findings = []
    seen_exceptions, seen_edges = set(), set()
    for name, entries in (("HEADER_EXCEPTIONS", header_exceptions), ("APP_EDGES", app_edges)):
        if list(entries) != sorted(set(entries)):
            findings.append(f"{name}: keep the entries sorted and without repeats")

    for directory, name, path in sources(Path(root), layers):
        layer = layer_of(directory, layers)
        for line, included in includes(path.read_text(encoding="utf-8", errors="replace")):
            target = included.split("/")[0]
            if "/" not in included or target == directory:
                # Whether an include carries its directory is convention 2,
                # not a layer rule; one without a directory names no layer.
                continue
            target_layer = layer_of(target, layers)
            where = f"{name}:{line}: includes {included}:"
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
            elif edge in app_edges:
                seen_edges.add(edge)
            else:
                findings.append(f"{where} a new edge between app directories; "
                                f"APP_EDGES only gets shorter")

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
