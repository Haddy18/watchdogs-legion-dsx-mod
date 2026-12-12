"""Find a value in the game memory, step by step, like a small Cheat Engine.

Every command keeps the candidate list in `tools/.scan.npy`.

    python tools/find.py modules
    python tools/find.py scan float 100
    python tools/find.py filter float 63.5
    python tools/find.py filter changed
    python tools/find.py scan int 1
    python tools/find.py list 20
    python tools/find.py reset

`EXE` defaults to watchdogslegion.exe.
"""

import argparse
import json
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

import mem

HERE = os.path.dirname(os.path.abspath(__file__))
STATE = os.path.join(HERE, ".scan.npy")
META = os.path.join(HERE, ".scan.json")
CHUNK = 16 << 20
EXE = os.environ.get("WD_EXE", "watchdogslegion.exe")
DTYPES = {"float": np.float32, "double": np.float64, "int": np.int32,
          "short": np.int16, "byte": np.uint8}


def _load():
    if not os.path.exists(STATE) or not os.path.exists(META):
        return None, None
    meta = json.load(open(META, encoding="utf-8"))
    addrs = np.load(STATE)
    return addrs, meta


def _save(addrs, meta):
    np.save(STATE, np.asarray(addrs, dtype=np.uint64))
    json.dump(meta, open(META, "w", encoding="utf-8"), indent=2)


PAGE = 4096


def _values(proc, addrs, kind):
    """Read one page per group of addresses instead of one call per address."""
    dtype = np.dtype(DTYPES[kind])
    addrs = np.asarray(addrs, dtype=np.uint64)
    result = np.zeros(len(addrs), dtype=dtype)
    if not len(addrs):
        return result
    pages = addrs >> 12
    order = np.argsort(pages, kind="stable")
    sorted_pages = pages[order]
    splits = np.flatnonzero(np.diff(sorted_pages)) + 1
    for group in np.split(order, splits):
        base = int(addrs[group[0]]) >> 12 << 12
        raw = proc.read(base, PAGE)
        if not raw or len(raw) < PAGE:
            continue
        page = np.frombuffer(raw, dtype=dtype)
        offsets = ((addrs[group] - base) // dtype.itemsize).astype(np.int64)
        keep = offsets < len(page)
        result[group[keep]] = page[offsets[keep]]
    return result


def _scan(proc, kind, value, tolerance):
    dtype = np.dtype(DTYPES[kind])
    hits = []
    for base, size, _protect, _kind in proc.regions():
        offset = 0
        while offset < size:
            step = min(CHUNK, size - offset)
            raw = proc.read(base + offset, step)
            offset += step
            if not raw:
                continue
            usable = len(raw) - len(raw) % dtype.itemsize
            if usable <= 0:
                continue
            array = np.frombuffer(raw[:usable], dtype=dtype)
            if kind in ("float", "double"):
                mask = np.isclose(array, value, rtol=0, atol=tolerance, equal_nan=False)
            else:
                mask = array == int(value)
            if mask.any():
                index = np.flatnonzero(mask)
                hits.append(base + (index.astype(np.uint64) * dtype.itemsize))
    if not hits:
        return np.zeros(0, dtype=np.uint64)
    return np.concatenate(hits)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("command", choices=["modules", "regions", "scan", "range", "filter",
                                            "list", "reset", "read"])
    parser.add_argument("args", nargs="*")
    parser.add_argument("--tol", type=float, default=0.01)
    parser.add_argument("--exe", default=EXE)
    options = parser.parse_args()

    pid = mem.find_pid(options.exe)
    if not pid:
        print(f"{options.exe} is not running")
        return 1

    with mem.Process(pid) as proc:
        if options.command == "modules":
            for name, (base, size) in sorted(proc.modules().items()):
                print(f"{base:016X} {size:>10} {name}")
            return 0

        if options.command == "regions":
            total = 0
            for base, size, _p, kind in proc.regions(private_only=False):
                total += size
                print(f"{base:016X} {size:>10} {kind}")
            print(f"total {total / 1024 / 1024:.0f} MB")
            return 0

        if options.command == "reset":
            for path in (STATE, META):
                if os.path.exists(path):
                    os.remove(path)
            print("cleared")
            return 0

        if options.command == "scan":
            kind, value = options.args[0], float(options.args[1])
            if kind not in DTYPES:
                print("kind must be one of", ", ".join(DTYPES))
                return 1
            addrs = _scan(proc, kind, value, options.tol)
            _save(addrs, {"kind": kind, "value": value})
            print(f"{len(addrs)} candidates")
            return 0

        if options.command == "range":
            kind = options.args[0]
            low, high = float(options.args[1]), float(options.args[2])
            if kind not in DTYPES:
                print("kind must be one of", ", ".join(DTYPES))
                return 1
            dtype = np.dtype(DTYPES[kind])
            hits = []
            for base, size, _protect, _kind in proc.regions():
                offset = 0
                while offset < size:
                    step = min(CHUNK, size - offset)
                    raw = proc.read(base + offset, step)
                    offset += step
                    if not raw:
                        continue
                    usable = len(raw) - len(raw) % dtype.itemsize
                    if usable <= 0:
                        continue
                    array = np.frombuffer(raw[:usable], dtype=dtype)
                    mask = (array >= low) & (array <= high) & np.isfinite(array)
                    if mask.any():
                        index = np.flatnonzero(mask)
                        hits.append(base + (index.astype(np.uint64) * dtype.itemsize))
            addrs = np.unique(np.concatenate(hits)) if hits else np.zeros(0, dtype=np.uint64)
            _save(addrs, {"kind": kind, "value": [low, high]})
            print(f"{len(addrs)} candidates")
            return 0

        addrs, meta = _load()
        if addrs is None:
            print("nothing scanned yet")
            return 1
        kind = meta["kind"]

        if options.command == "filter":
            current = _values(proc, addrs, kind)
            if options.args and options.args[0] in ("changed", "unchanged", "increased", "decreased"):
                old = np.asarray(meta.get("last", []), dtype=DTYPES[kind])
                if len(old) != len(addrs):
                    print("need one filter run after the change")
                    return 1
                if options.args[0] == "changed":
                    keep = current != old
                elif options.args[0] == "unchanged":
                    keep = current == old
                elif options.args[0] == "increased":
                    keep = current > old
                else:
                    keep = current < old
            else:
                text = options.args[-1]
                wanted = float(text)
                if kind in ("float", "double"):
                    keep = np.isclose(current, wanted, rtol=0, atol=options.tol)
                else:
                    keep = current == int(wanted)
            addrs, current = addrs[keep], current[keep]
            meta["last"] = current.tolist()
            _save(addrs, meta)
            print(f"{len(addrs)} left")
            return 0

        if options.command == "list":
            count = int(options.args[0]) if options.args else 20
            meta["last"] = _values(proc, addrs, kind).tolist()
            _save(addrs, meta)
            values = _values(proc, addrs, kind)
            for address, value in list(zip(addrs, values))[:count]:
                print(f"{int(address):016X} {value}")
            print(f"{len(addrs)} total")
            return 0

        if options.command == "read":
            address = int(options.args[0], 16)
            raw = proc.read(address, 64)
            print(raw.hex() if raw else "unreadable")
            return 0
    return 0


if __name__ == "__main__":
    sys.exit(main())
