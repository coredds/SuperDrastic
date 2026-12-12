# Six quick fixes for players (implementation plan)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** six small player-facing fixes (mic steps, WFC settings, sharp shaders, deleting a state, cheat regions, a
real blow), each on its own branch with a test that fails without it.

**Architecture:** BananaDS fixes branch from `4ecd12b` in SuperDrastic, each in its own git worktree under
`D:\projects\wt\`; the mic fix has a BananaOS branch from `origin/main` in BananaLinux too. Builds and deploys use the
foundation branch's `bananads/tools/build-device.sh` / `deploy-device.sh` (copy them into the worktree's build, don't
commit them on the fix branch).

**Tech Stack:** C/C++17 (BananaDS, banana-ui), busybox ash (launchers), CMake/ctest, BananaOS's `make` test targets.

**Spec:** `bananads/docs/superpowers/specs/2026-12-12-quick-fixes-design.md` (on `bananads/foundation`).

## Global Constraints

- SuperDrastic fix branches from `4ecd12b` (`release/0.6.0-bananads` `b735f96` + the PC build fix); BananaLinux
  branches from `origin/main`. Worktrees: `git -C <repo> worktree add -b <branch> D:\projects\wt\<name> <base>`.
  Never switch the owner's checkouts (`D:\projects\SuperDrastic` stays on `bananads/foundation`,
  `D:\projects\BananaLinux` on `feat/434-ds-archives`). Push nothing.
- BananaOS's patches to BananaDS (`buildroot/patches/bananads/0002,0010,0011,0013`) must still apply on top of each
  SuperDrastic fix branch (`git apply --check` at the SuperDrastic root, in name order); 0012 may stop applying only
  on the cheats branch (Task 5 replaces it).
- Defaults and existing values unchanged: mic thresholds 0.02 / 0.05 / 0.15 stay; no save, state or setting name changes.
- Code style: 4 spaces in `bananads/`, tabs in BananaLinux C/C++ (`.editorconfig`); comments say why with the report
  number. Commit subjects: SuperDrastic `BananaDS: <what is different> (BananaLinux #N)`; BananaLinux
  `<part>: <what is different now> (#N)`. Bodies: what was wrong, what is done, how it was checked. `VERSION` untouched.
- On-screen text is plain English; BananaOS translations find lines by their English text (new lines show in English
  until the next translation round; don't edit `ui/assets/lang/*.tsv` by hand unless the project's tools require it).
- Handheld (`root@192.168.1.16`, key `C:\Users\david\.ssh\id_ed25519_opencode2`): `pidof bananads drastic` first
  (wait if the owner's game runs); writes only under `/data/.research` and `/tmp`; a binary under test is deployed under
  its own name in `/data/.research/bin/` and run headless or via a temporary bind mount that is undone.

## Review Focus

1. A player whose `bananads.conf` holds an old or hand-typed threshold (0.03, 5, "0.5 ") — Settings shows the nearest
   named step or "Custom", never crashes or rewrites it (Task 1's settings test covers an unknown value).
2. Deleting the slot the session last saved to or loaded from — `last_slot` and "Undo last load" stay correct (Task 4's
   test deletes the last-used slot).
3. A ROM whose header game code is unreadable or has an unknown region letter — cheats fall back to today's order
   (USA, Europe, others) (Task 5's test).
4. A blow held longer than the recording — it loops without a click at the seam, and a short tap still sounds
   (Task 6's test checks length and continuity).
5. A WFC file from another handheld or a damaged one — ignored, the DS still boots with a fresh one (Task 2's test).

---

### Task 1: Mic sensitivity steps (BananaLinux #441, #261)

**Files:**
- BananaLinux (`fix/441-mic-steps`, worktree `D:\projects\wt\bl-441`): `ui/src/settings.cpp:662-663` (Mic sensitivity
  options), `ui/src/settings.cpp` `GAME_MIC_VALUES/NAMES`, `MIC_BANANADS`, `MIC_SUPERDRASTIC` (~6801-6806),
  `system/rootfs/usr/libexec/banana/run-bananads` (~113-114) and `run-drastic`'s per-game mic mapping if it has one;
  tests in `system/tests/launchers-test.sh` and the ui test that covers Settings' rows (find it with `grep -rn
  "Mic sensitivity" ui/tests`).
- SuperDrastic (`bananads/441-mic-steps`, worktree `D:\projects\wt\sd-441`): `bananads/src/menu.c` (~1043-1076, the
  sensitivity's name), `bananads/src/mic.h` comment, `bananads/docs/SETTINGS.md` (mic.threshold's list).

**Interfaces:**
- Produces: threshold values `0.5` ("Lower") and `1.5` ("Blow only") on BananaDS's scale; per-game levels `lower` and
  `blowonly` in `nds-per-game-mic.conf`. SuperDrastic's scale for them (run-drastic, `MIC_SUPERDRASTIC`): the
  builder picks the values that keep the same order on DraStic's scale (low 0.3 today) and says why.

- [ ] **Step 1: Failing tests** — `launchers-test.sh`: a game with `lower` exports `BANANADS_MIC_THRESHOLD=0.5`, with
  `blowonly` exports `1.5`, `low/medium/high/off` unchanged. ui test: Settings' Mic sensitivity row offers, in order,
  Medium, High, Low, Lower, Blow only, Gate off; a conf holding `mic.threshold = 0.5` shows "Lower"; one holding `5`
  shows the row without crashing (Review Focus 1). BananaDS: the menu's mic page names 0.5 "lower" and 1.5 "blow only".
- [ ] **Step 2: Run them** — `sh system/tests/launchers-test.sh`, the ui unit test (`make -C ui tests/<name>-test &&
  ui/tests/<name>-test`, or the `run.sh` call that covers it), BananaDS's ctest. Expected: the new checks FAIL.
- [ ] **Step 3: Implement** the values and names in both repos (the option arrays stay index-aligned).
- [ ] **Step 4: Run** the same tests, plus CI's `sh -n` and ShellCheck line for the changed scripts
  (`.github/workflows/ci.yml`). Expected: PASS.
- [ ] **Step 5: On the handheld** — the BananaDS build with the menu change, headless isn't enough for the menu: run
  BananaDS's menu test on the PC instead; on the handheld read `/data/bananads/bananads.conf`'s mic lines only
  (unchanged). Record in the commit body.
- [ ] **Step 6: Commit** in each repository.

### Task 2: Nintendo WFC settings kept (BananaLinux #174)

**Files:**
- SuperDrastic (`bananads/174-wfc`, worktree `D:\projects\wt\sd-174`): SuperDrastic PR #19's files
  (`bananads/src/emu.cpp`, `emu.h`, `platform.cpp`, `wifi.cpp`, `wifi.h`, `bananads/docs/SETTINGS.md`); a host test in
  `bananads/tests/tests.cpp`.

**Interfaces:**
- Consumes: PR #19 (`gh pr view 19 -R Bananalinux/SuperDrastic`; its commits `8b04e44f`, `f7e4fde3`, `f6d55b91`,
  base `nds/final`).

- [ ] **Step 1: Rebase** — fetch the PR head (`git fetch origin pull/19/head:pr19`), cherry-pick its three commits onto
  `4ecd12b` keeping pixeladodev as author; resolve conflicts; read every change.
- [ ] **Step 2: Failing test** — a host test (`test_wfc` in `tests.cpp`) that writes WFC settings through the same path
  the game's firmware writes take, starts a fresh Emu/firmware, and reads them back; a damaged or wrong-size
  `wfcsettings.bin` is ignored and the firmware boots fresh (Review Focus 5). Run it on `4ecd12b` without the commits:
  FAIL (or doesn't build).
- [ ] **Step 3: Run** with the commits: PASS; ctest all green.
- [ ] **Step 4: On the handheld** — build (`build-device.sh --bananalinux …`), deploy as
  `/data/.research/bin/bananads-wfc`; headless run with `BANANADS_DATA=/data/.research/wfc` twice with a game that
  writes firmware settings (or the test's own path if no game can be driven headless): the file appears in the
  scratch data folder and its bytes survive the second run. The MAC stays the machine-id one.
- [ ] **Step 5: Commit** (the test and any fix-ups as BananaDS commits after pixeladodev's).

### Task 3: Sharp built-in shaders (BananaLinux #114, #315)

**Files:**
- SuperDrastic (`bananads/315-shader-nearest`, worktree `D:\projects\wt\sd-315`): `bananads/src/shader.c` (the `sig[]`
  table ~157-166 and where `nearest` is set ~270); a test.

**Interfaces:**
- Produces: the table gains a `nearest` field; `lcd1x-nds-color`, `lcd3x` (and lcd1x if it has its own entry or name)
  set it; `sprog.nearest` is 1 for them.

- [ ] **Step 1: Failing test** — a small C test (`bananads/tests/shader_filter_test.c`, registered in CMake) that calls
  the function deciding the filter for a built-in name (factor it out if needed: `int shader_builtin_nearest(const
  char *name)`) and expects 1 for `lcd1x-nds-color` and `lcd3x`, 0 for `sharp-bilinear` and `quilez`.
- [ ] **Step 2: Run** — FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** — PASS; ctest green.
- [ ] **Step 5: On the handheld** — build and deploy as `bananads-315`; run kms is the only way to see it: skip the
  picture check unless the owner is present; record that the shader log line says `nearest` (add it to the existing
  `[shader]` log line if absent) in a headless-safe way, or note it as owner-visible.
- [ ] **Step 6: Commit.**

### Task 4: Delete a save state (BananaLinux #281)

**Files:**
- SuperDrastic (`bananads/281-delete-state`, worktree `D:\projects\wt\sd-281`): `bananads/src/menu.c` (Save/Load pages,
  `slot`/`SL[]`, `scan_slots`, `last_slot`), the menu's host hooks (`H.state_file` and a new delete hook if the
  menu can't unlink itself); a test like `bananads/tests/menu_sounds_test.c`.

**Interfaces:**
- Produces: X on a used slot of the Save or Load page opens "Delete slot N? A: delete, B: keep"; A removes
  `<state>` and `<state>.pic`, rescans; the page's help line names X.

- [ ] **Step 1: Failing test** — `menu_delete_test.c`: with a temp state folder holding slots 2 and 5 (+ `.pic`), drive
  the menu to the Load page, X on slot 5, A: both files gone, slot 2 intact, `newest_slot()` is 2; X then B: nothing
  deleted; deleting the slot that is `last_slot` leaves "Undo last load" (slot 9) intact and working (Review Focus 2);
  X on an empty slot does nothing.
- [ ] **Step 2: Run** — FAIL.
- [ ] **Step 3: Implement** within the menu's existing drawing and input style.
- [ ] **Step 4: Run** — PASS; ctest green.
- [ ] **Step 5: Commit.**

### Task 5: Cheats for Undub or untagged ROMs (BananaLinux #301)

**Files:**
- SuperDrastic (`bananads/301-cheat-region`, worktree `D:\projects\wt\sd-301`): `bananads/src/cheats.cpp` (`find_cht`,
  `Cheats::load`), `cheats.h`, the Cheats page in `menu.c` (show the file used); a host test.

**Interfaces:**
- Consumes: BananaOS's `buildroot/patches/bananads/0012-cheats-keep-the-rom-region.patch` (`regions()` and its rank
  rule) — port it into `cheats.cpp` with credit in the commit body.
- Produces: `find_cht(game, dir, header_region)` where `header_region` is the ROM header game code's fourth letter
  (`0x00F` in the header: E USA, P Europe, J Japan, K Korea, D Germany, F France, S Spain, I Italy, H Netherlands,
  C China, U Australia, others none); `Cheats::source()` (existing `source_`) shown on the Cheats page.

- [ ] **Step 1: Failing test** — host test over a temp folder of empty `.cht` files: `Game (USA).cht`,
  `Game (Europe).cht`, `Game (Japan).cht`: game `Game (Europe)` → Europe (0012's rule); game `Game (Undub)` with header
  letter `J` → Japan; with letter `E` → USA; with an unknown letter or no header → USA (today's order, Review Focus 3);
  an exact name always wins.
- [ ] **Step 2: Run** — FAIL.
- [ ] **Step 3: Implement**; the header letter comes from the loaded ROM (Emu's cart header) at the call site.
- [ ] **Step 4: Run** — PASS; ctest green; BananaOS's 0002/0010/0011/0013 still apply (`git apply --check`); 0012 is
  expected not to (note it in the commit body: BananaOS drops 0012 when it moves `BANANADS_VERSION` past this).
- [ ] **Step 5: Commit.**

### Task 6: A real blow on L3 (BananaLinux #319)

**Files:**
- SuperDrastic (`bananads/319-blow`, worktree `D:\projects\wt\sd-319`): `bananads/src/mic.cpp` (~118-131), `mic.h`,
  the recording (`mic_blow.h` from melonDS's tree at the pin, included or copied with its notice); a host test in
  `bananads/tests/tests.cpp`.

**Interfaces:**
- Produces: `Mic::blow(ms)` unchanged in signature; `read()` returns the recording (resampled or played at
  `Mic::kDSRate` as melonDS does) looped for the hold's length.

- [ ] **Step 1: Failing test** — `test_blow`: after `blow(500)`, `read()` yields ~500 ms of samples whose peak is at least
  0.95 of full scale and whose first second matches the recording's samples; a `blow(2000)` (longer than the
  recording) has no jump bigger than the recording's own largest step at the loop seam (Review Focus 4); `blow(30)`
  yields ~30 ms, non-silent.
- [ ] **Step 2: Run** — FAIL (today's peak ~0.51).
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** — PASS; ctest green.
- [ ] **Step 5: Commit.**
