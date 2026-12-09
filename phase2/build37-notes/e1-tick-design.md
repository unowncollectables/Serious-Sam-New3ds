# SERIOUS SAM — B37 spend 3 (E1 in-tick occupant): CODE-SITE DESIGN

**Kind:** PAPER ONLY. No source was edited. All file:line citations are
to the B36 tree, `phase2/build36/Sources/`, verified by reading the
tree on Dec 7, 2026 — the implementer re-verifies each line against
the B37 tree before cutting (the B35 spec's standing instruction).

**Parent documents:** `phase2/b37-mechanism-research.md` §E1 (the
pair α/β, the falsifier, the registered outcomes) and
`phase2/intick-falsifier-spec.md` (the B35 machinery this extends —
its §1 constraints are inherited unchanged: existing machinery only,
main-thread only, zero cost outside the window via the in-tick flag,
release-strip parity under `SAM3DS_WITNESS=0`).

**What B36 proved and what this design must answer.** B36's W31TK
line for the 51.09 s episode (`dur=51090 last=29 … upm=0 rdm=80
rdmax=11/46 ent=0`) killed C1 and C3 and seated the stall inside the
world span [TK_NET → TK_WORLD] with no PAA dispatch, no first think,
no upload, no sized read. B37 subdivides that one span into three
named sub-spans (stream block processing / think dispatch /
prediction), counts the tick's *ordinary* traffic (all thinks, all
events, ProcessGameTick iterations — B36 counted first-thinks only),
and takes the tick's internal stream-time delta, so one W31TK line
convicts α (wall-clock wait), β (population loop), or the catch-up
variant of α by the research doc's registered outcomes (§6 below).

---

## 1. (a) The existing in-tick stamp machinery — inventory

### 1.1 Waypoint enum (ids are `#define`s, not a C++ enum)

`Engine/Graphics/Witness_CTR.h:232–239`:

```c
#define SAM3DS_WP_TK_ENT    23
#define SAM3DS_WP_TK_EXIT   24
#define SAM3DS_WP_TK_NET    25
#define SAM3DS_WP_TK_PAA    26
#define SAM3DS_WP_TK_UPLOAD 27
#define SAM3DS_WP_TK_READ   28
#define SAM3DS_WP_TK_WORLD  29
#define SAM3DS_WP_TK_SND    30
```

Ids 1–22 are the frame/caller/housekeeping/loading families
(Witness_CTR.h:158–214). **31, 32, 33 are free** — the next three ids
are this design's (§3.1). `SeriousSam/SeriousSam.cpp:102–103` carries
private local copies of TK_ENT/TK_EXIT only (that TU stamps nothing
else); no other TU defines local copies — Network.cpp stamps by
literal (§1.4).

### 1.2 The ledger: cell fields + working registers

`Engine/Graphics/Gfx_CTR.cpp`:

- **Cell** — `struct Sam3DSWitnessCell`, Gfx_CTR.cpp:681–719; the TK
  block is at :703–719: `iTkWaypoint`, `tmTkMs` (updated by the stamp
  function itself for waypoints 23–30), then the cumulatives folded
  at TK_EXIT: `ulTkMs`, `iTkUpBinds`, `ulTkUpBytes`, `ulTkUpMs`,
  `ulTkRdBytes`, `ulTkRdMs`, `iTkEntThink`, `ulTkMaxMs`, `iTkMaxWp`.
  Instance: `static Sam3DSWitnessCell Sam3DS_gWitness` (:720,
  immediately below the struct).
- **Working registers** (per-tick deltas, witness-owned, main-thread
  only) — Gfx_CTR.cpp:724–741: the in-tick flag
  `static volatile BOOL Sam3DS_gTkInTick`, `Sam3DS_tkTmStart`,
  `Sam3DS_tkChainAtEnt`, `Sam3DS_tkLastWp`, and the delta registers
  `Sam3DS_dUpBinds/dUpBytes/dUpMs`, `Sam3DS_dRdBytes/dRdMs/
  dRdMaxMs/dRdMaxBytes`, `Sam3DS_dEntThink`, `Sam3DS_dPaa`.
- **Sampler exposure** (not extended by this design): W31LIVE prints
  the TK cell fields at Gfx_CTR.cpp:2737–2748
  (`tkwp= tkms= upb= upby= upms= …`).

### 1.3 The stamp function and the guard

`Sam3DSWitnessStamp(INDEX)`, Gfx_CTR.cpp:742–~805:

- One clock: `osGetTime()` ms. Writes the any-layer newest stamp +
  the 32-entry transition ring; engine-layer fields
  (`iEngWaypoint`/`tmEngMs`) only for waypoints 1–5 and 13–21.
- **TK recording is range-gated** (Gfx_CTR.cpp:776):
  `if( iWaypoint>=SAM3DS_WP_TK_ENT && iWaypoint<=SAM3DS_WP_TK_SND)`
  → sets `c.iTkWaypoint`/`c.tmTkMs`, and — only `if(
  Sam3DS_gTkInTick)` — `Sam3DS_tkLastWp = iWaypoint`. **Any new TK
  waypoint above 30 silently falls out of this block unless the
  range is extended (§3.2, change 2 — the one-line trap in this
  design).**
- Name table: `Sam3DSWitnessWPName`, cases at Gfx_CTR.cpp:828–835
  (TK_ENT…TK_SND) — new ids need cases or they print `NONE` in ring
  dumps.

**The guard against out-of-tick corruption is the flag, in two
layers:**

1. Every accumulation entry point (`Sam3DSWitnessTickNoteUpload/
   Read/Think/PAA`, Gfx_CTR.cpp:1088–1123) begins
   `if( !Sam3DS_gTkInTick) return;` — one volatile read, no timing
   calls, no formatting outside the window.
