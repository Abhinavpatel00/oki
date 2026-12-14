# Bounce Up — Android/Vulkan profiling report (recovered)

> The original artifacts lived in `/tmp/opencode/bounce-prof/`, which was cleared
> by the system. This report was recovered from the profiling session's recorded
> measurements. The raw Perfetto/Vulkan trace files cannot be recovered from
> memory; re-capture them if you need the binaries. All measured numbers and
> conclusions below are the ones from that session.

Device: Infinix X6711, Android 14, Mali-G57 MC2, 1080×2460, active display mode 60 Hz
Package: `dev.mu.bounceup` / `android.app.NativeActivity`

## Headline result

Rendering the swapchain at **0.5× linear resolution (540×1230)** and letting the
compositor upscale it produced a locked 60 fps with no missed frames:

| Scenario | fps | mean | p95 | max | frames >25 ms | GPU time |
|---|---:|---:|---:|---:|---:|---:|
| Start screen, native 1080×2460 | 59.2 | 16.9 ms | 16.76 ms | 33.42 ms | 5 / 373 | 17.0 ms |
| Start screen, 0.5× output | 60.0 | 16.67 ms | 16.86 ms | 17.01 ms | **0 / 375** | 12.2 ms |
| Gameplay, native 1080×2460 | 56.5 | 17.7 ms | 33.23 ms | 33.81 ms | 23 / 375 (6.1%) | 17.2–17.5 ms |
| Gameplay, 0.5× output | 60.0 | 16.67 ms | 16.71 ms | 16.76 ms | **0 / 374** | 11.9–12.0 ms |

At 0.5× output the game has ~4.5–5.3 ms of GPU headroom per frame. At 60% and
70% output scale the GPU time stayed at 16.3–16.5 ms (no useful headroom), so
0.5–0.55× is the practical target on this GPU.

## Method

- AGI 3.3.3 system profiler (`sys.perfetto`, 14.3 s, 83 app frames) using the
  AGI CLI (`gapit`).
- AGI Vulkan API trace on a debuggable build (`vk.gfxtrace`, 7 frames).
- App-side `FrameStats` / `GpuProfileResult` timestamp queries
  (`enable_graphics_profiler = true`), plus pass-isolation A/B builds.
- SurfaceFlinger `dumpsys SurfaceFlinger --latency` for the user-visible frame
  timing.
- AGI Mali hardware counters could not be used: `validate_gpu_profiling`
  reports no support and the Vulkan producer fails to `dlopen`
  `libpq_cust.so`. AGI 3.3.3 also cannot replay the game's Vulkan 1.3 stream
  (`VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_DRAW_PARAMETER_FEATURES` is
  unhandled), so `gapit memory` / `framegraph` / `commands` fail; `gapit dump`
  works. The app's own timestamp queries were the reliable GPU-time source.

## AGI system profile

Trace bounds ~14.3 s; 83 app frames (~1.4 s of active rendering at 60 fps).
Per frame:

- `AcquireNextImageKHR`: **14.96 ms** average (83 calls, 1241.88 ms total)
- `dequeueBuffer`: 14.94 ms average
- `QueuePresentKHR`: 0.516 ms average
- `QueueSubmit`: 0.033 ms average
- `AllocateCommandBuffers`: 0.011 ms average

Main-thread CPU over the trace: 120.28 ms (179 sched slices), ≈1.45 ms/frame.
`mali-cmar-backe`: 53.01 ms; `AudioTrack`: 24.88 ms.

Interpretation: the main thread is not CPU-bound. It blocks ~15 ms/frame in
`vkAcquireNextImageKHR`/`dequeueBuffer` waiting for a free swapchain image.
The actual app CPU work is ~1 ms/frame, so the frame budget is consumed by
GPU/present, not by game logic.

## Vulkan frame structure

The Vulkan trace confirms:

- 3 render passes per frame: `scene` → `bloom_pre` → `composite`
- 9 draws per frame (5 indexed): sky, world pre, world add, blob, face,
  bloom prefilter, composite background, UI atlas, UI text
- 8 pipeline binds, 12 descriptor binds, ~3.6 barriers, 2 queue submits,
  1 present per frame
- 19 `vkCreateImage` and 6 `vkCreateBuffer` across init + the traced frames

The frame is already well batched; draw-call count is not the problem.

## Pass-cost isolation (start screen, native resolution)

| Build | GPU time | Delta |
|---|---:|---:|
| Baseline | 16.8 ms | — |
| Skip sky draw | 14.7 ms | sky ≈ **2.1 ms** |
| Skip world sprites + blobs | 16.85 ms | ≈0 ms |
| Skip bloom prefilter draw | 16.2 ms | bloom ≈ **0.6 ms** |
| Simplified composite (1 sample, no bloom taps/pow/vignette) | 16.6 ms | shader math ≈0.2 ms |
| Skip composite background draw | 16.7 ms | ≈0 ms |
| Skip UI draws | 16.2 ms | UI ≈ **0.6 ms** |
| Constant-color composite | 16.5 ms | not texture/sample bound |
| Scene RT at 0.7× only | 16.5 ms | no win |
| Output at 0.7× | 16.5 ms | no win |
| Output at 0.6× | 16.3 ms | no useful headroom |
| **Output at 0.5×** | **12.2 ms** | **−4.6 ms** |

