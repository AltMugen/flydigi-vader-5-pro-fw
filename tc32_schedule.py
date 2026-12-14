"""Final scheduling of two GCC 4.5.1 TC32 functions before assembly.

All operations, comparisons, calls, addresses and literals come from GCC -S.
Schedules use zero-based block indices in compiler order. Only accept the
audited graph for each schedule. Never guess if a compiler pass changes it.
No firmware, object, map or hand-written assembly is input to this module.
"""

import hashlib
import re
from collections import Counter
from dataclasses import dataclass
from itertools import pairwise

OPPOSITE = {}
for a, b in [("eq", "ne"), ("cc", "cs"), ("ls", "hi"), ("mi", "pl"), ("ge", "lt"), ("gt", "le")]:
    OPPOSITE[a] = b
    OPPOSITE[b] = a


@dataclass
class Block:
    ops: list
    cond: str = ""
    yes: int | None = None
    no: int | None = None


def blocks(lines):
    labels = {}
    body = []
    heads = {0}
    for s in lines:
        if s.endswith(":"):
            labels[s[:-1]] = len(body)
        elif s.startswith("t"):
            if s.startswith("tjex"):
                continue
            body.append(s)

    def jump(s):
        return s.split()[0].startswith("tj") and not s.startswith("tjl ")

    for i, s in enumerate(body):
        if jump(s):
            heads.add(labels[s.split()[1]])
        if jump(s) or s.startswith("tpop") and "pc" in s:
            heads.add(i + 1)
    heads = sorted(heads)
    if heads[-1] != len(body):
        raise ValueError(body[-1])
    bins = {}
    for a, b in pairwise(heads):
        v = Block(body[a:b])
        s = v.ops[-1]
        if jump(s):
            cond, dst = v.ops.pop().split()
            v.cond = cond[2:]
            v.yes = labels[dst]
            if v.cond:
                v.no = b
        elif "pc" not in s:
            v.yes = b
        bins[a] = v
    for v in bins.values():
        for attr in ["yes", "no"]:
            d = getattr(v, attr)
            seen = set()
            while d is not None and not bins[d].ops:
                if d in seen or bins[d].cond:
                    raise ValueError("unexpected trampoline")
                seen.add(d)
                d = bins[d].yes
            setattr(v, attr, d)
    bins = {k: v for k, v in bins.items() if v.ops}
    # Drop fallthrough boundaries with only one predecessor.
    while True:
        pred = Counter(j for v in bins.values() for j in (v.yes, v.no))
        ready = next(
            (
                v
                for v in bins.values()
                if not v.cond and v.yes is not None and pred[v.yes] == 1 and v.yes != 0
            ),
            None,
        )
        if not ready:
            break
        dest = bins.pop(ready.yes)
        ready.ops.extend(dest.ops)
        ready.cond, ready.yes, ready.no = dest.cond, dest.yes, dest.no
    renumber = {k: i for i, k in enumerate(bins)}
    for v in bins.values():
        v.yes = renumber.get(v.yes)
        v.no = renumber.get(v.no)
    return list(bins.values())


def read(body):
    """Read one GCC function and resolve its PC-relative literal references."""
    literals = {}
    rows = []
    label = None
    stub = None
    for line in body.splitlines():
        op = " ".join(line.split("@")[0].split())
        if not op or op.startswith(".align"):
            continue
        if op.endswith(":"):
            label = op[:-1]
            offset = 0
        elif op.startswith(".word "):
            literals[label + ("+" + str(offset) if offset else "")] = op.split(" ", 1)[1]
            offset += 4
            continue
        elif op.startswith("tjex "):
            if stub:
                raise ValueError("multiple indirect call stubs")
            stub = op
        elif not op.startswith("t"):
            raise ValueError(op)
        rows.append(op)
    out = []
    for op in rows:
        if op.startswith("tloadr ") and ", ." in op:
            a, b = op.split(", ")
            op = a + ", =" + literals[b]
        if op.startswith("tjl ."):
            if not stub or rows[rows.index(op.split()[1] + ":") + 1] != stub:
                raise ValueError(op)
            op = "tjl .Lindirect"
        out.append(op)
    return blocks(out), stub


def reverse(block):
    block.cond = OPPOSITE[block.cond]
    block.yes, block.no = block.no, block.yes


def merge(graph, src, dst):
    """Fold identical tails, including a comparison with reversed fallthrough."""
    a, b = graph[src], graph[dst]
    if a != b and a.cond:
        reverse(a)
    if a != b:
        raise ValueError("tails differ")
    for block in graph:
        if block.yes == src:
            block.yes = dst
        if block.no == src:
            block.no = dst
    graph[src] = None


