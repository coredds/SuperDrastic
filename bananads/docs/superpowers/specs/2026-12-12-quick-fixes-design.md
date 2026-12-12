# Six quick fixes for players (short design)

Status: approved by the owner (2026-12-12). Work in the forks (coredds/SuperDrastic, coredds/BananaLinux); pull requests
later, one per fix.

## Why

The research on the open reports (2026-12-11) found six small player-facing bugs whose cause is confirmed in the code.
They help players whatever the #2813 freeze runs show, so they come first, before the speed cost and Gengis's
anti-aliasing.

## The fixes

1. **Mic sensitivity steps (BananaLinux #441, #261).** BananaDS multiplies the mic by 10 (`mic.h` `gain`, BananaOS #14)
   but Settings still offers thresholds 0.02 / 0.05 / 0.15 on the gained scale; on an RG DS button clicks reach the game
   at every step, and the reporter needed 5. Keep the three as they are (nobody's setting changes) and add two lower
   sensitivities: **"Lower" = 0.5** and **"Blow only" = 1.5** (the author's call: new steps, not new values for the old
   ones, since only an RG DS Plus is at hand to measure). In BananaOS: Settings' Mic sensitivity
   (`ui/src/settings.cpp:662-663`), the per-game microphone (`GAME_MIC_VALUES/NAMES`, `MIC_BANANADS`, and SuperDrastic's
   scale in `MIC_SUPERDRASTIC`), `run-bananads`' per-game mapping (lines ~113-114). In BananaDS: the in-game menu's
   sensitivity name (`menu.c` ~1043-1076) and the comments that list the scale (`mic.h`). The English names are new
   on-screen lines; the translations show them in English until the next round.
2. **Nintendo WFC settings kept (BananaLinux #174).** BananaDS throws firmware writes away (`platform.cpp`
   `WriteFirmware`). SuperDrastic PR #19 (pixeladodev, 3 commits, tested on an RG DS) keeps them in
   `wfcsettings.bin`; rebase it, review it, check on the RG DS Plus that a WFC setting survives a restart.
3. **Sharp built-in shaders (BananaLinux #114, #315).** ROCKNIX's lcd1x, lcd3x and nds-color (read out of
   libdrastouch.so, `shader.c`'s signature table) are sampled with `GL_LINEAR` because they lack the
   `dsflip-filter: nearest` marker BananaDS's own shaders carry. Mark them nearest in the table.
4. **Delete a save state (BananaLinux #281).** On the in-game menu's Save and Load pages, X on a used slot asks to
   confirm, then deletes the state and its `.pic` (Y is already "Undo last load"). Slot 9 (the undo slot) isn't shown
   and isn't deletable.
5. **Cheats for Undub or untagged ROMs (BananaLinux #301).** `cheats.cpp`'s `find_cht` matches the file by name only;
   BananaOS's patch `buildroot/patches/bananads/0012-cheats-keep-the-rom-region.patch` adds region matching by the
   name's tags. Fold 0012's matching into BananaDS, and when the name has no region tag, take the region from the ROM
   header's game code (its fourth letter: E USA, P Europe, J Japan, K Korea, …). The Cheats page shows which file was
   used. BananaOS drops 0012 when it next moves `BANANADS_VERSION` past this fix.
6. **A real blow on L3 (BananaLinux #319).** BananaDS's blow is low-passed noise at about half of full scale
   (`mic.cpp` ~118-131); melonDS's is a recording at full scale (`mic_blow.h` in melonDS's tree, GPL). Play the
   recording (looped for the hold's length, at `Mic::kDSRate`) in place of the noise.

## Goals, non-goals, anti-goals

- Goal: each fix on its own branch from the shipped BananaDS (`4ecd12b`: `release/0.6.0-bananads` plus the PC build fix)
  or BananaOS's `main`, with a test that fails without it; checked on the RG DS Plus where it shows there.
- Non-goals: real BIOS (#260), DLDI (#245), Slot-2 analog (#347): the next batch. Changing the mic gain or the existing
  three thresholds.
- Anti-goals: a fix that changes anything for a player who doesn't use it (defaults, saves, names); a fix that breaks
  BananaOS's other patches to BananaDS (0002, 0010, 0011, 0013) applying on top.

## Approaches (with the owner)

- One branch with all six: simplest to build, but one pull request mixing six topics. Not taken.
- **One branch per fix (chosen):** each can become its own pull request; the foundation branch's tools
  (`build-device.sh`, `deploy-device.sh`) build and deploy them from a worktree.

## Left to the builder

The tests' names and shapes (host tests in `bananads/tests`, `ui/tests` or `system/tests` for BananaOS), the confirm
screen's look within the menu's existing style, how the blow recording is embedded.
