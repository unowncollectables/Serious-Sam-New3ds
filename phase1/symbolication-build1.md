# Sam Build 1 — dump symbolication (dumps 17/18 vs the ssam-tfe ELF)

Executed Dec 3, 2026 under Nate's explicit go-ahead ("Yes — build and
push Sam Build 2"). Method: `arm-none-eabi-addr2line`/`objdump` against
`phase1/build1/engine-build/ssam-tfe` (ELF 32-bit ARM, debug_info, not
stripped; .text VMA 0x00100000 = the 3DS load base, so runtime
addresses resolve directly).

## Result — the fault is identified exactly

| Dump value | Resolves to |
|------------|-------------|
| PC 0x0022EEC8 | `SDL_main` + 0x10 — the instruction `ldr r2, [r1]` |
| LR 0x003DD624 | `main`, `tools/SDL2-src/src/main/n3ds/SDL_n3ds_main.c:41` — the `result = SDL_main(argc, argv);` call |
| r6 (= saved argc) | 0 |
| r1 (= argv) | 0x00000000 (NULL) |

Disassembly at the fault (ELF offsets = runtime addresses):

```
0022eeb8 <SDL_main>:            ; the engine's main(), renamed by SDL
  22eeb8: push {r4, r5, r6, r7, r8, lr}
  22eec0: mov  r6, r0           ; r6 = argc  (= 0 in the dump)
  22eec8: ldr  r2, [r1]         ; <<< FAULT: r2 = argv[0], argv == NULL
  22eedc: str  r2, [r3, #48]    ; argv0 = argv[0]
  22eee0: bl   StringDuplicate
```

Source truth (`Sources/SeriousSam/SeriousSam.cpp`, stock lines
1687–1695, the first lines of `main()`):

```c
  argv0 = argv[0];              // <<< dereferences argv unconditionally

  CTString cmdLine;
  for (int i = 1; i < argc; i++) { ... }
```

## Conclusion

**Root cause = ranked cause #3 in crash-analysis-build1.md, proven, not
hypothesised.** SDL's n3ds `main()` (SDL_n3ds_main.c:41) passes its own
`argc`/`argv` straight through to the engine's `SDL_main`. Under a CIA
launch, libctru hands `main()` **argc == 0, argv == NULL** (argv is only
fabricated for argument-carrying .3dsx launches). The engine's first
statement, `argv0 = argv[0]`, dereferences NULL → data abort,
"Translation fault, Section" at address 0 — before SDL_Init, before
SE_InitEngine, before the console fopen. This explains every observed
fact: no build1.log (nothing downstream ever ran), deterministic
identical dumps (same first instruction, every launch), Build 0's
success (a C probe that never touches argv), and the shallow stack /
zeroed registers (the fault is 0x10 bytes into the function).

The "faulting core 3" reading of header word[4] is a red herring under
this resolution: PC/LR form a coherent main-thread call pair
(SDL main → SDL_main), and the fault needs no secondary thread.

## Consequences for Build 2 (deviations from the 07/08 spec, folded in)

1. **Patch 08/F1 (argv guard) is THE fix**, promoted from
   best-hypothesis to proven. The guard covers the `argv0 = argv[0]`
   line itself and NULL entries in the concatenation loop.
2. **Spec deviation (F1 detail):** the spec said to pass a literal
   `"ssam"` command line when argc == 0. Not done: with the guard,
   argc == 0 leaves `cmdLine` empty — byte-identical to a stock
   desktop no-argument launch, the proven path on every platform.
   Feeding ParseCommandLine a bare `"ssam"` token is behaviour no
   stock launch produces. The literal `"ssam"` is used only as the
   `argv0` fallback value (a name, never parsed).
3. **Patch 08/F3 (NULL log FILE* guard) is dropped as already-present:**
   in this tree `CConsole::PutString` already NULL-guards `con_fLog`
   (Console.cpp:206, stock), and `CConsole::Initialize` FatalErrors on
   a failed fopen (Console.cpp:92–94). The analysis's fopen variant
   was written against stock line numbers without re-checking this
   tree; the guard it asked for already exists. No hunk applied.
4. Patch 07 (boot markers) and the rest of patch 08 (F2 SDL_Init
   split, F4 compiled-in `sam_bAutoPlayDemos = 0`) are applied as
   specified — the markers remain the bracket if Build 2 dies
   anywhere downstream of main(), and F2/F4 stay behaviour-preserving
   hardening.