def layout(g, order, split, stub, long=()):
    """Select fallthroughs, rebuild literal pools, relax branches to a fixed point."""
    if order[0] != 0 or sorted(order) != [i for i, v in enumerate(g) if v]:
        raise ValueError("bad schedule")
    for i, nxt in zip(order, order[1:] + [None]):
        b = g[i]
        if b.cond and b.yes == nxt:
            reverse(b)

    def assemble(expand):
        output = []
        symbols = {}
        pc = 0
        jumps = []
        pool = {}

        def ins(s):
            nonlocal pc
            output.append("\t" + s)
            pc += 4 if s.startswith(("tjl ", ".word ")) else 2

        def mark(label):
            symbols[label] = pc
            output.append(label + ":")

        def literal_pool():
            nonlocal pc
            output.append("\t.align 2")
            pc = (pc + 3) & ~3
            for value, label in pool.items():
                mark(label)
                ins(".word " + value)
            pool.clear()

        for i, nxt in zip(order, order[1:] + [None]):
            b = g[i]
            mark(f".LB{i}")
            for op in b.ops:
                if ", =" in op:
                    prefix, value = op.split(", =")
                    op = prefix + ", " + pool.setdefault(value, f".LK{pc}")
                ins(op)
            if b.cond:
                target = f".LB{b.yes}"
                if i in expand:
                    ins("tj" + OPPOSITE[b.cond] + f" .Lskip{i}")
                    ins("tj " + target)
                    mark(f".Lskip{i}")
                else:
                    jumps.append((pc, target, i))
                    ins("tj" + b.cond + " " + target)
            fall = b.no if b.cond else b.yes
            if fall is not None and fall != nxt:
                ins(f"tj .LB{fall}")
            if i == split:
                if fall == nxt:
                    raise ValueError("fallthrough into constants")
                literal_pool()
        literal_pool()
        if stub:
            mark(".Lindirect")
            ins(stub)
        far = {i for pc, target, i in jumps if not -250 <= symbols[target] - pc <= 256}
        return "\n".join(output) + "\n", far

    expand = set(long)
    while True:
        text, far = assemble(expand)
        if not far:
            return text
        expand.update(far)


def cycle(g, stub):
    # Merge the duplicated mode test after the EMI and radio paths.
    # Block 42 has two distant successors. Choose the fallthrough trampoline
    # before expanding its branch. The first pool cuts across the edge from 38.
    merge(g, 45, 23)
    order = [
        *range(29),
        64,
        66,
        67,
        29,
        30,
        31,
        65,
        32,
        33,
        34,
        35,
        36,
        37,
        42,
        43,
        44,
        54,
        55,
        63,
        68,
        49,
        50,
        38,
        39,
        40,
        51,
        52,
        53,
        41,
        46,
        47,
        48,
        *range(56, 63),
    ]
    reverse(g[42])
    return layout(g, order, 53, stub, (38,))


def rename(ops, a, b):
    if any(re.search(r"\b" + b + r"\b", op) for op in ops):
        raise ValueError("register already in use")
    return [re.sub(r"\b" + a + r"\b", b, op) for op in ops]


def swap_compare(b):
    op, a, c = b.ops[-1].replace(",", "").split()
    if op != "tcmp" or not c.startswith("r"):
        raise ValueError(op)
    b.cond = {"ne": "ne", "eq": "eq", "cc": "hi", "hi": "cc", "ls": "cs", "cs": "ls"}[b.cond]
    b.ops[-1] = op + " " + c + ", " + a


def update(g, stub):
    # The two byte loads that form the little-endian index are independent.
    # None of the register changes below are live across a call. Refer to the
    # saved *.gcc.s and *.scheduled.s for the two sides of each transformation.
    h = g[0].ops
    h.insert(8, h.pop(10))
    # Sink an invariant stack spill into the nonempty loop preheader.
    a, b = g[5].ops, g[6].ops
    b[-1:-1] = rename(a[6:9], "r2", "r3")
    del a[6:9]
    # Advance the packet pointer after zero-extension of the loop counter.
    h = g[8].ops
    h.insert(5, h.pop(2))
    for k in (11, 12):
        h = g[k].ops
        h[:2] = rename(h[:2], "r2", "r1")
    for k in (24, 31):
        g[k].ops = rename(g[k].ops, "r1", "r2")
    h = g[22].ops
    h[-2:] = rename(h[-2:], "r2", "r3")
    for i in (19, 25):
        swap_compare(g[i])
    # Both ERR_IMAGE_SIZE exits set the same status and return value.
    # r1/r2 are dead on the common epilogue. Share the nearest copy of
    # each tail after validating identity modulo the temporary register.
    if (
        rename(g[26].ops, "r2", "r1") != g[30].ops
        or g[26].yes != g[30].yes
        or g[26].cond
        or g[30].cond
    ):
        raise ValueError("tail mismatch")
    for i in (19, 37):
        g[i].yes = {26: 30, 30: 26}[g[i].yes]
    order = [*range(24), 25, 26, 27, 32, 33, 24, 34, 35, 36, 28, 29, 37, 30, 31, 39, 38]
    return layout(g, order, None, stub)


def signature(graph, stub):
    data = [(v.ops, v.cond, v.yes, v.no) for v in graph]
    return hashlib.sha256(repr((data, stub)).encode("ascii")).hexdigest()


# Digests check the input to each schedule. They do not specify any
# bytes of the output. Re-audit the block numbers and liveness after edits.
SCHEDULES = {
    "run_cycle": (cycle, "a944e2a95e98200e190e0bcc00d1eda7d9d67c0a831d890c3ab8bc527fb77faf"),
    "update_request": (update, "0495aa8215824dc0d4cbbb22f7cf285203234e8725eef86fe84dae24f2a7e04d"),
}


def schedule(name, assembly):
    prefix, marker, rest = assembly.partition("\n" + name + ":\n")
    body, size, footer = rest.partition("\n\t.size")
    if not marker or not size or not footer.strip().startswith(name + ","):
        raise ValueError("unexpected compiler output for " + name)
    graph, stub = read(body)
    apply, expected = SCHEDULES[name]
    if signature(graph, stub) != expected:
        raise ValueError("GCC output changed for " + name + "; review the schedule before use")
    return prefix + marker + apply(graph, stub) + size + footer
