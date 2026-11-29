# Vertigo Save / Load — Implementation Reference

Everything routes through one C++ subsystem: **VTGSave Coordinator**.

> **This file is the Blueprint node reference** — which node, which pins, which graph. It is NOT the
> maintenance guide, and `SaveSystemMaintenance.zh-CN.md` is not a translation of it.
>
> - **Wiring a graph?** You are in the right place.
> - **Building levels, adding actors, changing a BPLM, wondering what will break a save, or looking
>   for the editor autosave switch?** → [存档系统 · 维护文档](SaveSystemMaintenance.zh-CN.md)
> - **Why any of it is built this way?** → [FreeSaveSystemReview.zh-CN.md](FreeSaveSystemReview.zh-CN.md)
>
> Sections below dated before 2026-11-20 predate free-roam saving, the per-map progress container,
> the GameInstance snapshot and universal destruction tracking. The lines that those changes made
> wrong have been corrected in place; anything else here still describes current behaviour.

Chinese usage and maintenance guide for combat checkpoints: [战斗临时存档：使用与维护](CombatCheckpointGuide.zh-CN.md).

2026-11-25: slots 10 and 11 are now independent channels, not a rotating pair. Slot 10 is replaced on map/stage entry; slot 11 is replaced by `StoryCheckpoint(SubStage)` or `SaveFlagCheckpoint(CheckpointId)` on a level manager. The latter captures existing progress values without changing SubStage. Both are read-only for players. The terminal lists these two first, newest first, with 96 px rows versus 80 px manual rows. Slot 0 remains the separate combat retry checkpoint.

`SetCurrentStage` also queues same-map stage changes. Loading cover blocks writes, so setting the destination stage before travel cannot save the departing map as the new stage. Main menu saves are rejected. Additional utility maps can be listed under `[/Script/Vertigo.VTGSaveCoordinator]` using `+StoryAutoSaveExcludedMaps=MapShortName` in DefaultGame.ini.

---

## 0. Get the Coordinator (do this in every graph that saves/loads)

Node: **Get Game Instance Subsystem**
- In the node's **class dropdown**, pick **VTG Save Coordinator**.
- Its output pin (blue object) is the Coordinator. Plug it into the **Target** pin of every save node below.

> Get it fresh in each graph. Do NOT promote it to a variable that lives across level loads.

---

## 1. Node reference (exact names, pins, return types)

All of these have a **Target** pin = the Coordinator from step 0.

