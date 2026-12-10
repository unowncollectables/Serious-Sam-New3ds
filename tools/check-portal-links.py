#!/usr/bin/env python3
"""Replay native Serious Engine PSLS/PSLE deserialization, independent of GL/3DS.
Usage: python tools/check-portal-links.py /path/to/world.wld [...]
No writes, reserializing, or copyrighted data fixtures. Synthetic A:B:A covers
nonconsecutive repeated and legitimate multi-target portals in both directions.
"""
from collections import Counter, defaultdict
from pathlib import Path
import random
import re
import struct
import sys


def read_edges(data):
    # World metadata and dictionaries may also contain PSLS in arbitrary text.
    # Validate it by version, declared size, exact end marker, and sentinel.
    for match in re.finditer(b"PSLS", data):
        start = match.end()
        if len(data) - start < 12:
            continue
        version, size = struct.unpack_from("<ii", data, start)
        p = start + 8
        end = p + size
        if version != 1 or size < 4 or data[end:end + 4] != b"PSLE":
            continue
        records = []
        while p + 4 <= end:
            sector, = struct.unpack_from("<i", data, p)
            p += 4
            if sector == -1 and p == end:
                return records
            if sector < 0 or p + 4 > end:
                break
            n, = struct.unpack_from("<i", data, p)
            p += 4
            if n < 0 or n > (end - p) // 4:
                break
            records.extend((poly, sector) for poly in struct.unpack_from(f"<{n}i", data, p))
            p += n * 4
    raise ValueError("missing or invalid PSLS data")


def distinct(values):
    return list(dict.fromkeys(values))


def graph(records, skip):
    # Mirrors first-seen scanning of the current polygon's live relation list.
    forward, reverse = defaultdict(list), defaultdict(list)
    for poly, sector in records:
        if skip and sector in forward[poly]:
            continue
        forward[poly].append(sector)
        reverse[sector].append(poly)
    return forward, reverse


def test(records):
    original, candidate = graph(records, False), graph(records, True)
    # Independent oracle: canonical ordered pairs in stream order. Both the forward
    # AND reverse adjacency of the candidate must preserve the first-seen ordering.
    assert graph(distinct(records), False) == candidate
    for old, new in zip(original, candidate):
        assert set(old) == set(new)
        assert all(distinct(old[k]) == new[k] for k in old)
    # Render/collision queries test targets for admission and skip already-seen ones.
    # Check the per-portal visitation order for all-accept, all-reject, initially active
    # targets, plus deterministic arbitrary positive/negative membership; not timed.
    rng = random.Random(20261210)
    all_sectors = sorted(original[1])
    cases = [(set(), set(all_sectors)), (set(), set()), (set(all_sectors), set(all_sectors))]
    cases += [({s for s in all_sectors if rng.randrange(5) == 0},
               {s for s in all_sectors if rng.randrange(2) == 0}) for _ in range(64)]
    for active, accepted in cases:
        for poly, before in original[0].items():
            def visit(xs):
                seen = set(active)
                out = []
                for x in xs:
                    if x not in seen and x in accepted:
                        seen.add(x)
                        out.append(x)
                return out
            assert visit(before) == visit(candidate[0][poly])
    counts = Counter(records)
    repeats = [v for v in counts.values() if v > 1]
    return (len(records), len(counts), len(repeats), max(counts.values(), default=0),
            len(cases), sum(len(v) > 1 for v in candidate[0].values()))


if __name__ == "__main__":
    cases = [("synthetic", [(3, 11), (9, 11), (3, 12), (3, 11), (9, 12), (9, 11)])]
    cases.extend((Path(path).name, read_edges(Path(path).read_bytes())) for path in sys.argv[1:])
    for name, records in cases:
        n, unique, repeat_count, max_reps, nc, multi = test(records)
        print(f"{name}: {n} -> {unique} pairs; {repeat_count} repeated pairs; "
              f"max multiplicity {max_reps}; {multi} genuine multi-target polygons; "
              f"first-seen forward/reverse order and {nc} admission/active cases PASS")
