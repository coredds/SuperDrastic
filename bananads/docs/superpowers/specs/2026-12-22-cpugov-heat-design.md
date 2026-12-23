# cpugov: a clock that was too slow stays banned while the SoC is warm

Status: tried and dropped, 23 December 2026 (b5f9297, reverted). Solatorobo from the player's save, on the RG DS Plus's
panels with the player's shader, three runs each: late frames 11, 51, 44 before and 215, 32, 409 with it. The diagnosis
below was wrong: the cap isn't mostly at 1800 MHz. In all six runs the kernel had the CPU at 816..1416 MHz while cpugov
asked for more in nearly every window with a late frame (70 to 76 C at most). The slowdown is the heat's; which clock is
banned hardly matters then. Platinum: the same four steps down to 1104 MHz with both.

## Why

Solatorobo at 2x slows down when a fight starts. The player's session of 20 December (RG DS Plus, about 14 minutes,
50,267 frames shown, 654 dropped) shows the clock going down while play is calm and climbing back through
1416, 1608, 1800 and 1992 MHz when it isn't, with frames late on the way.

A late frame is meant to ban the clock it happened at: 30 minutes the first time, with one more try after 2 minutes
clean. In that session it did so once, for 1104 MHz. 1416, 1608 and 1800 MHz were late too, 1800 at least eight times,
and each was gone back to.

The cause is the rule from 728a3b8: while the CPU's cooling state is above 0, a late frame neither bans nor strikes. It
is there for a clock the kernel's thermal cap doesn't let the CPU reach, where the lateness is the heat's. But a
cooling state of 1 only caps at 1800 MHz. A frame late at 1416 MHz then is 1416 MHz's own, and is ignored all the same.

## Goals

- A clock that was late is banned whenever the CPU was really running at it.
- Fewer late and dropped frames in Solatorobo from the player's save, at 2x with the player's shader.

## Not goals

- Making the heavy moments cheaper: frames were late near full speed too. That is the next piece of work, with a design
  of its own.
- SuperDrastic's governor, and the thermal limits themselves.
- 3x and 4x are not tuned, but must not get worse.

## What would make it a failure

- Clearly more heat or a higher average clock without fewer late frames.
- Any change in what a game computes or draws. The governor only sets the clock, so there should be none.

## Approaches

1. **Compare the cap with the clock (picked).** Reading `scaling_max_freq` back gives the lower of what cpugov asked for
   and what the kernel allows. A late frame is the heat's only when that is below cpugov's clock. Keeps what 728a3b8 was
   for. Smallest change.
2. Drop the rule. Simpler, but a capped clock would be banned for something it didn't do, for up to a week per game.
3. Never step down in games with several strikes. Hides the fault, and costs battery and heat in every such game.

## The change

1. `hot` becomes "the cooling state is above 0 **and** the allowed clock is below the one cpugov set". The log line says
   so when it applies.
2. A second step, tried on its own after the first and kept only if it measurably helps: a late frame within 2 s of a
   step up goes straight to the top clock instead of one more step.

No new setting for the first. The second gets one (`cpugov.climb`), so it can be compared and turned off.

## How it is checked

1. `tests/cpugov_test.cpp`, first failing and then passing: with the cooling state at 1 and the allowed clock at
   1800 MHz, a frame late at 1416 MHz bans 1416 MHz. With the allowed clock at 1416 MHz and cpugov at 1800 MHz, nothing is
   banned. The existing cases still pass.
2. On the handheld, on the panels, with a copy of the save and scripted presses through the vault and the fight: the
   build before and after, in turn, at least three runs each, from the same starting temperature. Late and dropped
   frames, average clock, temperature and time under the thermal cap are all reported.
3. The scripted fight is lighter than the player's. If it doesn't show the fault, the run is warmed up first until the
   cap applies, and the player's own play decides.
4. One lighter game (Pokémon Platinum) the same way: its clock must still come down as it does today.

The gain counts only if it is larger than the spread between runs of the same build.

## Left to the builder

The log's wording, and whether the allowed clock is read every window or only after a late frame.