The individual draws are cheap; the limiter is the full-resolution output path
(scene → composite → swapchain). Scaling only the offscreen scene does not help;
scaling the **swapchain/output** does.

## Recommendations (ranked by measured impact)

### 1. Add output-resolution scaling (biggest win)

Render the swapchain at 0.5–0.55× linear resolution and let SurfaceFlinger
upscale. On this device that is 540×1230 or 594×1353.

- Set the buffer geometry before creating the Vulkan surface/swapchain, e.g.
  `ANativeWindow_setBuffersGeometry(win, ow, oh, 0)`.
- After the geometry change, create/resize the swapchain to
  `ANativeWindow_getWidth/Height(win)` (do not use the old natural size).
- Keep the natural window size for input and remap:
  `sx = info.width / natural_w`, `sy = info.height / natural_h`.
- Re-apply on `APP_CMD_INIT_WINDOW` / config changes.

Expected: GPU 17.2 → 11.9 ms in gameplay, p95 33.2 → 16.7 ms, jank 6.1% → 0%.
Text and UI are upscaled by the compositor and will be softer; that is the
tradeoff. If crisp UI is required, render UI at native resolution in a separate
pass, but expect to give back part of the win.

Make it adaptive: start at 0.55×, drop to 0.5× when `frame_gpu_ms` stays above
~15.5 ms, and raise toward 0.6× only when it stays below ~12 ms with hysteresis
and a cooldown. Apply the scale only between frames (never inside a pass).

### 2. Scale the scene together with the output

Our 0.7× scene-only test did not help because the final output path dominates.
Scale the scene RT and the swapchain together (as in the 0.5× test), or render
the scene at 0.5–0.6× and upscale in the composite. Do not expect a win from
shrinking only the offscreen RT.

### 3. Simplify the sky shader

The sky draw is the largest single draw at **≈2.1 ms** (full res). Bake the
gradient/pattern into a small texture and sample it once, reduce noise samples,
or draw the sky at half resolution / inside the composite background. This
alone takes native-resolution GPU time from 16.8 to ~14.7 ms; combine it with
output scaling for real headroom.

### 4. Trim bloom / pass overhead

Bloom prefilter is **≈0.6 ms** (plus a separate pass). On Mali-G57-class
devices, use a cheaper 2-tap bloom or skip bloom in the low-quality tier. The
composite shader math is only ~0.2 ms, so do not spend time optimizing the
4 bloom taps or the `pow()`; the pass/output bandwidth is what matters.

### 5. Leave UI and CPU alone

UI is ~0.6 ms; the current batching is fine. Main-thread CPU work is ~1 ms/frame
(≈1.45 ms including scheduling); the 15 ms block is vsync/acquire. Do not add
threading or move game logic off the main thread for this workload.

### 6. Memory / transient pool (secondary)

At native resolution the scene RT is 1080×2460×4 ≈ 10.6 MB, larger than the
8 MB transient pool, so transient caching may fall back to per-frame
allocations. At 0.5× the scene RT is ~2.65 MB and fits. If staying at native
resolution, raise `size_of_transient_pool` to at least the largest RT (e.g.
16 MB) or reuse a persistent scene image. Measured full-res memory was
PSS ≈214 MB, graphics ≈195 MB, GPU proc ≈196 MB; 0.5× should reduce the two
large RTs by 4× in area, though driver caching may delay the visible drop.

### 7. Frame pacing / refresh rate

Keep FIFO vsync at 60 Hz. The display supports 120/90/60, but 12 ms at 0.5×
does not fit a 90 Hz budget (11.1 ms) and is far from 120 Hz (8.3 ms). Chasing
a higher refresh rate would require another ~2× GPU reduction; 60 Hz is the
right target for this device.

## Reproduce

If you need the raw traces again:

```sh
# AGI system profile
~/games/agi/agi/gapit trace -api perfetto -os Android \
  -serial <device> -uri android.intent.action.MAIN:dev.mu.bounceup/android.app.NativeActivity \
  -out /tmp/sys.perfetto -for 15s

# Vulkan trace (needs a debuggable APK)
~/games/agi/agi/gapit trace -api vulkan -os Android \
  -serial <device> -uri android.intent.action.MAIN:dev.mu.bounceup/android.app.NativeActivity \
  -out /tmp/vk.gfxtrace -for 6s -record-tracetimes -capture-frames 60
```

Note: `/tmp/opencode` is cleared between sessions; save future artifacts inside
the workspace instead, e.g. `./perf-artifacts/`.