2. The stamp function itself records `tkLastWp` only while the flag
   is set, so a TK stamp fired outside a tick updates the sampler's
   `tkwp=` (a live name, harmless) but cannot poison a tick's
   release line.

The flag is set by `Sam3DSWitnessTickBegin` (Gfx_CTR.cpp:1030,
after zeroing the working registers, behind a `__sync_synchronize`)
and cleared first thing in `Sam3DSWitnessTickEnd` (Gfx_CTR.cpp:1048).

### 1.4 Where TK_NET / TK_WORLD are stamped today

- Bracket: `SeriousSam/SeriousSam.cpp:1318` stamps TK_ENT then
  calls `Sam3DSWitnessTickBegin(iChainEnt)`; :1332–1333 calls
  `Sam3DSWitnessTickEnd(iChainExit)` then stamps TK_EXIT. The
  bracket wraps the `_pGame->GameMainLoop()` **call** (inside
  `if( _gmRunningGameMode != GM_NONE)`, inside the
  `CTR_TracePush(SAM3DS_TRACE_TICK)` bracket) — interior early
  returns cannot leak a tick.
- TK_NET: `Engine/Network/Network.cpp:1916–1918`, literal `25` with
  a local `extern void Sam3DSWitnessStamp(INDEX);` declaration,
  after the second `Client_Update()` check + `SessionStateLoop()`,
  before `Server_Update()`.
- TK_WORLD: `Engine/Network/Network.cpp:1971–1973`, literal `29`,
  after `ProcessGameStream()` + `FlushProcessedPredictions()` + the
  prediction block, immediately before the final
  `ses_tmLastUpdated` store (:1975).

### 1.5 Where W31TK is formatted

`Sam3DSWitnessTickEnd`, Gfx_CTR.cpp:1048–1086. It computes
`ulDurMs` from `Sam3DS_tkTmStart`, folds the deltas into the cell,
updates `tkmax`, and — for `ulDurMs>=2000` — emits via
`Sam3DSWitnessPrintf` (Gfx_CTR.cpp:1071):

```c
"W31TK dur=%llu last=%d chain=%d->%d paa=%d upb=%d "
"upby=%llu upm=%llu rdb=%llu rdm=%llu rdmax=%llu/%llu "
"ent=%d tkms=%llu"
```

**Buffer headroom (checked):** `Sam3DSWitnessPrintf` formats into
`char strBody[256]` (Gfx_CTR.cpp:946). The B36 line body is
≈115 chars; §5's extension adds ≈75 chars → ≈190. Fits, with ~65
chars of margin. Do not add further fields to this line without
raising the buffer.

### 1.6 The Note* API surface (the pattern new code follows)

Declared `Engine/Graphics/Witness_CTR.h:285–303`
(`Sam3DSWitnessTickBegin/End`, `Sam3DSWitnessInTick`,
`…NoteUpload/NoteRead/NoteThink/NotePAA/NoteSnd`); defined
Gfx_CTR.cpp:1024–1132; **empty `SAM3DS_WITNESS=0` definitions**
Gfx_CTR.cpp:2945–2955. Call sites declare the functions locally
(`extern void …;` inside `#ifdef PLATFORM_3DS` blocks) — precedents:
SessionState.cpp:745–746, Player.cpp:7534–7536,
Gfx_wrapper_CTR.cpp:3165 area, Stream.cpp:1323 area. New sites in
§4 follow exactly this pattern.

---

## 2. (b) The tick implementation — exact call order inside one tick

```
SeriousSam.cpp DoGame()
  :1318  TK_ENT stamp + Sam3DSWitnessTickBegin(chain)     [flag ON]
  _pGame->GameMainLoop()                                  GameMP/Game.cpp:2829
    (quick-save/load bookkeeping, reconnect — interior
     early paths all stay inside the bracket)
    _pNetwork->MainLoop()                                 Engine/Network/Network.cpp:1858
      level-change handling, demo-rec bookkeeping
      Client_Update() / SessionStateLoop() / Client_Update()
      :1917  TK_NET stamp                                 [span ENT→NET closes]
      Server_Update()                    (if ga_IsServer)
      MarkForPrediction()                (if bUsePrediction)
      :1947  ga_sesSessionState.ProcessGameStream()       SessionState.cpp:1102
               FOREVER over available blocks:
                 ProcessGameStreamBlock(*pnsbBlock)       SessionState.cpp:1330 (call :1187)
                   case MSG_SEQ_ALLACTIONS (:1425):
                     ses_tmLastProcessedTick = tmPacket   SessionState.cpp:1440
                     DeletePredictors()
                     ProcessGameTick(nmMessage, tmPacket) SessionState.cpp:1449 → :917
                       ApplyActionPacket per active player
                       CEntity::HandleSentEvents()        :975   Engine/Entities/Entity.cpp:2157
                       HandleTimers(tmCurrentTick)        :979   SessionState.cpp:695  ← THINK DISPATCH
                       HandleMovers()                     :981
                       level-change notifications + HandleSentEvents()  :988/:995 (conditional)
                       dec_OnWorldTick(&ga_World)         :1003–1005 (world-base tick, if set)
                       CEntity::HandleSentEvents()        :1008
                       MakeSynchronisationCheck()
                   other cases: ADDPLAYER / REMPLAYER /
                     CHARACTERCHANGE / PAUSE / … (no ProcessGameTick)
      :1949  FlushProcessedPredictions()
      prediction block (if bUsePrediction):               Network.cpp:1951–1958
                 UnmarkForPrediction(); MarkForPrediction();
      :1955    ga_sesSessionState.ProcessPrediction()     SessionState.cpp:1278
                   for each step: ProcessPredictedGameTick()  SessionState.cpp:1040
                     (ApplyPredictedAction, HandleSentEvents :1072,
                      HandleTimers :1076, HandleMovers — NO dec_OnWorldTick)
                 UnmarkForPrediction()
      :1972  TK_WORLD stamp                               [span NET→WORLD closes]
      :1975  ses_tmLastUpdated = GetRealTimeTick()
  :1332  Sam3DSWitnessTickEnd(chain) + TK_EXIT stamp      [flag OFF; W31TK if ≥2 s]
```

