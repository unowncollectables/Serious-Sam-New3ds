# Task 4 — Entity / AI Per-Tick Cost Model + Spawner Census of Free Content

Round 2, Serious Sam (Serious Engine 1) → New 3DS feasibility. All claims below are
grounded in files actually read in this pass; paths are given per claim. Short root:

- `TX` = `downloads/tx00100xt_SeriousSamClassic/`
- `TX/SamTFE/Sources/EntitiesMP/` = the entity source tree used for line references
  (file = `…/EntitiesMP/<Name>.es` unless stated otherwise).
- `OFF` = `downloads/Croteam-official_Serious-Engine/`

**TFE vs TSE:** `EnemyBase.es`, `Headman.es`, `Boneman.es`, `Walker.es`,
`Werebull.es`, `EnemySpawner.es`, `Summoner.es`, `Watcher.es` are **byte-identical**
between `TX/SamTFE/Sources/EntitiesMP/` and `TX/SamTSE/Sources/EntitiesMP/`
(verified with `diff -q`). One cost model therefore covers both games. The
non-MP `Sources/Entities/` copies were not used; the MP tree is the shipped game logic.

---

## 0. The clock everything is amortised against — read this first

There is **no per-frame AI**. Serious Engine 1 runs a fixed simulation tick and
cooperative, event-driven entity procedures (`.es` `wait()` / `autowait()` /
`autocall … EReturn`) on top of it:

