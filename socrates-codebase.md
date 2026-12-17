# Socrates — This Codebase (okienextver / Bounce Up)

**Goal:** By the end you can read any part of this repo and say what runs, in what order, with what memory, and how to prove it — from build script to frame graph to LAN netcode.

**Status legend:** `[ ]` untouched, `[~]` current, `[x]` mastered, `[!]` needs review

> Separate from `socrates-networking.md` (generic networking theory). This plan is about *this* tree.

## Modules

- **M1 — Orientation & build:** Which files are authoritative, and how `build_apk.sh` turns them into an APK.
- **M2 — Entry & frame lifecycle:** `android_main`, `app_poll/begin/end`, and the mode state machine.
- **M3 — Fixed timestep:** The 120 Hz accumulator, interpolation, and the spiral-of-death guard.
- **M4 — SoA entity tables:** Dense arrays, index identity, swap-remove, and capacity budgets.
- **M5 — World generation:** Height-driven difficulty, themes, and deterministic RNG.
- **M6 — Rendering:** CPU batching, frame slots, and the frame graph.
- **M7 — Persistence & audio:** Save format/normalize and the SPSC synth command queue.
- **M8 — Netcode:** `mu_net` LAN transport, seed-synced ghost race, and what the refactor changed.

## Items

### M1 — Orientation & Build
- [~] M1.1 Tell authoritative sources from stale docs
  - Gate: explain why docs drift and code doesn't, predict which file a symbol lives in, measure with `git show --stat HEAD` / `grep`
- [ ] M1.2 Walk the five build stages and name each output
  - Gate: explain stage order and why assets/shaders precede the compiler, predict what `--debug` adds, measure with `unzip -l bounceup.apk`
- [ ] M1.3 Explain the compile/link flags that matter
  - Gate: explain `-Werror`, `-u ANativeActivity_onCreate`, `-z max-page-size`, predict a failure each prevents, measure by reading the link command

### M2 — Entry & Frame Lifecycle
- [ ] M2.1 Order `android_main`'s initialization and say what fails fatally
  - Gate: explain init dependencies, predict what breaks if save loads before GPU, measure with logcat / source order
- [ ] M2.2 Explain the `app_poll → app_begin → update/draw → app_end` contract
  - Gate: explain what `app_begin` can refuse, predict behavior on a skipped frame, measure with `app->frames` / logs
- [ ] M2.3 Trace a mode transition (START → PLAYING → PAUSED → GAMEOVER)
  - Gate: explain who owns mode changes, predict which systems run in each mode, measure by reading `step_world` guards

### M3 — Fixed Timestep
- [ ] M3.1 Compute how many sim steps a given frame delta runs
  - Gate: explain accumulator math, predict steps for 8/16/50 ms frames, measure with a counter/log
- [ ] M3.2 Explain interpolation `alpha` and the wrap-discontinuity fallback
  - Gate: explain why render state lags sim state, predict visual result at alpha 0 vs 1, measure by reading `draw_frame`
- [ ] M3.3 Diagnose spiral-of-death protection
  - Gate: explain the clamp and snap-to-zero rule, predict behavior after a 2 s stall, measure with a frame-time log

### M4 — SoA Entity Tables
- [ ] M4.1 Trace spawn → live → swap-remove for one table
  - Gate: explain index identity and why no active flag, predict post-removal indices, measure by reading a table's push/remove pair
- [ ] M4.2 Add or change a column without corrupting a table
  - Gate: explain every path a column touches, predict what breaks if swap-remove misses it, measure by grep for the column
- [ ] M4.3 Reason about capacities and silent drops
  - Gate: explain hard budgets, predict what happens at `CAP_*`, measure with a counter or assert

### M5 — World Generation
- [ ] M5.1 Predict platform/pickup choices from height
  - Gate: explain difficulty ramps and `theme_at_m`, predict theme at a given altitude, measure against `THEME_BOUNDS`
- [ ] M5.2 Explain determinism given a seed sequence
  - Gate: explain PCG state advance, predict whether two runs match, measure by logging RNG draws

### M6 — Rendering
- [ ] M6.1 Order the CPU draw ranges and say what each contains
  - Gate: explain blend/premultiply choices, predict which range draws UI, measure by reading `draw_frame` range pushes
- [ ] M6.2 Explain frame slots and the mapped buffer layout
  - Gate: explain why 3 slots, predict tearing/stall if reduced to 1, measure with `app->frames % 3`
- [ ] M6.3 Trace a frame through the frame graph passes
  - Gate: explain pass dependencies/barriers, predict what dies if bloom is culled, measure with validation layer

### M7 — Persistence & Audio
- [ ] M7.1 Read the save format and normalization path
  - Gate: explain magic/version/flags, predict behavior on a truncated file, measure by inspecting `bounceup_save.bin`
- [ ] M7.2 Explain the SPSC audio command queue
  - Gate: explain why lock-free single-producer/single-consumer, predict overflow behavior, measure by reading `audio.c`

### M8 — Netcode
- [ ] M8.1 Explain the `mu_net` transport model (UDP vs TCP, peer IDs)
  - Gate: explain what each transport is used for, predict delivery guarantees, measure with a two-device LAN run
- [ ] M8.2 Trace a ghost snapshot from sim to wire
  - Gate: explain packet layout and 10 Hz cadence, predict bytes for a snapshot, measure with a capture/log
- [ ] M8.3 Diagnose the refactor: old ICE/MQTT vs current `mu_net`
  - Gate: explain what was deleted and why docs lie, predict which symbols no longer exist, measure with `git show HEAD`

## Log

| Date | Item | Evidence |
