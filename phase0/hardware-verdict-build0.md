# Build 0 hardware verdict — Nate, Dec 3, 2026 (his build0.log, both runs)

**178 MB CONFIRMED — memory target settled (decision D-C closed).**
- BUILD0-178: APPMEMALLOC limit = 186,646,528 B (178.0 MiB exactly — RSF took);
  data dir open, SE1_10b.gro found (2,783,834 B), NDSP ok, READY in 279 ms,
  START at 71,404 ms (process alive after the HOME suspend), EXIT clean.
- MEMPROBE-A-124 (control, run first): limit = 130,023,424 B (124.0 MiB exactly),
  same clean run, EXIT clean at 12,195 ms.
- Both: heap overrides 16/8 MiB applied, LINEAR-FREE 6.5 MiB after init.
- Verdict: build the engine on the 178 MB profile. No fallback to 124 needed.
