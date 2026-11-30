# satelem frame telemetry

This module measures CPU frame pacing for A/B tests of culling, IK, and streaming. `include/satelem/telemetry.hpp` is a platform-independent C++17 header-only core: an SPSC lock-free frame ring, fixed-capacity named timers, window summarization, stutter detection, and CSV output. Timer registration is setup-time only; the hot path only copies fixed-size samples and performs no allocation or file I/O.

## Metrics

Percentiles are nearest-rank percentiles of frame time. The 1% low is `1000 / p99(frame_ms)` and the 0.1% low is `1000 / p99.9(frame_ms)`, not the average FPS of a selected subset. Stutter is a frame whose time exceeds `stutter_factor * median(previous/current 32-frame rolling window)`. Each window is `<csv_path>_NNNN.csv`; a session summary is `<csv_path>_session_summary.csv`.

## ASI scope and safety

`src/dllmain.cpp` is a Win32 ASI for the GTA SA 1.0 US Hoodlum image. It **does not patch `0x532B20`**: that address is owned by `remaster_anim.asi`. Instead it cooperatively replaces the five-byte `E8 rel32` call at **`0x53E981`**, the `CGame::Process()` call inside `Idle`, with a thunk. The thunk first invokes the rel32 target read from the live executable, then records the boundary using `QueryPerformanceCounter`. If another module has already chained the call, its current target is retained and called; no hard-coded target is substituted. Installation fails closed unless the byte at `0x53E981` is `E8`, the decoded current target is in executable memory, and Windows identifies that executable allocation as a loaded module.

The call site and vanilla target are cross-checked by:

* [plugin-sdk `shared/Events.h`, GTASA `gameProcessEvent` at line 254](https://github.com/DK22Pac/plugin-sdk/blob/15f15b60bbf74c106e1b496ff92c98764abf4605/shared/Events.h#L254), which identifies `0x53E981` as an `H_CALL` event site; [plugin-sdk `CGame.cpp`, lines 164–170](https://github.com/DK22Pac/plugin-sdk/blob/15f15b60bbf74c106e1b496ff92c98764abf4605/plugin_sa/game_sa/CGame.cpp#L164-L170), which identifies `CGame::Process` as `0x53BEE0`.
* [gta-reversed `source/app/app_game.cpp`, `Idle` at `0x53E920` and `CGame::Process()` in its first per-frame block](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/app/app_game.cpp#L236-L257).
* [plugin-sdk `shared/Patch.cpp`, `RedirectCall`](https://github.com/DK22Pac/plugin-sdk/blob/15f15b60bbf74c106e1b496ff92c98764abf4605/shared/Patch.cpp#L48-L52), which documents call-site redirection as `MakeCALL`, preserving the call-site model.

For the unmodified 1.0 US image, the source-derived five-byte instruction is `E8 5A D5 FF FF` (`0x53E981` → `0x53BEE0`); telemetry does not require those bytes and deliberately reads the live rel32 so pre-existing call chains remain intact. The PE check retains the Hoodlum marker `*(uint32_t*)0x401000 == 0x16197BE9`. `CTimer::m_FrameCounter` at `0xB7CB4C` is read only as a sanity signal; repeated values do not suppress samples because the call site is authoritative.

The ASI exports `TelemetryTimerRegister`, `TelemetryTimerBegin`, and `TelemetryTimerEnd`; other 32-bit modules can bracket `entities`, `ik`, `streaming`, or a registered name. The timer values belong to the current frame and are emitted in the window CSV.

Place `remaster_telemetry.asi` and `telemetry.ini` beside the game executable (or adjust the loader's ASI directory behavior). Relative `csv_path` values resolve under the game directory. The current sampler measures CPU wall time at the frame-loop boundary; it does not claim to measure GPU time.

## GPU timestamp extension (optional)

The staged mirror contains no `rh_engine_lib`/`VulkanImpl` implementation or Vulkan query-pool call to verify. Therefore this module does not edit engine files or claim GPU timings. If the upstream engine exposes a `VkQueryPool`, add `vkCmdWriteTimestamp` at each pass boundary, resolve the two queries after completion, and export completed pass durations through a fixed-size shared-memory record or a second CSV column. Keep query allocation/reset/readback in the renderer and only copy completed values into `FrameSample`; never call Vulkan from the ASI hook. Calibrate timestamps to CPU frames with the engine's existing frame ID before comparing A/B runs.

## Builds

`ci-linux.sh` builds/runs C++17 sanitised tests, repeats with C++20 `-O3`, and runs saperf tests. `ci-msvc.sh Win32 Release` builds the ASI with static CRT and copies it to `build/artifacts/`; it runs CTest only for Release. The ASI is intentionally not built on Linux because its fixed GTA ABI is Win32-only.