| Fact | Source |
|---|---|
| `CTimer::TickQuantum = TIME(1/20.0)` — **20 ticks/s, 0.05 s/tick** | `OFF/Sources/Engine/Base/Timer.cpp:54`; declared `Timer.h:94` ("20 ticks per second") |
| An entity procedure only does work when its `wait()` expires or an event (`ETimer`, `EBegin`, `ETouch`, `EWouldFall`, `EDamage`, `EWatch`, …) is delivered to it. Between wakes it costs **zero AI CPU** — it is a suspended state machine. | Procedure structure throughout `EnemyBase.es` (e.g. `PerformAttack()` `wait(m_fMoveFrequency){…}`, ll. 2447 ff.) |
| **Physics and rendering do NOT amortise.** A live `CMovableModelEntity` is integrated / collision-tested by the engine mover every tick whether or not its AI woke, and its model animation is advanced/rendered every rendered frame (animation time is lerped tick time: `OFF/Sources/Engine/Base/Anim.cpp:1044`). So the honest split is: **AI-think cost (amortised, this document's tables) + a flat per-tick physics+anim+render floor per live entity (not in the `.es` files, not reducible by AI scheduling).** | `OFF/Sources/Engine/Entities/Entity.cpp` (`CRationalEntity::PreMoving/DoMoving/PostMoving`, ll. 3711–3717 are stubs in base; mover lives in engine physics) |

**Unit used in the tables:** costs are stated **per AI wake** and **per second**
(wakes/s × cost/wake), in *relative units*: 1 brush raycast (`IsVisible`) = 1 R,
1 model-aware raycast (`IsVisibleCheckAll`) = 1 R+ (same traversal plus model
collision-box tests — `WorldRayCasting.cpp` `TestModelCollisionBox` /
`TestModelFull`), 1 A* path search = 1 P (≫ 1 R, see §2.3), plus counts of
cheap vector ops (`CalcDist` = one `FLOAT3D` subtract + `Length()`, i.e. a
sqrt — `EnemyBase.es:351–354`). Absolute cycles cannot be derived from source
alone; anyone quoting cycles/tick from this code is inventing them.

---

## 1. Enemy Base (`EnemyBase.es`, 3,274 lines) — the shared per-enemy cost

Every horde enemy inherits this. Class: `CEnemyBase : CMovableModelEntity`
(`EnemyBase.es:71`).

### 1.1 The two raycast primitives (the dominant AI cost)

```cpp
BOOL IsVisible(CEntity *penEntity)          // EnemyBase.es:443–459
  GetPositionCastRay(this, penEntity, vSource, vTarget);
  CCastRay crRay(this, vSource, vTarget);
  crRay.cr_ttHitModels = CCastRay::TT_NONE;          // brushes only
  crRay.cr_bHitTranslucentPortals = FALSE;
  en_pwoWorld->CastRay(crRay);                        // BSP/sector traversal
  return crRay.cr_penHit == NULL;

BOOL IsVisibleCheckAll(CEntity *penEntity)  // EnemyBase.es:461–477
  … same, but cr_ttHitModels = TT_COLLISIONBOX;       // brushes + model boxes
  return crRay.cr_penHit == penEntity;
```

`CWorld::CastRay` is implemented in
`OFF/Sources/Engine/World/WorldRayCasting.cpp` (sector/BSP walk, then
`CCastRay::TestModel{Simple,CollisionBox,Full}` per candidate model). Cost
scales with **sectors/portals crossed and brush complexity along the ray**,
not with enemy count — which is why open arenas (short, unobstructed rays)
are cheap and corridor/temple geometry is not. No LOS result is cached
anywhere in `EnemyBase.es`: every call re-casts.

Frustum tests that gate the raycasts are cheap and raycast-free:
`IsInFrustum` / `IsInPlaneFrustum` (`EnemyBase.es:418–441`) = one delta,
one normalisation, one dot product. `CanAttackEnemy` = frustum + 1×
`IsVisibleCheckAll` (`:1554`); `CanHitEnemy` = frustum + 1×
`IsVisibleCheckAll` (`:1562`); `SeeEntity`/`SeeEntityInPlane` = frustum +
1× `IsVisible` (`:1570`, `:1579`).

### 1.2 The Watcher — spotting is outsourced and heavily throttled

Each enemy owns a separate `CWatcher` entity (`Watcher.es`, 394 lines;
`m_penWatcher`, `EnemyBase.es` property 1). It is the *only* thing looking
for a not-yet-spotted player:

- `Watcher::Active()` loops `Watch(); wait(m_tmDelay)` (`Watcher.es`
  procedures). `Watch()` = `FindClosestPlayer()` (distance to **all**
  players, no raycast) + at most **one** `CheckIfPlayerVisible()` →
  one `SeeEntity()` = **≤1 brush raycast per watch, for one round-robin
  player only** (`m_iPlayerToCheck` cycles players).
- `SetWatchDelays()` (`Watcher.es`): delay interpolates **0.1 s at point
  blank → 5.0 s at `m_fIgnoreRange`**, rounded down to whole ticks. A far,
  idle enemy therefore raycasts for spotting at **0.2 Hz**; only a point-blank
  one reaches 10 Hz. Watchers also send `EStart`/`EStop` to the owner as the
  closest player crosses `max(1.5×IgnoreRange, m_fActivityRange)`, which is
  what wakes/sleeps the owner's `Active()`/`Inactive()` main loop
  (`EnemyBase.es` `MainLoop`, ll. 3218 ff.).
- In combat, the owner (not the watcher) calls
  `GetWatcher()->CheckCloserPlayer(m_penEnemy, GetThreatDistance())`
  (`Watcher.es:238`) — loops all *other* players, `SeeEntity()` (1 R) per
  closer candidate. Single-player: the loop body never raycasts (no other
  players). This matters: **the numbers below are single-player numbers;
  co-op multiplies the watcher/retarget terms by player count.**

### 1.3 `PerformAttack()` — the hot loop every ground enemy lives in

`AttackEnemy()` → `InitializeAttack()` once → `PerformAttack()` loop →
`StopAttack()` (`EnemyBase.es:2396–2640`). Per iteration:

1. `ShouldCeaseAttack()` — flags + one time compare. Cheap.
2. `CalcDist(m_penEnemy)` — 1 sqrt.
3. `m_fMoveFrequency = GetAttackMoveFrequency(fEnemyDistance)`
   (`EnemyBase.es:1046–1053`, virtual): **0.5 s if farther than
   `m_fCloseDistance`, else 0.25 s.** Path-following
   (`DT_PATHTEMPORARY/PERSISTENT`) forces 0.1 s.
4. `wait(m_fMoveFrequency)` — on wake (`EBegin`):
   - **Only if `CurrentTick() > m_fShootTime`** (i.e. a shot is due):
     `CheckCloserPlayer` (0 R in SP) + **1× `IsVisible(m_penEnemy)` (1 R)** +
     `call FireOrHit()`. `FireOrHit()` (`:2600`) does 2× `CalcDist` and, if in
     range+frustum, `CanHitEnemy` **or** `CanAttackEnemy` = **+1 R+**. If not
     fireable it just pushes `m_fShootTime += 0.25 s`.
   - If no shot is due: at most **1× `IsVisible`** and only in the
     `DT_PLAYERSPOTTED/DT_PATHTEMPORARY` states.
   - Destination bookkeeping: `CalcDistanceInPlaneToDestination()` (1 sqrt);
     on arrival at a spotted/path destination: +1× `IsVisible`, or
     `StartPathFinding()` / `FindNextPathMarker()` (see §1.4).
   - `SetSpeedsToDesiredPosition(...)` (virtual; a few `CalcDist` + trig) →
     `SetDesiredMovement()` (`:1137` — heading/translation desireds for the
     physics mover, no raycasts) → `MovementAnimation(ulFlags)` (selects
     walk/run/idle anim, `StartModelAnim(…, AOF_LOOPING|AOF_NORESTART)` —
     a no-op if already running).

**Net base rate, chasing a visible player at range (the common horde case):**
wake every 0.5 s; per wake ≈ 3–5 sqrt-class ops, 0–1 R (only on wakes where a
shot comes due, cadence set by `m_fAttackFireTime`/`m_fCloseFireTime`,
typically 1–3 s), +1 R+ on wakes that actually enter `Fire()`/`Hit()`.
**≈ 0.3–1.0 R/s and ≈ 0.1–0.3 R+/s per enemy, amortised.** In close range the
wake rate doubles (0.25 s) and the R+ rate rises with `m_fCloseFireTime`.

Events, not polling: `ETouch` → `CheckTouchForPathFinding()` (dot product;
only on a near-orthogonal wall hit does it call `StartPathFinding()` + 1×
`IsVisible(marker)`); `EWouldFall` → `CheckFallForPathFinding()` (same).
Neither fires per tick — they fire when the physics mover reports contact/edge.

### 1.4 Pathfinding — A* exists, but the hot path almost never runs it

`Common/PathFinding.h` + `Common/PathFinding.cpp` (293 lines):

- `PATH_FindFirstMarker` (`PathFinding.cpp`, `PATH_FindFirstMarker`):
  **does not run A\* at all.** Two `FindClosestMarker` scans — each iterates
  only the `NavigationMarker`s in the brush sectors the *entity* currently
  touches (`FOREACHSRCOFDST(en_rdSectors …)`) — then `EnemyBase::StartPathFinding()`
  (`EnemyBase.es:1234`) adds **1× `IsVisible(penMarker)`**. If that fails, it
  gives up to `DT_PLAYERSPOTTED`. Cost ≈ sector-local scan + 1 R.
- `PATH_FindNextMarker` → `FindPath()` is the real **A\*** over the marker
  graph: global static open/closed lists (`_lhOpen/_lhClosed`), linear-insert
  `SortIntoOpenList` (O(open) per insertion ⇒ O(N²) worst case over markers
  visited), Euclidean `NodeDistance` heuristic, then `ClearPath()` deletes all
  nodes. It runs **only when an enemy actually reaches a path marker while
  still not seeing the player** — i.e. lost-player navigation in marker-mapped
  (mostly indoor/temple) levels. Open-arena horde levels have few/no markers
  and enemies run `DT_PLAYERCURRENT` straight-line steering the whole fight:
  **P ≈ 0 in the horde case.** When it does run it is a single global,
  non-reentrant search (static lists) whose cost is a function of the level's
  marker graph size — unmeasurable without the level (§5).
- There is **no navmesh, no flow field, no steering/separation, no flocking**
  anywhere in `EnemyBase.es`. Enemies do not avoid each other in AI at all;
  separation is whatever the physics mover's entity-vs-entity collision gives
  for free (and bulls/Kleer explicitly damage things they touch, §3).

### 1.5 Other base costs worth budgeting

- `LockOnEnemy()` (`EnemyBase.es:2658`): used by Walker/Boneman-class firers.
  Spins at `m_fMoveFrequency = 0.05 s` = **every tick (20 Hz)** for
  `m_fLockOnEnemyTime`, doing `IsInPlaneFrustum` (cheap) + `SetDesiredMovement()`
  per tick — no raycasts. This is the highest *wake-rate* state in the base
  class, but each wake is trivial.
- `ChargeHitEnemy()` (`:2697`): `wait(GetAnimLength(charge anim))`, then touch
  checks. Negligible.
- `BeWounded`/`Death`/`Die`: one-off per hit/death, not per tick. Death spawns
  debris/body parts (`m_fBodyParts`, default 4) — a spawn burst, then those
  debris are themselves physics entities for their lifetime. Corpse fade:
  `autowait(m_fFadeTime)`, `autowait(6.0f)` etc. (`:2934–2946`).
- Animation state: exactly one `StartModelAnim` per state change in each
  subclass's `StandingAnim/WalkingAnim/RunningAnim` overrides; looping anims
  use `AOF_NORESTART`, so per-wake animation cost is a compare, not a restart.
  Skeletal/model animation *playback* cost is engine/render-side, per frame,
  per visible model — again the flat floor of §0, scaling with bone/vertex
  count, not with AI.

---

## 2. Per-enemy cost table (single-player, in combat, player visible, open ground)

All rows inherit §1. "Wakes/s" = AI procedure wakes. R = brush raycast
(`IsVisible`), R+ = model-aware raycast (`IsVisibleCheckAll`), P = A* search.
Projectile spawns are one-off entity creations on `Fire()` wakes only.

| Enemy (file) | Wake pattern | Raycasts (amortised) | P | Extra per-wake / per-fire work | Notes |
|---|---|---|---|---|---|
| **Enemy Base (generic)** `EnemyBase.es` | 2/s at range (0.5 s), 4/s close (0.25 s), 10/s pathing (0.1 s) | ~0.3–1.0 R/s; ~0.1–0.3 R+/s | 0 unless lost + on markers | 3–5 `CalcDist`-class sqrt ops/wake; `SetDesiredMovement` + anim select/wake | Watcher adds ≤1 R per 0.1–5.0 s (distance-scaled) out of combat |
| **Beheaded Kamikaze** — `Headman.es`, `HDT_KAMIKAZE` | Base, except `GetAttackMoveFrequency` override (`Headman.es:463`): **0.1 s (10/s) inside `m_fCloseDistance` (10 m)** | Same R as base; R+ ≈ 0 — `Fire()` for Kamikaze is an **empty branch** (`Headman.es:500`) | 0 (same) | `SetSpeedsToDesiredPosition` override (`:446`): +1 `CalcDist`/wake; at < `EXPLODE_KAMIKAZE` range it self-kills (`SetHealth(-10000)`, `EDeath`) — no projectile, no raycast | HP 19.5 (`:631`); run 10–12, close 10–12; `m_fAttackFireTime 2.0 / CloseFireTime 0.5` are moot (never fires). **Cheapest horde unit in the game: pure chaser + proximity fuse.** The 10 Hz close-range wake is its only above-base line, and each such wake is sqrt+trig only |
| **Beheaded Rocketeer** ("Rocketman") — `Headman.es`, `HDT_ROCKETMAN` | Base 2/s / 4/s | Base R; R+ on fire wakes | 0 | `RocketmanAttack()` (`:588`): `autowait(0.2+FRnd/4)` → anim → **1× `ShootProjectile(PRT_HEADMAN_ROCKETMAN)`** → `autowait(1.0+FRnd/3)`. Fire cadence `AttackFireTime 2.0 s` | HP 19.5; run 6–8. One projectile entity per ~2 s per Rocketeer — projectile is a separate movable entity with its own per-tick physics floor |
| **Beheaded Firecracker** — `Headman.es`, `HDT_FIRECRACKER` | Base | Base | 0 | `FirecrackerAttack()` (`:562`): **5× `ShootProjectile(PRT_HEADMAN_FIRECRACKER)`** at −16/−8/0/+8/+16°, spaced by four `autowait(0.05)` — i.e. 5 projectile spawns inside one `Fire()` | HP 19.5; the burst, not the AI, is the cost: 5 extra physics entities per volley |
| **Beheaded Bomberman** — `Headman.es`, `HDT_BOMBERMAN` | Base | Base | 0 | `BombermanAttack()` (`:513`): lobbed bomb via `ShootProjectile` after 0.2–0.45 s waits; death = `InflictRangeDamage` explosion (`:411–418`) | HP 19.5; `StopDistance 20`, `IgnoreRange 150` (gives up sooner). (Task said "Beheaded (Kamikaze + Rocketeer if separate)" — they are: one class, four `HeadmanType` values, `Headman.es:26–29`.) |
| **Kleer Skeleton** — `Boneman.es` | Base 2/s / 4/s (close distance is a huge **30 m**, so Kleer enter the 4/s band early) | Base R; R+ on fire/hit wakes | 0 | `Fire()` (`Boneman.es:262`): 2× `ShootProjectile(PRT_BONEMAN_FIRE)` (right hand, `autowait(0.35)`, left hand, `autowait(0.45)`, +0.6–0.93 s tail) — total Fire ≈ 1.4–1.7 s, during which the base loop is suspended in the sub-procedure. `Hit()` (`:277`): if < `BONES_HIT` → `HitWithBones()` (2× timed fist checks = 4× `CalcDist`, 0 raycasts, ≤2× `InflictDirectDamage`+`KickEntity`); else if < 10 m → `JumpOnEnemy()`: sets charge props (20 dmg, 15 speed) and `autocall ChargeHitEnemy()` | HP 125 (`:374`); attack run 10–13, close run 13–14; `AttackDistance 100`, `AttackFireTime 3.0 / CloseFireTime 2.0`. **No extra raycasts over base — Kleer's reputation cost is numbers × physics floor, not AI.** |
| **Biomechanoid, minor ("Soldier")** — `Walker.es`, `WLC_SOLDIER` | Base, but see Fire | Base R; R+ on fire wakes | 0 | `Fire()` (`Walker.es:327`): `LockOnEnemy` (20 Hz trivial wakes for the TOFIRE anim length) → **8 projectiles** (`PRT_CYBORG_LASER`, alternating arms; 4 on Easy) with a `LockOnEnemy` (0.1 s lock; 0.4 s Easy) between shots → `MaybeSwitchToAnotherPlayer()` (SP: no-op-ish) → FROMFIRE anim wait. One Fire ≈ 8 projectile entities + ~1–2 s of 20 Hz micro-wakes | HP 150 (`:478`); size ×1 |
| **Biomechanoid, major ("Sergeant")** — `Walker.es`, `WLC_SERGEANT` | Base | Base | 0 | `Fire()`: 2× `LockOnEnemy` (lock 0.5 s, 1.0 s Easy) + **2× `ShootProjectile(PRT_WALKER_ROCKET)`**. Fewer, heavier projectiles than minor | HP **750** (`:475`); scale set by `m_fSize`; `AttackDistance 150`, `StopDistance 15`, `IgnoreRange 300`, `AttackFireTime 3.0`. Per-tick AI ≈ minor; the port-relevant difference is model size/HP (time-alive ⇒ total integrated cost), not per-tick ops |
| **Sirian Werebull** — `Werebull.es`, via `EnemyRunInto.es` | **Replaces** base attack movement: `Fire()` → `RotateToEnemy()` at **0.1 s (10/s)** until facing within 15°, then `RunIntoEnemy()` at **0.1 s (10/s)**, then `RunAwayFromEnemy()` (one `wait(1.3 s)` inertia run) and repeat | **Higher than base:** `RunIntoEnemy` wake does `SeeEntity(m_penEnemy, CosFast(90°))` = **1 R per wake ⇒ up to 10 R/s** while charging, + 2× `CalcDist`/wake. `RotateToEnemy` wake: frustum only, 0 R | 0 (RunInto path never calls pathfinding; wall touch just ends the run) | Damage is **touch-driven, not Fire-driven**: `LiveEntityTouched()` (`Werebull.es:213`) on `ETouch` — throttled to 1 hit per entity per 0.25 s; `InflictDirectDamage(…, -aHitAngle*40)` + `KickEntity`. `Hit()` (horns, when base loop does invoke it) = 3× `CalcDist` over 0.6 s, 0 raycasts | HP 250 (`Werebull.es:306`); attack run **22.5–27.5** (fastest ground enemy here), close 15–20; `CloseDistance 7`, `AttackDistance 100`. **The Werebull is the raycast outlier: budget ~10 R/s per charging bull vs ~1 R/s per chaser.** In a bull-heavy wave this, not Kleer, sets the LOS budget |
| **Summoner (boss)** — `Summoner.es` (TSE boss; in TFE tree too) | Base loop + boss procedures; corporeal/immaterial teleport cycle (`InitiateTeleport`, `Immaterial`, waits of seconds) | Base R/R+ for its own attacks | 0 | See §3.3: per `Fire()` it does **2–3× `FindEntitiesNearBox` full-area scans** (`CountEnemiesAndScoreValue`, `RecalculateFuss`) + spawns a scheme wave as `SpawnerProjectile`s. Expensive per event, but events are seconds apart and there is exactly one of him | HP 15,000 (`SUMMONER_HEALTH`, `Summoner.es:40`) |

### Reading the table for a 3DS budget

- A "typical" horde of N chasers (Kleer/Kamikaze/Rocketeer mix) costs, in AI
  terms, roughly **N × (≤1 R + ≤0.3 R+ + ~8 sqrt-ops) per second** — i.e. at
  N = 50, on the order of **50 brush raycasts/s total**, spread unevenly.
  That is a *trivial* LOS load for any hardware; Serious Sam hordes were
  designed for 2001 PCs at 20 Hz and the code shows it.
- The costs that do **not** amortise, and therefore actually decide a port's
  enemy cap, are per-live-entity, per-tick: physics integration + brush/entity
  collision for every movable (enemy, projectile, debris, body part), model
  animation playback, and per-frame render/skinning. None of those numbers
  live in the `.es` files; they live in engine physics/render and in the
  model assets (§5).
- Burst costs cluster on `Fire()`: Firecracker 5-projectile volleys, Soldier
  Biomechanoid 8-laser volleys, Summoner waves (§3.3). A port budget should
  cap **live projectiles + debris**, not just live enemies.

---

## 3. Spawner mechanics — how active counts are capped in practice

### 3.1 `EnemySpawner.es` (539 lines) — the level-design cap

Class `CEnemySpawner : CRationalEntity`. Key properties (`EnemySpawner.es`
properties block): `m_penTarget` (a **template** enemy — `CheckTemplateValid`
requires `IsDerivedFromClass(pen,"Enemy Base")` and `m_bTemplate==TRUE`),
`m_ctTotal` ("Count total", default 1), `m_ctGroupSize` ("Count group",
default 1), `m_tmSingleWait` (default 0.1 s, clamped ≥0.05 in `Main()`),
`m_tmGroupWait` (default 0.1 s, clamped ≥0.05), `m_tmDelay`, inner/outer spawn
circle radii, `m_bDoubleInSerious` (on Serious difficulty: group size and
total ×2), `m_penSeriousTarget` (alternate template on Serious).

Types (`enum EnemySpawnerType`, `EnemySpawner.es:27–36`): `EST_SIMPLE`,
`EST_RESPAWNER`, `EST_DESTROYABLE`, `EST_TRIGGERED` (dispatched to the
`Respawner()` procedure), `EST_TELEPORTER`, `EST_RESPAWNERBYONE` (obsolete →
rewritten to `EST_MAINTAINGROUP` in `Main()`), `EST_MAINTAINGROUP`,
`EST_RESPAWNGROUP`.

Mechanics, from the procedures:

- `SpawnGroup()`: loop { `SpawnEntity(TRUE)`; `m_ctTotal--`; **if
  `m_ctTotal<=0` → `EEnd` (spawner destroys itself)**; if group size reached
  → `EReturn`; else `wait(m_tmSingleWait)` }. **`m_ctTotal` is a hard,
  spawner-lifetime budget — there is no infinite spawner in this class**
  except `EST_DESTROYABLE`, which spawns groups on `EActivate` until
  `EDeactivate`/`EStop` (still bounded by `m_ctTotal` inside `SpawnGroup`).
- `SpawnEntity(bCopy)`: `GetWorld()->CopyEntityInWorld(*m_penTarget, …)` at a
  throwaway far placement, `End()`, clears `m_bTemplate`, sets
  `m_penSpawnerTarget = this` for respawner-family types, `Initialize()`,
  then `Teleport(pl)` to a random point in the annulus
  `[m_fInnerCircle, m_fOuterCircle]` around the spawner, plus an optional
  `BET_TELEPORT` spawn effect entity. Cost per spawn = one full entity
  copy+init+teleport — a spike, throttled by `m_tmSingleWait` within a group
  and `m_tmGroupWait` between groups.
- `Respawner()` family: waits for `ETrigger`/`EStart`; thereafter a dead
  spawned enemy sends `ETrigger` from its spawner target back here
  (`HandleEvent` counts `m_iEnemiesTriggered++` for MAINTAINGROUP/
  RESPAWNGROUP only).
  - `EST_RESPAWNER`: one group per trigger cycle.
  - `EST_RESPAWNGROUP`: respawns a group only once
    `m_iEnemiesTriggered >= m_ctGroupSize` (whole group dead).
  - **`EST_MAINTAINGROUP` — the only true "cap the active count" mode:**
    `Main()` seeds `m_iEnemiesTriggered = m_ctGroupSize`, then forces
    `m_ctGroupSize = 1`; `Respawner()` after the first pass also forces group
    size 1. Each death increments the trigger counter and exactly **one**
    replacement is spawned per death (after `m_tmGroupWait` + a 0.1 s
    recovery `autowait`). Active count from this spawner therefore holds at
    ≈ its initial group size until `m_ctTotal` runs out. **The cap is
    per-spawner and authored, not global: a level's peak active count =
    Σ over simultaneously-triggered spawners of their group sizes (+
    MaintainGroup steady-states + directly-placed non-template enemies).
    No engine-global enemy cap exists in this code.**
- Triggered/Simple spawners are fire-and-forget: once triggered they emit
  their groups at the authored cadence regardless of how many are still
  alive. Peak load is thus a *level-authoring* property (overlap of waves),
  which is exactly the part that lives in `.wld` files (§5).

### 3.2 Enemy-side feedback into spawners / music ("fuss")

`EnemyBase::AddToFuss()` (`EnemyBase.es:857`) registers the enemy in the
level `MusicHolder`'s `m_cenFussMakers` list; `ShouldCeaseAttack()` gives up
if no fuss for `m_tmGiveUp`. This is a list add + timestamp, not a cap.

### 3.3 Summoner (`Summoner.es`, 1,416 lines) — a boss that *is* a spawner, with a real dynamic cap

- Templates: 3 groups × up to 6 template pointers
  (`m_penGroup01Template01…06` etc., `SUMMONER_TEMP_PER_GROUP 6`), chosen by
  `GetRandomTemplate(iGroup)`.
- Wave table `aiSpawnScheme[6][7]` (`Summoner.es:53–58`): rows keyed by
  remaining health % (100/90/70/50/30/15), each giving (min,max) spawn counts
  for groups 1–3 — e.g. full health: 4–7 from group 1 only; at 15%: 1, 2–4,
  2–3 across groups. Scheme advances in `ReceiveDamage` by health thresholds.
- `Fire()` (`Summoner.es:830` ff.): if `m_bFireOK`, for each group roll
  `iToSpawn ∈ [min,max]`, `LaunchMonster(AcquireTarget(), template)` per
  monster — `LaunchMonster` creates a `SpawnerProjectile` entity that flies
  to a random spawn marker (`AcquireTarget` picks among `m_iSpawnMarkers`
  `SummonerMarker`s) and materialises the copy there. **Dynamic cap:**
  after every single spawn it recomputes
  `fTmpFuss = (spawnedScore + existingScore) × FussModifier(totalCount)` with
  `FussModifier(n) = 0.995 + 0.005·n^2.8` and **breaks the wave** if
  `fTmpFuss > m_fMaxCurrentFuss` (interpolated between
  `m_fMaxBeginFuss 10000` and `m_fMaxEndFuss 60000` over the fight).
  `RecalculateFuss()` (same formula over `CountEnemiesAndScoreValue`) sets
  `m_bFireOK = FALSE` above max fuss, re-enables only below 40% of max (or
  after >7% max-health damage since last spawn). If firing is not OK, `Fire()`
  still spawns a trickle: enough to bring the area to 6 enemies
  (`ceil((6−count)/2)`, minimum 1).
- The scans behind this — `GetWorld()->FindEntitiesNearBox(controlAreaBox, …)`
  in `RecalculateFuss`, `CountEnemiesAndScoreValue`, `KillAllEnemiesInArea`
  — are **O(entities in the boss arena box)** and run per `Fire()`/per fuss
  recalculation, not per tick. One Summoner ⇒ negligible amortised cost;
  the spawned wave members then cost their normal per-enemy rate.
- On death: `KillAllEnemiesInArea` sends `EDeath` (10,000 close-range damage)
  to every non-template enemy in the control area — the arena self-cleans.

---

## 4. Census of spawner / enemy placements in the FREE content

Method: `unzip -l` on every `.gro` in the two named source trees, `find` for
`*.wld` across the whole `TX` tree, and inspection of `Levels/`, `Demos/`,
`Scripts/`, `Data/` as shipped on disk.

### 4.1 There are no levels. Precisely:

| Location checked | Result |
|---|---|
| `TX/SamTFE/SE1_10b.gro` (4,894,048 bytes, 114 files) | **Textures only**: 105× `.tex` + 9 directory entries (`Textures/`, `TexturesMP/` — computer-map level portraits `Level00–14.tex` and interface icons). **0 `.wld`, 0 classes, 0 models, 0 entities.** The `SamTSE/SE1_10b.gro` is the same 114-file archive. |
| `OFF/SE1_10.gro` (146,413,711 bytes, 2,151 files) | Full asset pack — `Classes/` 154 (`.ecl` stubs), `Models/` 866, `ModelsMP/` 443, `Textures/` 240, `TexturesMP/` 111, `Sounds/` 87, `SoundsMP/` 60, `Data/` 40, `DataMP/` 19, fonts/shaders/thumbnails — and **0 `.wld` / 0 `.wls`**. Levels are not in this archive either. |
| `TX/SamTFE/Levels/` | Empty except `.gitkeep`. |
| `TX/SamTSE/Levels/LevelsMP/` | **Not levels**: it holds the demo *recordings* (below), `Default.ini` only. |
| `OFF/Levels/` | Contains a single placeholder entry (`empty`). |
| Whole `TX` tree `find -name "*.wld"` | **0 files.** |

**⇒ Spawner/enemy placement census of free content = 0 spawners, 0 placed
enemies, 0 triggers, in 0 levels.** Placements are serialised entity data
inside binary `.wld` world files; no `.wld` ships in either repo, so there is
nothing to census. This is a property of the free distribution (source +
asset pack, levels are retail data), not a gap in the search.

### 4.2 What DOES exist that touches levels/enemies

1. **Level *names* referenced by scripts (no geometry, no placements):**
   - `TX/SamTFE/Scripts/Game_startup.ini`: (no `sam_strFirstLevel` — TFE
     startup differs); `TX/SamTSE/Scripts/Game_startup.ini`:
     `Levels\LevelsMP\1_0_InTheLastEpisode.wld`, `Intro.wld`,
     `Technology\TechTest.wld`.
   - Dedicated-server rotations name, TFE: `Levels\01_Hatshepsut.wld`,
     `Levels\KarnakDemo.wld`, `Levels\DeathMatch\DesertTemple.wld`
     (`Scripts/Dedicated/*/init.ini`); TSE: `Levels\LevelsMP\1_1_Palenque.wld`
     and 8 deathmatch `.wld`s (`Yodeller`, `DM_LittleTrouble`, `Hole`,
     `Fortress`, `RedStation`, `DM_TheLostTomb`, `KuntaKinte`,
     `WeGotSkullsNBonesToo`) in `DefaultFragmatchSE`/`DefaultScorematchSE`.
   - `DemoCoop` (TFE) cycles `KarnakDemo` at difficulties 1→2→3
     (Normal/Hard/Serious) — evidence a demo level existed in the retail/demo
     distribution; the `.wld` itself is not in this repo.
2. **Demo recordings (inputs + camera, not worlds):**
   `TX/SamTFE/Demos/` and `TX/SamTSE/Levels/LevelsMP/` each contain
   `auto-demo0001.dem`, `auto-demo0002.dem`, `auto-demoMP0001.dem`,
   `auto-demoMP0002.dem` (+ `.des/.ini/.tex` thumbnails; `auto-demo0003` is
   description-only). `.des` names: "Dunes", "Suburbs", "Memphis Suburbs",
   "Metropolis Coop", "Karnak Peaceful Night Coop". A `.dem` cannot be
   replayed or mined for placements without its `.wld`.
3. **The complete enemy/spawner *code* census** — i.e. every enemy class that
   a retail level *could* place — is the `EntitiesMP/*.es` tree itself
   (~150 entity classes, incl. all of §2 plus `Grunt`, `Scorpman`, `Eyeman`,
   `Dragonman`, `ChainsawFreak`, `Beast`, `Demon`, `Devil`, `Elemental`,
   `ExotechLarva`, `Fish`, `Gizmo`, `Guffy`, `Santa`, …). Class stubs
   (`.ecl`, 51–65 bytes each) for all of them are in `OFF/SE1_10.gro:Classes/`.
4. **Enemy *assets* without placements:** `OFF/SE1_10.gro` ships the models,
   textures, sounds and animations for the retail enemy roster
   (`Models/Enemies/…`, `ModelsMP/Enemies/…` — e.g. WereBull, Summoner model
   trees also mirrored under `TX/…/Sources/Models{,MP}/`). Assets exist;
   authored encounters do not.
5. `TX/…/Data/` and `Scripts/` contain no encounter data: `Data/` = input-feel
   configs (`IFeel.txt`, `Logitech.ifr`, `Default.ifr`), player vars, editor
   tips; `Scripts/` = menu/GFX/net/dedicated-server configs as above.

---

## 5. What remains unmeasurable without retail `.wld` files — stated exactly

1. **Peak and typical simultaneous active-enemy counts per encounter**, for
   every retail level. This is Σ(group sizes of concurrently triggered
   spawners) + MaintainGroup steady-states + hand-placed enemies, all of
   which are serialised only in `.wld`. No script, demo, or asset in the free
   content encodes any of it. Any "Sam throws N enemies at you" number must
   come from retail `.wld` parsing or from instrumented play, not from this
   source tree.
2. **Per-level spawner parameters**: every `m_ctTotal`, `m_ctGroupSize`,
   `m_tmSingleWait/GroupWait/Delay`, spawn-circle radii, template choice,
   and spawner type per placement; likewise which levels use
   `EST_MAINTAINGROUP` at all, and Summoner arena parameters
   (`m_fMaxBeginFuss/EndFuss` overrides, template groups, marker counts).
3. **Navigation-marker graph size and layout per level** — therefore the
   real cost/frequency of the one expensive AI operation, the `FindPath` A*
   (§1.4), and how often enemies fall into `DT_PATHTEMPORARY/PERSISTENT`.
4. **Brush/BSP complexity per level** — therefore the real per-raycast cost
   of `IsVisible`/`IsVisibleCheckAll` (sector/portals crossed per ray) and
   the per-tick physics collision cost, both of which scale with world
   geometry that only exists in `.wld` (plus its compiled BSP).
5. **Trigger topology**: which triggers fire which spawners, secret/ambush
   wiring, and wave overlap timing — the difference between "50 enemies in a
   level" and "50 enemies alive at once".
6. **Empirical validation of this model**: actual AI/physics/render split at
   horde peaks (needs a retail build + levels + profiler). The model above
   bounds the *AI* term from code and shows it is small and amortised; it
   cannot bound the physics/render floor, which is the term that will set a
   3DS enemy cap in practice.
7. Demo `.dem` files cannot substitute for any of the above: they are
   input recordings keyed to the missing worlds (`KarnakDemo.wld` etc.).

**Bottom line for the port question:** from code alone, Serious Engine 1 enemy
AI is cheap by construction — 20 Hz ticks, cooperative procedures that sleep
0.25–0.5 s between thinks, distance-throttled watchers, ≤~1 LOS raycast/s per
ordinary enemy (≈10/s only for a charging Werebull), and an A* that the horde
case never invokes. The unknowns that decide feasibility — authored peak
counts and per-tick physics/render cost at those counts — are exactly the
contents of the retail `.wld` files that the free distribution does not ship.