Facts the design leans on, all verified in the tree:

- **Think dispatch has exactly one funnel.** `HandleTimers`
  (SessionState.cpp:695–756) pops due timers from
  `ga_World.wo_lhTimers` and calls `penTimer->SendEvent(ETimer())`
  at :750. A tree-wide grep finds **no other `SendEvent(ETimer())`
  site** — every entity `Think()` in the game rides this dispatch
  (via `HandleEvent`). The existing first-think counter already
  sits here (:737–748): the `en_bSam3dsFirstThink` bit check +
  `Sam3DSWitnessTickNoteThink()`.
- **`ProcessGameTick` has exactly one caller**:
  ProcessGameStreamBlock's ALLACTIONS case (:1449).
  `ProcessPredictedGameTick` is a *different function* (:1040) and
  is not an iteration of the real tick — `iter=` must not count it.
- **`ProcessGameStreamBlock` has a single exit**: no `return`
  between :1330 and its closing brace at :1484 (the switch's cases
  all `break` to the function end). It is the cleanest bracket
  site in the whole span.
- **`ProcessGameStream` itself is a bad bracket site**: five
  `return` exits (:1120, :1132, :1148, :1155, :1207, :1248) —
  entry/exit span notes there would leak or need six edit sites.
  The research doc's wording is "around `ProcessGameStream`'s
  **block processing**" — that is ProcessGameStreamBlock, and this
  design takes it literally.
- **`ProcessPrediction` has two early returns** (:1293, :1300).
  Bracketing it inside SessionState.cpp costs three End sites;
  bracketing the *call* in Network.cpp costs one pair and covers
  every exit by construction — the same argument the B35 spec
  (§2.2) used for bracketing GameMainLoop's call instead of its
  interior. This design brackets the call (§4.3).