| Node | Input pins | Returns |
|------|-----------|---------|
| **Save To Slot** | `Slot` (int), `User Label` (string) | `bool` (success) |
| **Load From Slot** | `Slot` (int) | `bool` |
| **Auto Save** | — | `bool` |
| **Load Auto Save** | — | `bool` |
| **Has Auto Save** | — | `bool` |
| **Delete Slot** | `Slot` (int) | `bool` |
| **Does Slot Exist** | `Slot` (int) | `bool` |
| **Get All Slot Metas** | — | `Out Metas` (array of **VTG Slot Meta**) |
| **Get Auto Save Slot** | — | `int` (it's 0) |
| **Set Persistent Int** | `Key` (Name), `Value` (int) | — |
| **Get Persistent Int** | `Key` (Name), `Default Value` (int) | `int` |
| **Set Persistent Name** | `Key` (Name), `Value` (Name) | — |
| **Get Persistent Name** | `Key` (Name) | `Name` |
| **Clear Persistent Flags** | — | — |
| **Save Checkpoint** | `Checkpoint Id` (Name), `Respawn Transform`, `Order` (int) | `bool` (false = older than the current one) |
| **Retry From Checkpoint** | — | `bool` |
| **Get Resume Checkpoint** | — | `Name` (None = normal level start) |
| **Get Resume Checkpoint Order** | — | `int` |
| **Clear Checkpoint** | — | — |

**Bindable events** (red, for Blueprint-only systems — see §6):
`On Save Subsystems (Slot)`, `On Load Subsystems (Slot)`, `On Slot Saved (Slot)`, `On Slot Loaded (Slot)`.

**VTG Slot Meta** struct fields (from `Get All Slot Metas`, for a load menu):
`Slot Index` (int) · `Display Label` (string) · `Stage` (Name) · `Level Name` (string) ·
`Save Time Utc` (DateTime) · `Save Version` (int) · `Is Valid` (bool — false = empty slot).

---

## 2. Variables / components you must create

| Where | What to add | Type | SaveGame? | Notes |
|-------|-------------|------|-----------|-------|
| Player **Pawn** | Add Component → **VTG Player Progress Component** | (component) | — | Holds the saved player stats below. |
| └ inside that component | `Health` | float | ✅ (already) | Built in. |
| └ | `Max Health` | float | ✅ (already) | Built in. |
| └ | `Counters` | Map\<Name,int\> | ✅ (already) | Free-form ints/currencies. |
| └ | `Flags` | Map\<Name,bool\> | ✅ (already) | Free-form one-off bools. |
| Player BP | `Is Dead?` | bool | no | Gates the restart key. You already have this. |
| Any actor that must persist | the **VTG Saveable** interface | (interface) | — | Class Settings → Implemented Interfaces. |
| └ that actor's vars | each var to persist | any | ✅ **you must tick it** | Tick **SaveGame** in the var's Details panel. |
| └ optional | **Event On Save Restored** | (interface event) | — | Fires right after a load put the vars back. Restoring a var doesn't re-run what normally reacts to it — re-apply the visible result here (show the weapon, open the door). |
| `BP_Player_Sa` | VTG Saveable + `CurrentMeleeWeapon` | E_MeleeType | ✅ (done) | **On Save Restored** → `EquipMeleeWeapon(CurrentMeleeWeapon)`, so the hammer comes back after Retry / Load. The player is saved under the fixed id `VTG.Player`. |
| Pickups (`BP_Hammer`) | the **VTG Saveable** interface | (interface) | — | Nothing else needed: a level-placed saveable actor that was **destroyed** before the save (picked up) is destroyed again on load, so it doesn't reappear next to the restored item. |

> **The one variable rule:** a value is only saved if it lives on a saved object
> (the Progress Component, or a **VTG Saveable** actor) **and its `SaveGame` box is ticked.**
> Untick = not saved. A var on a random actor with no interface = not saved.

---

## 3. Manual save / load

**Save:**
`Get Game Instance Subsystem (VTG Save Coordinator)` → **Save To Slot** (`Slot` = 1, `User Label` = "My Save").

**Load:**
`Get Game Instance Subsystem (VTG Save Coordinator)` → **Load From Slot** (`Slot` = 1).

---

## 4. Checkpoints + death "Retry"

A checkpoint is the autosave slot (0) plus three persistent flags (checkpoint id, level, order),
so it rides on everything in this doc. Two ways to set one:

**A. Place a checkpoint (usual way).** Drag **VTG Checkpoint** (`AVTGCheckpoint`) into the level.
- The green **box** is the trigger: when the player walks in, the game autosaves.
- The green **arrow** (`RespawnPoint`) is where - and facing which way - the player respawns.
  Move/rotate it in the viewport. Retry puts the player on the arrow, NOT where they were standing
  when they crossed the box (they could have been mid-fall).
- **Checkpoint Id**: unique in the level (empty = actor name). BPLM reads it back (section 5).
- **Order**: higher = further along. Walking back into an earlier checkpoint does nothing.
- **Required Stage**: empty = every stage.
- A checkpoint placed on the PlayerStart saves as the level begins.
- Override **Can Activate** to block saving at bad moments; **On Checkpoint Reached** for a toast/sound.

**B. From a BPLM at a story beat** (end of a cutscene, start of a fight):
`...Coordinator` → **Save Checkpoint** (`Checkpoint Id`, `Respawn Transform`, `Order`).
(Plain **Auto Save** still works too - Retry treats any autosave of the current level as its checkpoint.)

**Death screen:** `WBP_Death` derives from C++ `UVTGDeathScreen`. Buttons are bound by name:
`RetryButton` → **Retry From Checkpoint**, `MainMenuButton` → opens `Main Menu Level`
(Class Defaults, set to `M_MainMenu`). The **R** key also retries. Restyle freely, keep the names.

**Retry From Checkpoint** (callable from anywhere):
fades to black → reloads this level's checkpoint (no tunnel loading video) → fades back in after
player/actors/quests/inventory are restored. If this level has no checkpoint yet, it restarts the
level from the top in the same stage.

What a retry gives back: player at the respawn arrow, health full (BP `Health` resets with the
level), inventory and quests as they were at the checkpoint, every enemy alive again (the fight is
retried as a whole).

**New game:** call **Clear Checkpoint** (deletes slot 0 and the checkpoint flags), otherwise
"Continue" / Retry would find the previous run's checkpoint.

---

## 5. Resume mid-scene on reload WITHOUT changing Stage

**Checkpoint levels: branch on the checkpoint id.** A retry reopens the whole map, so the BPLM's
intro sequences / dialogues would play again. In BPLM's **On Stage Begin**, call
**Get Resume Checkpoint** (on the BPLM itself - it's on `VTG Level Manager Base` - or on the
Coordinator) and **Switch on Name**:
- `None` → normal level start, play the intro.
- a checkpoint id → skip what the player has already seen and set the level up for that point
  (e.g. `SewerLairDrop` → skip straight to the lair). It's valid from BeginPlay on, for the whole
  stay in the level.

The older per-flag pattern below still works (BPLM_L2StreetBarFight uses it); use it when you need
state that isn't tied to one checkpoint.

Use a Persistent flag, because changing Stage destroys stage-gated actors, and because a flag is
restored **before** the map opens (so BeginPlay can read it). Actor/Progress/Narrative/ISX state is
only restored **one tick after** load — too late for a BeginPlay decision.

**A. When the phase begins** (e.g. `OnFinished_CombatIntro`), BEFORE **Auto Save**:
`...Coordinator` → **Set Persistent Int** (`Key` = `L2StreetFightPhase`, `Value` = `1`)
→ then **Auto Save**.

**B. On level start** (in BPLM, before your existing intro Branch):
`...Coordinator` → **Get Persistent Int** (`Key` = `L2StreetFightPhase`, `Default Value` = `0`)
→ **Branch** (Condition: the result `== 1`)
- **True** → initialize NPCs, then call **EnterCombat** (combat setup, skipping the sequences).
- **False** → check for `2` (completed fight); otherwise play the intro as normal.

**L2 street fight (2026-10-14):** `L2StreetFightPhase` is `0` = intro, `1` = combat,
`2` = after fight. The BPLM's **L2FightState** component explicitly shows and places FemaleClient
and places/stops the player in `OnFinished_AfterFight`, after Sequencer restores its old state.
The final transforms are editable on that component. On a phase-2 load it waits for
**On Slot Loaded** before rebuilding NPC state; it preserves the saved player transform and
removes the combat enemy/arena. `L2StreetFightAfterDialoguePending` tracks whether the post-fight
conversation still needs to run, since Narrative saves quests but not an active dialogue.
Completion updates the flags in memory; the existing autosave cadence is unchanged, and the
next manual/autosave records them. Saves created before this fix still contain their old phase;
a phase-1 save continues to resume combat.

> Make **EnterCombat** a Custom Event holding your combat-setup nodes (set phase, teleport enemy to
> front, equip, set view target). Call it from BOTH `OnFinished_CombatIntro` and the Branch above.

`Key` strings are arbitrary but must match exactly between Set and Get. Use one per phase
(`L2StreetFightPhase`, `L2BarPhase`, ...). `1` here just means "combat reached"; use 0/1 like a bool
or an enum index for more phases.

---

## 6. Inventory (ISX)

The player's ISX inventory (items, ammo, shortcuts, equipped item) is saved into the slot by the
Coordinator itself (save version 2) - no Blueprint hookup needed. The melee weapon (hammer) is not
an ISX item; it is saved on `BP_Player_Sa` (section 2).

**On Save Subsystems / On Load Subsystems** stay available for any other Blueprint-only system that
needs to write its own file next to the slot.

---

## 7. Timing & gotchas (the rules that bite)

- **Restored BEFORE map opens** (readable in BeginPlay): the **Stage**, the **Persistent Int/Name**
  flags, the **GameInstance's own Blueprint variables** (`Leashed?` and the rest), and the per-map
  progress container.
- **Restored IN EACH BPLM's BeginPlay**, before Blueprint ReceiveBeginPlay and OnStageBegin: that
  level manager's own progress snapshot.
- **Restored ONE TICK AFTER map loads:** Player Progress Component, **VTG Saveable** actor vars,
  destroyed-actor removal, Narrative quests, ISX inventory. Do not read these in BeginPlay.
- **Stage vs flag:** Stage = "where in the level / what spawns & self-destroys."
  Persistent flag = "sub-progress within a stage." Use a flag for skip-the-intro.
- **One slot = several files** (`VTG_Slot_N`, `VTG_Manifest_N`, `VTG_Narrative_N`) written
  together. Remove with **Delete Slot**, never by hand.
- **Reserved slots: 0 (combat checkpoint), 10 (map/stage entry), 11 (story checkpoint).** Manual saves are
  **1–9 only** — `IsManualSlot` is the one place that answers this, so ask it rather than hardcoding.
- **Destruction is NOT opt-in.** Any map-placed actor the game destroys is remembered as destroyed,
  whether or not it implements VTG Saveable; a dead combat actor counts as destroyed too. Only an
  actor's *own saved state* needs the interface.
- Destruction is applied when restoring a save in its destination map. Ordinary OpenLevel travel
  currently does not restore old per-map destruction records. Do not use Destroy as a temporary
  visibility switch: a save made in that map will retain the deletion on load. Use Hidden for staging.
- Arrival autosaves are queued during BeginPlay, before PostLoadMap. Only PreLoadMap cancels the
  departing world's pending work; PostLoadMap must preserve the destination's queued autosave.

## Terminal SAVE / LOAD

The existing terminal menu filters ITEM from its runtime tab list and adds one SAVE / LOAD
entry (reserved index 254). Original assets and existing content page indices are preserved.
Opening the tab never saves. It opens `UVTGTerminalSavePage` inside the same widget switcher.

The page copies the authored mail screen rectangle (`Overlay_1` / `OverlayForMail`) and clips
all content inside it. The original terminal frame image is copied from the mail page background and placed behind this rectangle. Left: scrollable slots;
right: location, timestamp and save description; bottom: Save Game, Load Game, Cancel and Close.
The selected slot is highlighted. The latest existing save is initially selected, otherwise slot 1.

Slot 0 is a read-only automatic checkpoint. Slots 1..9 support manual saves. Empty slots cannot
be loaded. Saving over an existing slot and loading a slot require a second explicit confirmation;
selecting another slot, cancelling or closing the terminal cancels the pending action.
Results and write/load failures are shown inline. Loading uses `LoadFromSlot`, closes the terminal
UI and releases pause/UI-only input before map travel completes. No additional main-menu UI is added.

`SaveTerminalSlot(Slot, Result)` validates manual slots and transition state before calling the
existing save coordinator. Manual saves also capture the player's actual Blueprint Health, while
checkpoint retry keeps its existing health reset behavior. Map/stage, inventory, quests, persistent
progress flags and opted-in VTGSaveable actors remain handled by the existing coordinator.
Unregistered enemy or arbitrary sequence state is not an automatic world snapshot.

The page is never added directly to the viewport. Owner visibility changes and the explicit terminal Close action hide it; reopening refreshes slots and resets confirmation state.

Verification: `-run=VTGAlleyRepair -TerminalSave -VerifyOnly` checks the real terminal blueprint,
repeated construction, screen geometry/clipping, slot protection, empty-load behavior, overwrite/load
confirmation, close/reopen behavior, and player position/health serialization. No user save slots
are written by these tests. Add `-AllowCommandletRendering -PreviewFile=<absolute PNG path>`
(without `-nullrhi`) to render the actual UMG page. This is not a full in-game load/playthrough test.

The 3D terminal prop visibility must not control the 2D terminal page: inventory can open while the prop remains hidden. The frame regression verifies the original terminal texture and UI visibility with the prop hidden.



## BPLM progress snapshots (2026-10-09)

New saves capture level-manager Blueprint value progress (bool, number, enum, name, string, text,
value-only structs and arrays/sets/maps of those types),
plus the common BPLM GeneralLevelPhase. Runtime references and common camera/input/sequence locks
are deliberately rebuilt, not deserialized. Actor identity must match in the saved map — set
`LevelManagerSaveId` so it survives the actor being deleted and replaced. The class no longer has to
match exactly: a snapshot written by an **ancestor** class still loads (so moving, renaming or
reparenting the BPLM asset is safe), and a genuine mismatch is dropped with a Warning rather than
silently.
The coordinator restores progress before world BeginPlay; the native manager also restores before
Blueprint ReceiveBeginPlay/OnStageBegin for actors initialized later. Restoration is idempotent.

BlackMarketEntrance now records the intro, mail notice, distant argument, and meeting sequence
entries using EnterSavedStoryEvent. Entries already present in a loaded snapshot are suppressed;
unplayed entries and new-game starts retain the original flow. These are entered-event flags,
not a serialization of an in-flight dialogue/latent sequence. Save at a settled terminal interaction.
Player mail context and BP_0ISXInteractiveCollision CanInteract? are also saved; interaction component
state is refreshed after world initialization, preserving the story's exit lock/unlock.

Old slots still load, but contain no BPLM snapshot or entered-event ledger. They cannot reconstruct
past event completion. Create a new save after reaching the desired progress with this build.
Other maps receive BPLM value persistence; their unconditional story entry graphs need explicit
EnterSavedStoryEvent gates where replay suppression is required. UObject references, latent actions,
and arbitrary Blueprint DoOnce internals are not a general-purpose world snapshot.

Regression: VTGAlleyRepair -LevelProgress -VerifyOnly (in-memory save roundtrip, real entrance BP,
restored vs future events, fresh new game, coordinator early lookup, duplicate restore guard).
Blueprint backup: Saved/QA/LevelProgressBefore/BPLM_BlackMarketEntrance.uasset.

## Shared combat encounter checkpoints (2026-10-24)

The existing coordinator remains the save system. `AVTGLevelManagerBase` now exposes:

- **Save Encounter Checkpoint** (`Checkpoint Id`, `Resume Event`, `Respawn Transform`, `Order`).
  Call once after pre-fight dialogue and before enemy attacks become enabled. Resume Event must
  name a parameterless custom event on that BPLM. Check its bool result if showing save status.
- **Set Encounter Resume Event** (`Resume Event`). At victory, switch subsequent saves to a
  separate completed-scene rebuild event. This does not overwrite the existing pre-fight autosave.
- **Is Resuming Encounter**. True during the synchronous rebuild entry. A Save Encounter Checkpoint
  reached from this entry succeeds without writing again, preserving the original retry snapshot.
- **Excluded Progress Variables**, in BPLM Class Defaults: opt out temporary variables by name.

An encounter record is part of the existing BPLM snapshot in both autosaves and manual saves.
On load, progress is restored before BeginPlay. A valid saved encounter entry suppresses
OnStageBegin (Blueprint BeginPlay still runs to initialize common player/controller references).
The rebuild event is dispatched once from OnSlotLoaded, after pawn transform, inventory and
Narrative quests have loaded. It must explicitly reconstruct enemies, bindings, arena barriers,
companion pose and gameplay mode; saved values do not execute their original side effects.
Never put intro dialogue or cinematics in the combat rebuild event.

BlackMarketStreet is connected: InitializeAlleyCombat's existing shared DoOnce saves
L4_AlleyFightStart (order 100) at the player's current transform, then initializes all three goons.
VTG_ResumeAlleyFight bypasses the stage intro, rebuilds alley/Drone/arena setup and calls the
existing combat entry, which resets the count to 3 and binds each enemy exactly once.
AfterAlleyFightComplete selects VTG_ResumeAfterAlleyFight for subsequent saves and records
L4_FightHappened?=true. The completed rebuild removes enemies, restores the alley trigger until L4_AlleyExitReady is saved, hides the
story goons and restores companion following without replaying dialogue. The existing post-fight
dialogue remains unchanged during normal play. This change adds the pre-fight autosave only;
victory does not immediately overwrite it while the post-fight dialogue is running.

Value-only structs/containers are now included automatically. UObject/actor/component references,
delegates, latent actions, active dialogues and DoOnce internals remain excluded. Common BPLM_C
camera/input bookkeeping is excluded unless a safe value property is explicitly marked SaveGame.
Do not use this API to snapshot an active conversation; save at stable story boundaries.

Existing saves remain readable. Missing new fields use the previous normal stage-entry behavior;
they cannot infer the intended encounter or recover missing past progress. Make a fresh save at
the fight boundary to test this feature. Existing L2 phase-based and sewer checkpoint flows are
left in place; other maps can adopt the two explicit rebuild entries as needed.

Verification: `-run=VTGBlackMarketCombat -Checkpoints -VerifyOnly` checks the actual BPLM graph,
in-memory SaveGame roundtrip for dialogue flags/array/transform, transient exclusions, one-shot
resume, no overwrite during resume, completed entry and legacy records. It also reruns the real
three-goon death/de-duplication and player damage regressions. No user's disk save slots are used.
Asset backup: Scripts/CombatCheckpoints/Backup/BPLM_BlackMarket.uasset.

## Main menu Continue (2026-10-09)

WBP_MainMenu now inherits VTGMainMenu and retains the original button tree, art, and new-game graph.
The existing Button is Continue; it is disabled without a readable save whose map is present in the
asset registry. GetLatestValidSlot compares actual payload timestamps across autosave and manual
slots; ContinueLatestSave uses the existing LoadFromSlot pipeline, including BPLM restore.
Map lookup uses AssetRegistry rather than loose-file scanning so cooked IoStore builds work.
The button's visible label is editable in the Widget Blueprint as before.

Windows build: Development; startup M_MainMenu; 14 mainline maps explicitly cooked; sewer, bunker, test, film-booth and old maps are NeverCook.
Final output requested on D:/VertigoBuilds/2026-10-09. Saved user slots are not included in the build.

Exact build map manifest: D:/VertigoBuilds/2026-10-09/IncludedMaps.txt.

### L2 street fight and sewer boss adoption (2026-10-24)

L2 now saves `L2StreetFightStart` at order 100 after the intro and phase-1 write, before
combat activation. `VTG_ResumeL2StreetFight` restores scene/NPCs/arena without replaying
intro sequences. Completion selects `VTG_ResumeAfterL2StreetFight` and retains the existing
post-fight dialogue-pending handling. Shared resume runs inside OnSlotLoaded; it does not
wait for another slot-loaded notification.

Sewer `StartBossEncounter` now saves `SewerBossFightStart` at order 100 before enabling
boss AI/damage. AI stays dormant during pending world restoration. Resume reconstructs
the arena and starts the fresh boss, preserving saved BPLM egg count/IDs and story values.
Death selects `VTG_ResumeAfterSewerBossFight` for subsequent saves. This suppresses the fresh
boss and restores switch/door state from `L3_CheckpointDoorOpened` / `L3_CheckpointPassedDoor`.
Existing SewerStart/SewerLairDrop checkpoints and legacy L2 phase routes remain compatible.
Victory changes future snapshot routing without immediately replacing the pre-fight autosave.

Verify with `-run=VTGBlackMarketFollowup -EncounterVerify`. Details, backups and limits:
Scripts/EncounterCheckpoints/RESULT.md. Verification uses memory saves, not user save slots.
