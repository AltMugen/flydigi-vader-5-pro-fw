"""Check the edge destinations, literal loads and input guards of both schedules."""

from build import SCHEDULED
from match import ROOT
from tc32_schedule import OPPOSITE, SCHEDULES, read, schedule


def check_graph(before, after):
    # Compare execution order, not physical order. The final layout can
    # reverse a conditional and insert a trampoline for a distant target.
    todo = [(0, 0)]
    visited = {}
    while todo:
        i, j = todo.pop()
        if i is None and j is None:
            continue
        if i is None or j is None:
            raise AssertionError("missing successor")
        if i in visited:
            if visited[i] != j:
                raise AssertionError("inconsistent edge")
            continue
        visited[i] = j
        a, b = before[i], after[j]
        if a.ops != b.ops:
            raise AssertionError(("instructions or literals changed", i, j))
        if a.cond == b.cond:
            todo.extend([(a.yes, b.yes), (a.no, b.no)])
        elif OPPOSITE.get(a.cond) == b.cond:
            todo.extend([(a.no, b.yes), (a.yes, b.no)])
        else:
            raise AssertionError(("condition changed", i, j))
    count = sum(x is not None for x in before)
    if len(visited) != count or len(set(visited.values())) != len(after) or count != len(after):
        raise AssertionError("unreachable or duplicate blocks")


def check(unit, name):
    folder = ROOT / "out" / "exact"
    raw = (folder / (unit + ".gcc.s")).read_text()
    built = (folder / (unit + ".scheduled.s")).read_text()
    if schedule(name, raw) != built:
        raise AssertionError("assembly is not reproducible")
    body = raw.split("\n" + name + ":\n")[1].split("\n\t.size")[0]
    graph, stub = read(body)
    apply, _ = SCHEDULES[name]
    result, new_stub = read(apply(graph, stub))
    if stub != new_stub:
        raise AssertionError("indirect target changed")
    check_graph(graph, result)
    # A different callee or literal must stop the pass, not cause the
    # schedule for the previous function to be silently reused.
    for src, dst in [("tjl\t", "tjl\tchanged_"), (".word\t", ".word\tchanged_")]:
        changed = raw.replace(src, dst, 1)
        if changed == raw:
            raise AssertionError("mutation failed")
        try:
            schedule(name, changed)
        except ValueError:
            continue
        raise AssertionError("unexpected input accepted")
    print(f"{name}: {len(result)} blocks, all edges and literals, two negative controls")


if __name__ == "__main__":
    for unit, (name, _) in SCHEDULED.items():
        check(unit, name)