- `dec_OnWorldTick` (:1003–1005, the world-base class's own tick)
  is **not** separately stamped: it sits inside ProcessGameTick,
  hence inside TK_STREAM's span, and if the verdict ever needs it
  split out, `iter=` + `sthk=` already bound what it can hide
  behind. Naming this now so its absence is a decision, not an
  oversight.

---

## 3. New machinery — draft code

### 3.1 Waypoint ids (Witness_CTR.h, after line 239)

```c
/* SAM3DS B37 (E1 falsifier, b37-mechanism-research.md section E1):
 * the [TK_NET -> TK_WORLD] span subdivided. Waypoints 31-33 are
 * ANY layer like the rest of the TK family: they record in the
 * dedicated TK cell fields and in tkLastWp while a tick is open,
 * and must NOT touch iEngWaypoint / tmEngMs. Convention: all
 * three stamp on ENTRY (they name rooms a stall can be inside
 * of); their COMPLETED durations are accumulated by the paired
 * Span notes (Gfx_CTR.cpp) and carried on the W31TK line as
 * sstr=/sthk=/sprd=, so no information is lost by the deviation
 * (intick spec section 2's standing argument). */
#define SAM3DS_WP_TK_STREAM 31
#define SAM3DS_WP_TK_THINK  32
#define SAM3DS_WP_TK_PRED   33
```

### 3.2 The stamp function: two surgical changes (Gfx_CTR.cpp)

Change 1 — extend the TK range gate at :776 (without this, 31–33
never reach `iTkWaypoint`/`tkLastWp`):

```c
  if( iWaypoint>=SAM3DS_WP_TK_ENT && iWaypoint<=SAM3DS_WP_TK_PRED) {
```

Change 2 — capture the [TK_NET → TK_WORLD] span endpoints while a
tick is open, inside the same block, so the verdict can express
`sstr=`/`sthk=`/`sprd=` as fractions of the *world span* (the
research doc's registered denominator), not of the whole tick:

```c
    if( Sam3DS_gTkInTick) {
      Sam3DS_tkLastWp = iWaypoint;
      // SAM3DS B37: world-span endpoints for the W31TK ratios.
      if( iWaypoint==SAM3DS_WP_TK_NET)   Sam3DS_tkTmNet   = tmMs;
      if( iWaypoint==SAM3DS_WP_TK_WORLD) Sam3DS_tkTmWorld = tmMs;
    }
```

Change 3 — name table cases after Gfx_CTR.cpp:835:

```c
    case SAM3DS_WP_TK_STREAM: return "TK_STREAM";
    case SAM3DS_WP_TK_THINK:  return "TK_THINK";
    case SAM3DS_WP_TK_PRED:   return "TK_PRED";
```

### 3.3 Working registers (Gfx_CTR.cpp, beside :724–741)

```c
/* SAM3DS B37 (E1): per-tick deltas for the world span. Span
 * registers come in open/accumulated pairs: a Begin note stamps
 * the waypoint and opens the span (first opener wins -- the
 * sites are not re-entrant, the guard is defensive); an End
 * note folds osGetTime()-open into the accumulator. All zeroed
 * by Sam3DSWitnessTickBegin, folded into the W31TK line (not
 * the cell) by Sam3DSWitnessTickEnd. */
static u64   Sam3DS_tkTmNet = 0;       // osGetTime at TK_NET
static u64   Sam3DS_tkTmWorld = 0;     // osGetTime at TK_WORLD
static INDEX Sam3DS_dIter = 0;         // ProcessGameTick calls
static INDEX Sam3DS_dThkAll = 0;       // ALL think dispatches
static INDEX Sam3DS_dEvn = 0;          // events dispatched
static u64   Sam3DS_dStreamMs = 0;
static u64   Sam3DS_tmStreamOpen = 0;
static u64   Sam3DS_dThinkMs = 0;
static u64   Sam3DS_tmThinkOpen = 0;
static u64   Sam3DS_dPredMs = 0;
static u64   Sam3DS_tmPredOpen = 0;
static FLOAT Sam3DS_tkStreamTmBase = 0; // ses_tmLastProcessedTick at TK_NET
static FLOAT Sam3DS_tkStreamTmEnd = 0;  // ses_tmLastProcessedTick at TK_WORLD
```

No new **cell** fields: W31TK is emitted from the working registers
by the completing tick itself (the B35 §4 pattern), and the sampler
does not need these live — the episode is read from the release
line, exactly as in B36. (If a future build wants live `sstr=`
climbing on W31LIVE, that is a cell-fold at TickEnd + sampler
format change; deliberately not spent here.)

### 3.4 New witness entry points (Witness_CTR.h declarations;
###     Gfx_CTR.cpp definitions; `=0` stubs)

Declarations, after Witness_CTR.h:303:

```c
/* SAM3DS B37 (E1): the world-span subdivision. Span Begin notes
 * stamp their waypoint (31-33) and open a span accumulator; the
 * End notes close it. Counter notes increment one register.
 * Every note begins with the in-tick flag check -- one volatile
 * read outside the window. TickNoteStreamTm is called by the
 * TK_NET / TK_WORLD stamp sites in Network.cpp with the session
 * state's ses_tmLastProcessedTick, giving TickEnd the tick's
 * internal stream-time delta (see the design doc section 5). */
void Sam3DSWitnessTickNoteStreamBegin(void);
void Sam3DSWitnessTickNoteStreamEnd(void);
void Sam3DSWitnessTickNoteThinkBegin(void);
void Sam3DSWitnessTickNoteThinkEnd(void);
void Sam3DSWitnessTickNotePredBegin(void);
void Sam3DSWitnessTickNotePredEnd(void);
void Sam3DSWitnessTickNoteIter(void);
void Sam3DSWitnessTickNoteThinkAll(void);
void Sam3DSWitnessTickNoteEvent(void);
void Sam3DSWitnessTickNoteStreamTm( BOOL bAtNet, FLOAT tmStream);
```

Definitions, after `Sam3DSWitnessTickNotePAA` (Gfx_CTR.cpp:1117):

```c
void Sam3DSWitnessTickNoteStreamBegin(void)
{
  if( !Sam3DS_gTkInTick) return;
  Sam3DSWitnessStamp( SAM3DS_WP_TK_STREAM);
  if( Sam3DS_tmStreamOpen==0) Sam3DS_tmStreamOpen = osGetTime();
}
void Sam3DSWitnessTickNoteStreamEnd(void)
{
  if( !Sam3DS_gTkInTick || Sam3DS_tmStreamOpen==0) return;
  Sam3DS_dStreamMs += osGetTime() - Sam3DS_tmStreamOpen;
  Sam3DS_tmStreamOpen = 0;
}
void Sam3DSWitnessTickNoteThinkBegin(void)
{
  if( !Sam3DS_gTkInTick) return;
  Sam3DSWitnessStamp( SAM3DS_WP_TK_THINK);
  if( Sam3DS_tmThinkOpen==0) Sam3DS_tmThinkOpen = osGetTime();
}
void Sam3DSWitnessTickNoteThinkEnd(void)
{
  if( !Sam3DS_gTkInTick || Sam3DS_tmThinkOpen==0) return;
  Sam3DS_dThinkMs += osGetTime() - Sam3DS_tmThinkOpen;
  Sam3DS_tmThinkOpen = 0;
}
void Sam3DSWitnessTickNotePredBegin(void)
{
  if( !Sam3DS_gTkInTick) return;
  Sam3DSWitnessStamp( SAM3DS_WP_TK_PRED);
  if( Sam3DS_tmPredOpen==0) Sam3DS_tmPredOpen = osGetTime();
}
void Sam3DSWitnessTickNotePredEnd(void)
{
  if( !Sam3DS_gTkInTick || Sam3DS_tmPredOpen==0) return;
  Sam3DS_dPredMs += osGetTime() - Sam3DS_tmPredOpen;
  Sam3DS_tmPredOpen = 0;
}
void Sam3DSWitnessTickNoteIter(void)
{
  if( !Sam3DS_gTkInTick) return;
  Sam3DS_dIter++;
}
void Sam3DSWitnessTickNoteThinkAll(void)
{
  if( !Sam3DS_gTkInTick) return;
  Sam3DS_dThkAll++;
}
void Sam3DSWitnessTickNoteEvent(void)
{
  if( !Sam3DS_gTkInTick) return;
  Sam3DS_dEvn++;
}
void Sam3DSWitnessTickNoteStreamTm( BOOL bAtNet, FLOAT tmStream)
{
  if( !Sam3DS_gTkInTick) return;
  if( bAtNet) Sam3DS_tkStreamTmBase = tmStream;
  else        Sam3DS_tkStreamTmEnd  = tmStream;
}
```

`SAM3DS_WITNESS=0` stubs, after Gfx_CTR.cpp:2953 — one empty
definition per function above, same style as the existing block
(`void Sam3DSWitnessTickNoteThinkAll(void) {}` etc.; the StreamTm
stub takes `(void)bAtNet; (void)tmStream;`).

### 3.5 TickBegin / TickEnd changes (Gfx_CTR.cpp:1030 / :1048)

TickBegin zeroing block gains:

```c
  Sam3DS_tkTmNet = 0;
  Sam3DS_tkTmWorld = 0;
  Sam3DS_dIter = 0;
  Sam3DS_dThkAll = 0;
  Sam3DS_dEvn = 0;
  Sam3DS_dStreamMs = 0;  Sam3DS_tmStreamOpen = 0;
  Sam3DS_dThinkMs = 0;   Sam3DS_tmThinkOpen = 0;
  Sam3DS_dPredMs = 0;    Sam3DS_tmPredOpen = 0;
  Sam3DS_tkStreamTmBase = 0;
  Sam3DS_tkStreamTmEnd = 0;
```

TickEnd, before the release-line emit — defensive span close (a
span left open by an unforeseen path folds at the tick's end
rather than leaking into the next tick; the registers are zeroed
by TickBegin either way, this only keeps the *current* line
honest):

```c
  if( Sam3DS_tmStreamOpen!=0) { Sam3DS_dStreamMs += tmNow - Sam3DS_tmStreamOpen; Sam3DS_tmStreamOpen = 0; }
  if( Sam3DS_tmThinkOpen!=0)  { Sam3DS_dThinkMs  += tmNow - Sam3DS_tmThinkOpen;  Sam3DS_tmThinkOpen = 0; }
  if( Sam3DS_tmPredOpen!=0)   { Sam3DS_dPredMs   += tmNow - Sam3DS_tmPredOpen;   Sam3DS_tmPredOpen = 0; }
  const u64 ulWorldSpanMs = (Sam3DS_tkTmWorld>=Sam3DS_tkTmNet && Sam3DS_tkTmNet!=0)
                            ? (Sam3DS_tkTmWorld - Sam3DS_tkTmNet) : 0;
  const long long llStreamDeltaMs =
    (long long)((Sam3DS_tkStreamTmEnd - Sam3DS_tkStreamTmBase) * 1000.0f);
```

---

## 4. Stamp and counter call sites — exact placements

All sites follow the house pattern: `#ifdef PLATFORM_3DS` block,
local `extern` declaration, no header include added.

### 4.1 TK_STREAM — ProcessGameStreamBlock (SessionState.cpp)

**Begin** — SessionState.cpp:1330, at function entry (before
`_pTimer->SetCurrentTick(ses_tmLastProcessedTick);` at :1333):

```c
void CSessionState::ProcessGameStreamBlock(CNetworkMessage &nmMessage)
{
#ifdef PLATFORM_3DS
  // SAM3DS B37 (E1): TK_STREAM -- span timing around the game
  // stream's block processing. This function has a single exit
  // (no return between here and its closing brace), so one
  // Begin/End pair brackets every block type. Outside a tick
  // (WarmUpWorld's ProcessGameStream call) the note is a
  // one-volatile-read no-op behind the in-tick flag.
  extern void Sam3DSWitnessTickNoteStreamBegin(void);
  Sam3DSWitnessTickNoteStreamBegin();
#endif
```

**End** — SessionState.cpp:1483–1484, after the switch's closing
brace (:1483), as the function's last statement before its own
closing brace (:1484):

```c
  }  // switch (nmMessage.GetType())
#ifdef PLATFORM_3DS
  extern void Sam3DSWitnessTickNoteStreamEnd(void);
  Sam3DSWitnessTickNoteStreamEnd();
#endif
}
```

Span semantics: summed over every block processed in the tick
(most ticks: 0 or 1 ALLACTIONS blocks). It therefore *contains*
ProcessGameTick — `sstr=` is the outer span; `sthk=`/`sprd=` are
read against `wspan=`, and `sstr − (iter-tick work)` is never
computed on the line. See the nesting note in §6.

### 4.2 TK_THINK — HandleTimers (SessionState.cpp:695)

**Begin** — at function entry, after
`_pfPhysicsProfile.StartTimer(PTI_HANDLETIMERS);` (:699):

```c
#ifdef PLATFORM_3DS
  // SAM3DS B37 (E1): TK_THINK -- brackets the world think
  // dispatch (this function is the tree's only ETimer dispatch;
  // see the thk= site below). Called from ProcessGameTick and
  // from ProcessPredictedGameTick -- predicted thinks land
  // inside TK_PRED's span as well; the accumulators are
  // independent and the overlap is registered in the design doc.
  extern void Sam3DSWitnessTickNoteThinkBegin(void);
  Sam3DSWitnessTickNoteThinkBegin();
#endif
```

**End** — after the FOREVER dispatch loop closes, before
`CEntity::HandleSentEvents();` at :754 (so the trailing event
drain is *not* priced as think time — it is priced by `evn=`'s
count, and its wall time stays in `sstr=`):

```c
#ifdef PLATFORM_3DS
  extern void Sam3DSWitnessTickNoteThinkEnd(void);
  Sam3DSWitnessTickNoteThinkEnd();
#endif
  // handle all the sent events
  CEntity::HandleSentEvents();
```

### 4.3 TK_PRED — the ProcessPrediction call (Network.cpp:1955)

Inside the existing `if (bUsePrediction)` block, bracketing only
the call (not the Mark/UnmarkForPrediction around it):

```c
    ga_World.UnmarkForPrediction();
    ga_World.MarkForPrediction();
#ifdef PLATFORM_3DS
    // SAM3DS B37 (E1): TK_PRED -- around ProcessPrediction.
    // Bracketed at the CALL, not inside CSessionState::
    // ProcessPrediction (SessionState.cpp:1278), which has two
    // early returns (:1293/:1300) an interior pair would leak
    // through -- the B35 spec section 2.2 argument, applied
    // again. When prediction is off this stamp never fires and
    // sprd= reads 0, which is the truth.
    extern void Sam3DSWitnessTickNotePredBegin(void);
    Sam3DSWitnessTickNotePredBegin();
#endif
    ga_sesSessionState.ProcessPrediction();
#ifdef PLATFORM_3DS
    extern void Sam3DSWitnessTickNotePredEnd(void);
    Sam3DSWitnessTickNotePredEnd();
#endif
    // unmark all predictable entities marked for prediction
    ga_World.UnmarkForPrediction();
```

### 4.4 `iter=` — ProcessGameTick entry (SessionState.cpp:917)

```c
void CSessionState::ProcessGameTick(CNetworkMessage &nmMessage, TIME tmCurrentTick)
{
#ifdef PLATFORM_3DS
  // SAM3DS B37 (E1): iter= -- ProcessGameTick iterations inside
  // this witness tick. Sole caller is ProcessGameStreamBlock's
  // ALLACTIONS case (:1449); ProcessPredictedGameTick (:1040)
  // is a different function and is NOT counted -- predicted
  // steps are priced by sprd=, not iter=.
  extern void Sam3DSWitnessTickNoteIter(void);
  Sam3DSWitnessTickNoteIter();
#endif
  ses_tmLastPredictionProcessed = -1;
```

### 4.5 `thk=` — ALL thinks, at the single funnel (SessionState.cpp:750)

Immediately **before** the existing first-think block (:737–748),
unconditionally per dispatch — i.e. move the note call outside
the `en_bSam3dsFirstThink` test, at the point where the timer has
been popped (`en_timeTimer = THINKTIME_NEVER; en_lnInTimers.
Remove();`, :735–736) and the dispatch is committed:

```c
    // remove the timer from the list
    penTimer->en_timeTimer = THINKTIME_NEVER;
    penTimer->en_lnInTimers.Remove();
#ifdef PLATFORM_3DS
    // SAM3DS B37 (E1): thk= -- EVERY think dispatch, not
    // first-only. This is the single funnel: a tree-wide grep
    // finds no other SendEvent(ETimer()) site, so every entity
    // Think() in the game is dispatched from this one line
    // (:750 below). The B35 first-think counter (ent=) keeps
    // its own bit-gated note inside the if below; thk= is its
    // unconditioned sibling, incremented for repeat thinks and
    // first thinks alike. Predicted-tick dispatches (via
    // ProcessPredictedGameTick's HandleTimers call) also pass
    // here -- see the design doc's registered caveat.
    extern void Sam3DSWitnessTickNoteThinkAll(void);
    Sam3DSWitnessTickNoteThinkAll();
    // SAM3DS B35 (patch 42, intick spec section 3.6): count
    // DISTINCT entities thinking their first think this tick --
    if (!penTimer->en_bSam3dsFirstThink) {
      …
    }
#endif
    // send timer event to the entity
    penTimer->SendEvent(ETimer());
```

### 4.6 `evn=` — events processed (Entity.cpp:2157)

`CEntity::HandleSentEvents` is the engine's single event-queue
drain (static `_aseSentEvents`); count at the one place an event
is actually dispatched — inside the loop, in the not-deleted
branch, at Entity.cpp:2170–2173:

```c
    // if the entity is not destroyed
    if (!(se.se_penEntity->en_ulFlags&ENF_DELETED)) {
#ifdef PLATFORM_3DS
      // SAM3DS B37 (E1): evn= -- events actually dispatched to
      // a handler. Counted here, not at queue time and not for
      // prediction-disallowed skips or deleted targets: evn= is
      // "events processed", the beta candidate's unit of work.
      // Events sent BY a handler append to _aseSentEvents and
      // are drained (and counted) by this same loop.
      extern void Sam3DSWitnessTickNoteEvent(void);
      Sam3DSWitnessTickNoteEvent();
#endif
      // handle the current event
      se.se_penEntity->HandleEvent(*se.se_peeEvent);
    }
```

### 4.7 Stream-time delta capture — at the existing TK_NET /
###     TK_WORLD sites (Network.cpp:1917 / :1972)

Extend each existing stamp block with one note call carrying the
session state's stream clock (Network.cpp already dereferences
`ga_sesSessionState` throughout MainLoop; no new access path):

```c
  {
    extern void Sam3DSWitnessStamp( INDEX iWaypoint);
    Sam3DSWitnessStamp( 25);   // SAM3DS_WP_TK_NET (Witness_CTR.h)
    // SAM3DS B37 (E1): the stream-time base for this tick's
    // delta -- ses_tmLastProcessedTick BEFORE ProcessGameStream
    // runs (see design doc section 5).
    extern void Sam3DSWitnessTickNoteStreamTm( BOOL bAtNet, FLOAT tmStream);
    Sam3DSWitnessTickNoteStreamTm( TRUE, ga_sesSessionState.ses_tmLastProcessedTick);
  }
```

```c
  {
    extern void Sam3DSWitnessStamp( INDEX iWaypoint);
    Sam3DSWitnessStamp( 29);   // SAM3DS_WP_TK_WORLD (Witness_CTR.h)
    extern void Sam3DSWitnessTickNoteStreamTm( BOOL bAtNet, FLOAT tmStream);
    Sam3DSWitnessTickNoteStreamTm( FALSE, ga_sesSessionState.ses_tmLastProcessedTick);
  }
```

---

## 5. (c) The stream-time value — it exists; no substitute needed

**`CSessionState::ses_tmLastProcessedTick`** — `TIME` (float
seconds of *game* time), declared SessionState.h:93
("last tick when all actions were processed"), owned by
`_pNetwork->ga_sesSessionState`.

- It is advanced in exactly the place the delta needs: the
  ALLACTIONS case of ProcessGameStreamBlock sets
  `ses_tmLastProcessedTick = tmPacket` (SessionState.cpp:1440)
  from the block's packet time, immediately before
  `ProcessGameTick(nmMessage, tmPacket)` (:1449). By engine
  invariant each ALLACTIONS block advances it by exactly one
  `CTimer::TickQuantum` = **1/20 s = 50 ms** (Timer.cpp:106; the
  mistiming check at SessionState.cpp:1431–1438 complains if a
  packet delta is not one quantum).
- Therefore the delta over one witness tick is, by construction,
  `iter × 50 ms` of game time — which is precisely what makes it
  discriminating: it cannot drift, accumulate rounding, or be
  fooled by wall-clock waits. `sdelt=` ≈ 50 ms with `dur=` =
  51,090 ms is a tick whose game clock stood still while its wall
  clock burned (α); `sdelt=` ≈ `dur=` requires `iter` ≈ 1,020
  real ticks chewed inside one frame (catch-up α). The two
  readings cannot be confused.
- Read sites: the TK_NET/TK_WORLD stamp blocks in Network.cpp
  (§4.7) — both already inside MainLoop, both already touching
  `ga_sesSessionState`. No SessionState.cpp change is needed for
  the delta, and no new clock is introduced.
- Registered degenerate case: if no ALLACTIONS block is processed
  in the tick, base == end and `sdelt=0` with `iter=0` — the
  delta is *meaningless*, not α-shaped. The α outcome in §6 is
  registered with `iter≥1` for exactly this reason.
- Demo playback: blocks are read from the demo stream into the
  same game stream (SessionState.cpp:1136–1143) and processed by
  the same ALLACTIONS case, so the field advances identically;
  `ses_tmLastDemoSequence` (SessionState.h:103) is the demo's
  *pacing* clock and is deliberately not used.

---

## 6. The extended W31TK line and the registered outcomes

### 6.1 Format (TickEnd, Gfx_CTR.cpp:1071 — new fields appended,
###     existing field order untouched so B36-line parsers survive)

```c
  if( ulDurMs>=2000) {
    Sam3DSWitnessPrintf(
      "W31TK dur=%llu last=%d chain=%d->%d paa=%d upb=%d "
      "upby=%llu upm=%llu rdb=%llu rdm=%llu rdmax=%llu/%llu "
      "ent=%d tkms=%llu iter=%d thk=%d evn=%d sstr=%llu "
      "sthk=%llu sprd=%llu wspan=%llu sdelt=%lld",
      (unsigned long long)ulDurMs, (int)Sam3DS_tkLastWp,
      (int)Sam3DS_tkChainAtEnt, (int)iChainAtExit,
      (int)Sam3DS_dPaa, (int)Sam3DS_dUpBinds,
      (unsigned long long)Sam3DS_dUpBytes,
      (unsigned long long)Sam3DS_dUpMs,
      (unsigned long long)Sam3DS_dRdBytes,
      (unsigned long long)Sam3DS_dRdMs,
      (unsigned long long)Sam3DS_dRdMaxMs,
      (unsigned long long)Sam3DS_dRdMaxBytes,
      (int)Sam3DS_dEntThink,
      (unsigned long long)c.ulTkMs,
      (int)Sam3DS_dIter, (int)Sam3DS_dThkAll, (int)Sam3DS_dEvn,
      (unsigned long long)Sam3DS_dStreamMs,
      (unsigned long long)Sam3DS_dThinkMs,
      (unsigned long long)Sam3DS_dPredMs,
      (unsigned long long)ulWorldSpanMs,
      (long long)llStreamDeltaMs);
  }
```

Field glossary (new): `iter=` ProcessGameTick iterations;
`thk=` all think dispatches; `evn=` events dispatched to
handlers; `sstr=` accumulated ms inside ProcessGameStreamBlock;
`sthk=` accumulated ms inside HandleTimers; `sprd=` ms inside
the ProcessPrediction call; `wspan=` ms [TK_NET → TK_WORLD]
(the ratio denominator); `sdelt=` stream-time delta in ms
(`(ses_tmLastProcessedTick at TK_WORLD − at TK_NET) × 1000`).

Example, α-shaped (illustrative, not a prediction of values):
`W31TK dur=51090 last=33 chain=2->2 paa=0 upb=0 upby=0 upm=0
rdb=11114 rdm=80 rdmax=11/46 ent=0 tkms=… iter=1 thk=14 evn=31
sstr=50950 sthk=12 sprd=3 wspan=51020 sdelt=50`

### 6.2 Registered outcomes (from b37-mechanism-research.md §E1,
###     restated against the concrete fields)

- **α (wall-clock wait) convicted:** `iter=1` (≥1, small),
  `sdelt=` ≈ `iter×50` ms and `sdelt/dur` ≈ 0, and one span
  owning ≥90% of `wspan=` — expected `sstr=` (the wait lives in
  block processing while the stream clock waits for its timed
  condition). If instead `sprd/wspan ≥ 0.9`, the wait is in
  prediction — a sub-case α names by its own field, not a new
  mystery.
- **β (population loop) convicted:** `iter=1`, `thk=` in the
  thousands (against B36's entity census of 1,585 — a full
  population thinking repeatedly, or one thinking enormous
  times), `sthk/wspan` owning the span. The event variant:
  `evn=` in the thousands with `sstr=` owning the span but
  `sthk=` small — the backlog drain lives in the
  HandleSentEvents calls inside ProcessGameTick, which are
  inside `sstr=` but outside `sthk=` by design (§4.2's End
  placement). `thk=` vs `evn=` is what splits the two β
  sub-shapes; that split is why both counters exist.
- **Catch-up α convicted:** `iter` large (hundreds–thousands)
  with `sdelt=` ≈ `dur=` (within the quantum arithmetic:
  `sdelt ≈ iter×50` ms and `iter×50 ≈ dur`) — the tick burned
  wall time doing real stream work, one quantum at a time.
- **Flat everything** (`sstr`, `sthk`, `sprd` all ≪ `wspan`,
  counters small): the occupant is in the world span but
  outside all three sub-spans — the remaining residents are
  FlushProcessedPredictions (Network.cpp:1949), the
  Mark/UnmarkForPrediction pair, `Server_Update`, and the
  HandleMovers/dec_OnWorldTick work inside ProcessGameTick
  that is inside `sstr`… — note `sstr` flat acquits those last
  two as well, narrowing any flat reading to the
  Network.cpp-level residents between TK_NET and the
  ProcessGameStream call, plus Flush/Mark. That is a named,
  small room; the follow-up stamp pair (around
  FlushProcessedPredictions) is chosen by elimination, per the
  spec's §5.5 clause — on evidence this time.

### 6.3 Nesting arithmetic (registered so the verdict cannot
###     misread the line)

`sstr ≥ sthk` whenever thinks happen inside real ticks (think
dispatch is called from ProcessGameTick, which is inside block
processing), and predicted thinks sit inside **both** `sthk`
and `sprd`. The spans are therefore **not additive**: never sum
`sstr+sthk+sprd` against `wspan`. The discriminating ratios are
each span against `wspan=` alone, plus the counter cross-reads
in §6.2. (For the intro-wait habitat this barely matters —
prediction steps there are few — but the rule is registered
before the first line exists, not after.)

---

## 7. Multi-caller audit — every new site, and how the guard holds

| Site | Other callers / paths | Guard / verdict |
|---|---|---|
| ProcessGameStreamBlock (§4.1) | `WarmUpWorld` → ProcessGameStream (SessionState.cpp:775–776), during session start, **outside** any witness tick | Flag is FALSE there (TickBegin brackets only GameMainLoop); Begin/End are no-ops. Safe. |
| HandleTimers (§4.2, §4.5) | Called from ProcessGameTick (:979) **and** ProcessPredictedGameTick (:1076) — both inside the GameMainLoop window | Both are legitimate in-tick traffic; predicted thinks inflate `thk=`/`sthk=` and are simultaneously priced by `sprd=`. Registered caveat (§6.3): a β conviction must check `sprd ≪ wspan` before crediting `thk=` to the real population; if `sprd` owns the span, the loop is prediction-side and the reading is α/β-in-prediction, named as such. No code change proposed — the cross-read is the design. |
| HandleSentEvents (§4.6) | Many callers: ProcessGameTick (×3–4), ProcessPredictedGameTick, ProcessGameStreamBlock's REMPLAYER/CHARACTERCHANGE cases, level-change paths, WorldEditor TUs (not in the 3DS build) | All outside-window calls hit the flag check and cost one volatile read. In-window non-tick calls (e.g. REMPLAYER's drain) are genuinely part of the tick's event work and *should* count in `evn=`. Safe. |
| ProcessGameTick (§4.4) | Sole caller: ALLACTIONS case (:1449) | No other path exists. Safe by construction. |
| ProcessPrediction call (§4.3) | Sole call site in the tree (Network.cpp:1955); inside `if (bUsePrediction)` | Prediction off → no stamp, `sprd=0`, truthful. Safe. |
| StreamTm notes (§4.7) | Ride the existing TK_NET/TK_WORLD stamp blocks — MainLoop is reached only via GameMainLoop, which is only bracketed when a game mode is running | `GameInactive()` (the GM_NONE branch, SeriousSam.cpp:1340) never sets the flag and never reaches MainLoop's stamps. Safe. |
| The stamps themselves (§3.2) | TK_STREAM/TK_THINK also fire if ever called outside a tick in a future build | Stamp updates sampler `tkwp=` only; `tkLastWp` and all accumulators are flag-gated. A future out-of-tick caller cannot corrupt a release line — the B35 guard argument, inherited intact. |

**One honest limitation, stated plainly:** span accumulators are
single-threaded by the same argument as all B35 ledger code —
every site above runs on the main thread inside the tick window.
`HandleSentEvents` and `HandleTimers` are also reachable from the
load path (session start), but never concurrently with a tick
(the load is synchronous inside the pump, flag FALSE), so the
plain-volatile discipline holds. No atomics added; none needed.

**No blocker found.** Every site exists, every funnel is single,
the stream-time value exists and is exact, and the only trap is
the one-line range extension in §3.2 (change 1) — a build that
adds the defines but misses it compiles clean and silently
produces `last=` values that never name the new rooms. The
implementer's structural gate (Azahar: stamps fire in order on
ordinary ticks, W31TK fields move on a forced ≥2 s tick) catches
exactly that, and should assert `last=31/32/33` is reachable.

---

## 8. Cost summary (for the B37 patch doc to confirm)

- Per span Begin/End pair inside a tick: one stamp (a few
  volatile stores + one osGetTime) + one osGetTime pair.
  HandleTimers runs per tick-iteration and per prediction step —
  worst realistic case is tens of pairs per witness tick.
- Per think dispatch / event / iteration: one volatile flag read
  + one increment, in-window only.
- Outside the window: every new site costs exactly one volatile
  read (the Note* flag check) — WarmUpWorld's 20 warm-up blocks
  and the load path included.
- Per slow tick: the W31TK line grows by ~75 chars, still inside
  Sam3DSWitnessPrintf's 256-char body buffer (§1.5).
- Cell growth: **zero**. Working-register growth: 14 statics
  (~100 bytes) beside the existing registers. Nothing in the
  render half changes; nothing in the tick's *behaviour* changes.
