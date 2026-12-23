# 3D mode (Graphics: 3D), stage 1: 2.5D battlefield

`Settings::graphics = ThreeD` (main menu Options → Graphics: Original / Enhanced / **3D**, or
`--graphics 3d`). It is the Enhanced mode (sidebar, top bar, radar, menus) with the 2D map replaced
by a 3D battlefield whose objects are the **OpenD2K 3D art pack** (see "Objects: models only, no original
sprites" below; without the pack the mode is not offered). The simulation is untouched: the renderer reads the
`World` (positions interpolated by `render/motion.*` as in 2D) and never writes it.

**Presets** (owner decision 2026-11-18, docs/ROADMAP.md): Options → Graphics offers Original / Enhanced /
**3D (Reimagined)** / **3D Classic** / Custom. 3D = Faithful terrain (terrain v3) with the Reimagined look; 3D Classic =
the original PC tiles on 3D terrain with sun shadows. Since 0.0.8, Classic automatically uses models from a
configured PS1 disc image when it can read them. Otherwise it uses the installed 3D pack. Both presets
require the pack. See [the disc picker and manual overrides](3d-models.md). The **Designed** terrain (v2) and plain non-Reimagined **Faithful** are legacy modes, still selectable in
Custom but frozen: new visual upgrades target Reimagined (and 3D Classic where trivial), not them. The sections below
describe all terrain modes as they were built.

Code: `src/render3d/` (no game rules; the session only hands it the world, a camera pose and the
view size).

| File | What |
|---|---|
| `gpu.*` | App renderer creation (SDL GPU renderer, fallback), SDL_Texture → SDL_GPUTexture, forced submit |
| `math3d.hpp` | Vec3 / Mat4 (column-major, right-handed, Y up, clip depth 0..1) |
| `camera3d.*` | RTS camera: look-at point, zoom, yaw, tilt; easing; project / ray |
| `terrain.*` | Heightfield from the cell flags, normals, baked soft sun shadows, height query, ray cast |
| `terrain_v2.*`, `terrain_guide.*` | The designed terrains: Designed (v2) and Faithful (v3, laid out by a guide read from the original tiles) |
| `renderer3d.*` | Pipelines, textures, scene collection (sprites), render pass, picking, overlays |
| `shaders_msl.hpp` | The MSL shaders (compiled at runtime by SDL_gpu's Metal backend) |
| `shaders.hlsl` | The same shaders in HLSL → SPIR-V (`shaders_spirv.inc`, checked in) and DXIL (dxc on Windows) |
| `shader_blobs.*` | Picks MSL / DXIL / SPIR-V per GPU device and creates the shaders |
| `cinematic_fx.*`, `cinematic_msl.hpp` | "Reimagined" cinematic particles (see "Reimagined (experimental)") |

## SDL_gpu + SDL_Renderer on one window

SDL 3.4 (installed: 3.4.20) has `SDL_CreateGPURenderer(device, window)`: an `SDL_Renderer` that
draws with SDL_gpu. The app now creates its renderer with it (`render3d::createWindowAndRenderer`),
so there is one window, one swapchain and one `SDL_GPUDevice`:

- every `SDL_Texture` the 2D code makes (sprite frames with house colours / HQ / art packs, the tile
  atlas, the soft shroud mask) is an `SDL_GPUTexture` the 3D pass samples directly
  (`SDL_PROP_TEXTURE_GPU_TEXTURE_POINTER`) — no second copy of any art;
- the 3D pass records its own command buffer into its own render targets (colour with 1x / 2x / 4x MSAA
  per Settings::msaa - R8G8B8A8, or R16G16B16A16_FLOAT with HDR rendering (docs/enhanced-graphics.md "Quality") -
  + D32 depth with an 8-bit stencil (D32_FLOAT_S8_UINT, else D24_UNORM_S8_UINT, else D32 without one; the stencil marks
  units on walkable building cells: docs/3d-models.md "Walkable cells"), resolved into an `SDL_GPUTexture`), submits it, and that texture is wrapped as an
  `SDL_Texture` (`SDL_PROP_TEXTURE_CREATE_GPU_TEXTURE_POINTER`, not owned by SDL) which the session
  draws into the map view with `SDL_RenderTexture`; the Enhanced UI is drawn on top as usual;
- ordering: both command buffers go to the same queue; ours is submitted before the renderer's
  (which is submitted at `SDL_RenderPresent`), so the composite always sees this frame's picture.
  The one catch: the GPU renderer records texture uploads into *its* pending command buffer, so a
  texture created this frame would be sampled before its upload ran. `submitRendererWork()` forces
  the renderer to submit (a 1x1 `SDL_RenderReadPixels`, which submits and waits) — only on frames
  where a texture not seen before is used (warm-up, new sprite frames, a rebuilt atlas).

Original and Enhanced look the same with the GPU renderer as with SDL's Metal renderer (checked
pixel-wise on A1V1: the only differences are a wall-clock animation that also differs between two
Metal runs). Fallbacks: `SDL_RENDER_DRIVER=...` or `D2K_RENDERER=sdl` use SDL's default renderer;
if the GPU renderer cannot be created the default one is used. Then (or if the device takes none of the built shader formats)
Graphics 3D logs `3D is not available here - showing the Enhanced battlefield instead` and the
session draws the Enhanced 2D map.

### Direct3D 12 / validation rules

**Windows default: Vulkan first, Direct3D 12 when no Vulkan device can be made** (`createWindowAndRenderer`; Options >
Graphics API Auto, `SDL_GPU_DRIVER` overrides; the log says which one and why: "GPU driver: ..."). 0.0.4 briefly had
Direct3D 12 first for a player's "black squares / checkered tiles" - that was the 3D Classic tile-array layer bug, fixed
in `terrain_fs` (the +0.25 layer bias). Direct3D 12 in SDL 3.4 stalls after texture uploads (20+ ms hitches while the
art streams in during scrolling: p99 22 ms against 7.5 ms on Vulkan, Legion RTX 3080) and has no custom renderer
shaders. **A start that does not finish** (`starting.marker` left over; the marker records `driver=`) makes the next
start a safe-mode start on the *other* API, for that start only (`App::decideSafeMode`; issue #7: an AMD driver crashed
in Vulkan fullscreen). On Direct3D 12 anisotropic filtering and HDR stay off (below).

### AMD GPUs on Windows (issues #3 / #7, 0.0.4; unverified - no AMD hardware in the lab)

Reports: Vulkan + fullscreen froze at the first click and crashed (Ryzen 7 5800H iGPU, RX 580, Renoir iGPU; a maximized
window at the same resolution works, so it is the fullscreen state, not the swapchain size); Direct3D 12 drew the UI and
the shroud but no battlefield (terrain triangles flashing for single frames). What the code does about it
(`render3d/gpu.cpp` `describeDevice`, `platform/window_mode.*`, `platform/watchdog.*`):
- **Diagnostics in opend2k.log**: `GPU:` (name, driver name / version / info), `GPU formats:` (every depth / colour /
  MSAA / BC format we pick from), `GPU swapchain:` (compositions, present modes), `Window (...)` lines at creation and on
  every fullscreen change (flags, display bounds, the fullscreen *mode* - we never set one: SDL's desktop fullscreen is
  borderless, not exclusive), `Pointer:` (system or game cursor), and `WATCHDOG: no frame finished for N s - main thread
  phase: ...; last GPU call: ...` every 4, 8, 16 ... s of a hang (the log is flushed per line, so it survives the crash).
- **Fullscreen style** (`fullscreenStyle=auto|desktop|window` in settings.ini, env `D2K_FULLSCREEN_STYLE`): `window` =
  a borderless window over the display's bounds, SDL's fullscreen state never set (no OS fullscreen transition). Auto =
  `window` on Windows with an AMD GPU, else SDL's fullscreen. On Windows the window is always created windowed and goes
  fullscreen after the renderer exists (`D2K_FULLSCREEN_AT_CREATE=1`: as before).
- **Pointer** (`cursorStyle=auto|system|game`, env `D2K_CURSOR_STYLE`): `game` = drawn by the game, no animated OS
  cursor (SDL_CreateAnimatedCursor). Auto = `game` on Windows + AMD in fullscreen.
- **Graphics API Direct3D 11** (`gpuDriver=direct3d11`): SDL's plain renderer, 2D only (the 3D mode falls back to
  Enhanced). The safe start after a start that did not finish rotates Vulkan -> Direct3D 12 -> Direct3D 11 -> Vulkan.
- **Test build 2: the hang in the blank present after a window size change** (logs of issue #7, RX 580 and Ryzen 5800H on
  Vulkan: after `Window: resized ... fullscreen 1` the watchdog shows the main thread in `SDL_RenderPresent (blank, after a
  window size change)` for good; present modes there: vsync + immediate, no mailbox). `App::flushAfterResize` (the first thing
  after a size change; render/platform only, no simulation / save / protocol change) now has modes:
  `resizeFlush=auto|blank|idle|skip|wait` in settings.ini (env `D2K_RESIZE_FLUSH` wins):
  - `blank` = the old behaviour: one cleared frame is presented at once;
  - `idle` = `SDL_SyncWindow` + `SDL_WaitForGPUIdle`, then the blank present;
  - `skip` = no blank present; the next 2 frames draw nothing (events are pumped, 16 ms each), then drawing goes on - the
    renderer re-makes its backbuffer at its own next present;
  - `wait` = `SDL_SyncWindow` + `SDL_WaitForGPUIdle` + the 2 skipped frames, no blank present;
  - `auto` = `wait` on Windows with an AMD GPU, `blank` elsewhere (`D2K_FORCE_AMD=1` selects `wait` on any OS, for tests).
  `presentMode=auto|vsync|immediate` (env `D2K_PRESENT_MODE=vsync|mailbox|immediate` wins): auto = the renderer's choice (vsync);
  `immediate` makes presents not wait for the display, so the frame cap (Options > fps limit) paces the frames; the mode is set
  again after every swapchain re-make (size change). Every step logs a breadcrumb before its GPU call (`SDL_SyncWindow`,
  `SDL_WaitForGPUIdle`, `SDL_SetGPUSwapchainParameters`, the blank present), the log says `Window: size changed to WxH -
  resizeFlush=<mode>`, and a `WATCHDOG:` line ends with `resizeFlush=..., presentMode=...`. `D2K_TEST_FULLSCREEN=F[,F..]`
  toggles fullscreen (and resizes a windowed window) in main-loop iteration F (tests).
  **What AMD testers try, in order** (each needs a fullscreen switch in a battle, then a minute of play): 1. the default
  (auto = `wait`); 2. `resizeFlush=skip`; 3. `presentMode=immediate` (with the default resizeFlush); 4. `resizeFlush=blank`
  (the old build, for comparison). Send opend2k.log of each (the `WATCHDOG:` lines name the last GPU call).
- **Test build 3** (logs of issue #7, Ryzen 5800H iGPU, Vulkan, 2880x1800: the blank present is gone, but the FIRST normal
  present after the switch to fullscreen hangs - vsync and immediate alike; the emulated window is exactly 2880x1800 at 0,0).
  Hypothesis: the driver promotes a borderless window that exactly covers the monitor to independent-flip / exclusive
  fullscreen and its Vulkan present hangs in that transition. Render / platform only (no simulation / save / protocol change):
  - `fullscreenGap=auto|0|1|2` (settings.ini, env `D2K_FULLSCREEN_GAP` wins): the emulated fullscreen window is that many pixels
    SHORTER than the display (height - gap, at 0,0; the missing row stays the desktop / black), so it no longer equals the
    monitor. auto = 1 on Windows + AMD (`D2K_FORCE_AMD=1` too, for tests), else 0. Logged in the `Window (fullscreen requested)`
    line (`fullscreenGap N`). The game uses the renderer's output size everywhere, never the display's.
  - `resizeFlush=hide` (and `rebuild`, an alias): after a size change the window is hidden, `SDL_SyncWindow`, the GPU drained
    (`SDL_WaitForGPUIdle`), shown again, then 2 undrawn frames. A real swapchain release / re-claim
    (`SDL_ReleaseWindowFromGPUDevice` + `SDL_ClaimWindowForGPUDevice`) was NOT done: SDL's GPU renderer keeps its own
    backbuffer and swapchain state and would be left pointing at a window that is no longer claimed.
  - `gpuSync3d=auto|off|fence` (env `D2K_3D_SYNC` wins): `fence` submits the 3D command buffer with
    `SDL_SubmitGPUCommandBufferAndAcquireFence` and waits (`SDL_WaitForGPUFences`) before SDL's renderer composites the 3D image
    (for the D3D12 "no battlefield, terrain flashes for single frames" report). auto = fence on Windows + AMD + Direct3D 12.
    The log has a `3D sync:` line.
  - Diagnostics: `Renderer info:` (name + max texture size) for every renderer, `Direct3D 11 adapter:` (description, VRAM,
    feature level), `Sprite texture failed:` lines (frame, level, size, layer, SDL error; a failed level falls back to the next
    smaller one instead of drawing nothing), and the sprite cache total in the log about every 60 s.
  **What AMD testers try, in order** (fullscreen switch in a battle, then a minute of play; send opend2k.log of each):
  1. the default (gap 1); 2. `fullscreenGap=2`; 3. `resizeFlush=hide` (or `rebuild`); 4. `gpuDriver=direct3d12` (2D works there;
  3D with the default fence sync, `gpuSync3d=off` to compare).
- **Test build 4: the fix for the fullscreen present hang** (established cause: AMD's Vulkan driver promotes a window that
  covers the whole monitor to EXCLUSIVE fullscreen unless the swapchain says otherwise; test build 3's one-pixel gap was a
  workaround). Windows / Linux builds fetch SDL 3.4.20 (`cmake/FetchSDL.cmake`) and now apply
  `cmake/patches/sdl-vulkan-fse-disallowed.patch` (idempotent, `cmake/ApplySdlPatch.cmake`; the patch header has the
  reasoning): on Windows SDL's Vulkan backend enables `VK_KHR_get_surface_capabilities2` + `VK_EXT_full_screen_exclusive` when
  the driver has them and creates the swapchain with `VkSurfaceFullScreenExclusiveInfoEXT{DISALLOWED}` (the same thing
  mpv/libplacebo and Dolphin do), treats `VK_ERROR_FULL_SCREEN_EXCLUSIVE_MODE_LOST_EXT` like out-of-date (swapchain
  re-make) and asks for at least 2 swapchain images (AMD may report `minImageCount` 1 for fullscreen, which makes
  `vkAcquireNextImageKHR` wait forever). opend2k.log says `Vulkan full-screen exclusive: disallowed|default|unsupported`
  once at the first swapchain. **`D2K_VK_FSE=default`** (env) turns the patch's behaviour off (A/B comparison); the default
  is `disallowed`. `fullscreenGap` auto is back to **0** (the window is exactly the monitor, the taskbar hides normally);
  1 / 2 stay for testers. Metal / Direct3D are untouched. A second patch, `sdl-vulkan-minimized-start.patch` (2026-12-23): a game started
  minimised crashed in the NVIDIA driver, because SDL did not register a window whose surface is still 0 x 0. Direct3D 12 3D: the 3D renderer uses no R11G11B10 / typed UAV
  (storage) textures (formats: RGBA8, RGBA16F, R32F, R16F, D32S8 / D24S8 / D32 depth, BC1/3/5), so the "no battlefield" suspect
  is not a format problem; testers on D3D12 3D may also try `msaa=0` in settings.ini (not changed by default).
  Test build 4 switches (settings.ini; the startup line `AMD test switches:` in opend2k.log lists every one with its effective
  value; build 4 is a broad diagnostic build, test build 3 is not to be used any more):
  - `vkExclusiveFullscreen=auto|disallow|allow|default` (passed to the patched SDL as env `D2K_VK_FSE` = disallowed | allow |
    default, a variable set by hand wins): auto = disallow wherever the extension exists (Windows); `allow` chains
    `ALLOWED` (to compare); `default` leaves the swapchain as SDL 3.4.20 makes it. With allow / default on Windows + AMD,
    `fullscreenGap` auto is 1 again (the test-build-3 workaround), otherwise 0.
  - `vkMinImages=auto|2|3` (env `D2K_VK_MIN_IMAGES`): auto = max(2, minImageCount); 3 = at least 3 images.
  - `fullscreenGap=-1|0|1|2`: -1 = the emulated fullscreen window is ONE pixel TALLER than the display (the Legion: the taskbar
    hides, Alt+Tab works).
  - `fullscreenTopmost=auto|off|on` (env `D2K_FULLSCREEN_TOPMOST`): on = `SDL_SetWindowAlwaysOnTop` while the gapped emulated
    fullscreen window has focus, dropped on focus loss and when leaving fullscreen; auto = off.
  - `msaaAmdD3d12=auto|on|off` (env `D2K_MSAA_AMD_D3D12`): off = 1x MSAA for the 3D mode on Windows + AMD + Direct3D 12; auto =
    on = unchanged. The log has a `3D MSAA:` line and the renderer's own line with the samples it got.
  - `uploadBands=auto|off|on` (env `D2K_UPLOAD_BANDS`): SDL 3.4.20's Direct3D 11 renderer makes a full-size STAGING texture
    on every `SDL_UpdateTexture` (~15 MB per layer per level for a 1944x1944 building frame); if that fails on AMD the sprite
    stayed empty and nothing was logged (large buildings missing). Uploads are now checked (`render/tex_upload.hpp`): a failed
    one is retried in 256-row bands, then logged (`Sprite texture upload failed: frame, level, WxH, layer: error`; also
    `Texture upload failed:` for the tile / shroud / wildlife atlases) and the sprite falls back to the next smaller level.
    `on` = textures over 1024 px tall always go up in bands; auto = on for direct3d11 only.
  **What AMD testers try, in order** (fullscreen switch in a battle, then a minute of play; send opend2k.log of each):
  1. the default; 2. `vkExclusiveFullscreen=allow` (to compare); 3. `fullscreenGap=1`, then `-1`; 4. `fullscreenTopmost=on`
  (with a gap); 5. `resizeFlush=hide`; 6. `msaaAmdD3d12=off` (3D on Direct3D 12); 7. `gpuDriver=direct3d12`.
- `D2K_FORCE_AMD=1` runs the AMD defaults on any GPU (`0` turns them off); `D2K_PRESENT_MODE=vsync|mailbox|immediate`.
- Direct3D 12 suspects (not changed, to test): the 2D map draws thousands of distinct textures per frame at 2880x1800 and
  SDL's D3D12 backend switches its shader-visible descriptor heap (2048 samplers per command buffer) mid-frame - tables bound
  before the switch are not re-bound; NVIDIA tolerates that, AMD may not (also see the sampler heap note below). 3D:
  the depth buffer (`D32_FLOAT_S8_UINT`, MSAA 4, `store_op DONT_CARE`) and the sun shadow map are logged by `GPU formats:`.

**Anisotropic filtering is off on Direct3D 12** (`createWindowAndRenderer`): with SDL 3.4.20 an anisotropic
sampler in the 3D mode broke the device - right after the tile array every texture / buffer creation failed
with `DXGI_ERROR_INVALID_CALL` and the game crashed (all terrain styles; 2D was fine). Bisected on an RTX 3080
(2026-11-13) with `D2K_GPU_FEATURES=clamp` / `=aniso` (one feature only): depth clamping alone works,
anisotropy alone crashes. With anisotropy off, D3D12 passes `SDL_RENDER_GPU_DEBUG=1` silently in all three
terrain styles and a 6000-frame battle. `D2K_D3D12_ANISO=1` turns it back on (to retest a newer SDL). Vulkan,
the Windows default, keeps anisotropy.
**HDR is off on Direct3D 12 too** (`gpuHdrOk()`): the half-float 3D scene failed to create a pipeline
(`E_INVALIDARG`: a black battlefield) and the extended-range output swapchain crashed (command list close
failed). D3D12 runs an 8-bit scene and SDR output; `D2K_D3D12_HDR=1` retests it. The same holds for Enhanced (2D):
with modern lighting its half-float lighting composite gave a black battlefield in a visible window (a hidden
one-frame window rendered fine), so `Session::hdrIfOn` returns nothing on D3D12 (8-bit lighting).
**The likely common cause (found 2026-11-20 on the Legion, 0.0.3 test):** every draw through the custom fragment shader of
SDL's GPU renderer (`SDL_GPURenderState`: `render/hdr.*` tone map) fails on D3D12 - `CreateGraphicsPipelineState`
returns `E_INVALIDARG` each frame (visible only with `SDL_RENDER_GPU_DEBUG=1`) and the draw is dropped, whatever the
target format. It also hit the Reimagined **Realistic grade** on the 8-bit scene (`gradePass`: a nearly black battlefield
on D3D12, Vulkan fine) and any **display adjustment** (brightness / contrast / gamma / saturation not 0: the whole frame
goes through `Hdr::presentCanvas` - a black screen). Checked and equal to SDL's own `texture_rgba.frag`: the input
signature (COLOR0, TEXCOORD0 at registers 0 / 1, SDL's vertex shader outputs them the same way), the register spaces
of the root signature (t/s space2, b0 space3), and the DXIL signature; the exact reason needs the D3D12 SDK layers
(not installed on the Legion). So `render3d::gpuRenderStateOk()` is false on D3D12 and `Hdr::available()` says no:
the callers draw without it (no Realistic grade, no display adjustments on D3D12). `D2K_D3D12_RENDERSTATE=1` retests
it (a newer SDL). When D3D12 is the requested
backend (Graphics API setting / `SDL_GPU_DRIVER`) the HDR-output start-up (a window one pixel short, resized at
the first frames) is skipped too - it crashed there. Known gap (accepted for 0.0.1): Auto falling back to
D3D12 on a PC without a Vulkan driver still takes that start-up when HDR output is on (the backend is only
known after the window exists).
Hidden windows (one-frame runs: `--screenshot`, `--simtest`, tests) never start HDR output: a hidden window
acquires no swapchain image, so the GPU renderer's backbuffer kept the one-pixel-short size while the output
reported the full size (viewport / scissor past the target: SDL asserts, Vulkan `VK_ERROR_DEVICE_LOST`).

Run with `SDL_RENDER_GPU_DEBUG=1` (SDL's GPU validation; add `SDL_ASSERT=always_ignore` so an assert
logs instead of prompting; `MTL_DEBUG_LAYER=1` for Metal's own) — it must stay silent in all three
graphics modes. Rules it enforces that bit us:
- device features: SDL's GPU renderer turns depth clamping and anisotropy off unless asked.
  `createWindowAndRenderer` asks for both and falls back without them (`D2K_GPU_FEATURES=0` forces the
  fallback); pipelines use `enable_depth_clip = gpuDepthClip()` (clamped as before when available)
  and samplers enable anisotropy only if `gpuAnisotropy()`. The log line `Renderer: SDL GPU renderer
  on ... (depth clamp on|off, anisotropy on|off)` says which;
- no SAMPLER usage on integer formats (the tile index map is R32_FLOAT);
- SDL 3.4's D3D12 backend gives a command buffer shader-visible heaps of 2048 sampler descriptors; a
  draw writes one per bound sampler when the bindings changed, a blit one. Crossing a heap boundary
  with a multi-sampler draw writes past the heap and leaves tables bound earlier in the old heap
  (device removed: DXGI_ERROR_INVALID_CALL, then NULL uniform buffers inside SDL). So: keep bulk GPU
  work (thousands of blits / mip levels) in its own command buffers and keep per-frame sampler
  rebinds well under ~2000 (SDL skips a rebind of the same texture + sampler).

**GPU failures (issue #3, 2026-11-27)**: a player on Fedora (Intel UHD 620, Mesa 26.2 ANV, 0.0.3) saw the briefing
stay on screen with the battle music playing (dead buttons), then a SIGSEGV in `VULKAN_INTERNAL_CreateUniformBuffer`
(SDL 3.4.20 dereferences the NULL buffer when the allocation fails, reached from `SDL_BindGPUGraphicsPipeline` of the
3D shadow pass). SDL does not recover from a failed submission: the command buffer is never recycled, so after a lost
device every frame leaks its uniform / transfer buffers and the screen keeps the last picture until memory runs out.
Not reproduced on lavapipe (llvmpipe 25.2, also under the validation layer: no errors; SPIR-V passes `spirv-val`).
Now (`render3d/gpu.*`): every 3D pipeline is made through `createPipeline` (failures logged by name) and draws of a
nullptr pipeline are skipped; the 3D submissions go through `gpuAcquire` / `gpuSubmit` / `gpuSubmitWithFence`, which log
the first failures with `SDL_GetError`; a failure while the 3D mode runs (or model pipelines that failed) drops the game
to the Enhanced battlefield with an on-screen message (Session::sync3d / takeNotice); a lost device (an error naming
VK_ERROR_DEVICE_LOST / DXGI_ERROR_DEVICE_REMOVED, also SDL's own "Failed to acquire swapchain texture" line, seen by a
log hook) shows a message box, sets the Enhanced preset when 3D was on and closes the app (App::handleLostGpu). A failed
game start (Session construction) or an exception in a game frame returns to the menu with a notice.
`D2K_GPU_FAIL=submit:N | lost:N | sdllost:N` simulates the three cases.

Rejected alternatives: a second device/window (no texture sharing, two swapchains), reading the 3D
frame back to the CPU (far too slow), `SDL_GPURenderState` (custom fragment shaders only — no
depth, no 3D vertex input).

## Shaders

Two sources, kept in step by hand (same entry points, uniform blocks and maths):

- **MSL** in `shaders_msl.hpp` (terrain, sprites) and `models_msl.hpp` (models, shadows) —
  `SDL_GPU_SHADERFORMAT_MSL`, compiled at run time by SDL_gpu's Metal backend (macOS, iPadOS). Slots per
  `SDL_CreateGPUShader`: uniforms `[[buffer(n)]]`, textures `[[texture(n)]]` with matching `[[sampler(n)]]`,
  vertices via `[[stage_in]]`.
- **HLSL** in `shaders.hlsl` (every entry point: `terrain_vs/fs`, `sprite_vs/fs`, `model_vs`,
  `model_shadow_vs`, `model_fs`, `shadow_fs`, the designed terrains' `terrain2_fs`, `terrain3_fs`, `rock_vs/fs`,
  `depth_fs`), registers per SDL's rules (vertex uniforms `b0 space1`; fragment
  textures/samplers `t[n]/s[n] space2`, uniforms `b0 space3`; attributes `TEXCOORD<location>`). Some entry points are another one with
  parts left out: `ground_fs` and `groundbake_fs` are the two halves of `terrain3_fs` ("Ground cache"), `modelsolid_fs` and
  `modelpbrsolid_fs` are `model_fs` and `model_pbr_fs` without everything that can discard a pixel (for models of which nothing is
  cut out, built up, burnt or left out). In HLSL both build scripts define `D2K_ENTRY_<name>` for each entry point, in MSL
  `shader_blobs.cpp` puts a `#define` in front of the source. Built offline:
  - **SPIR-V** (Vulkan: Windows, Linux; also MoltenVK) — `tools/compile_shaders.sh` runs glslangValidator with
    `--auto-sampled-textures` (each texture + sampler pair becomes the combined image sampler SDL's Vulkan backend
    binds; spaces become descriptor sets) and writes `shaders_spirv.inc`, which is checked in, so no build needs a
    shader compiler. Re-run it after editing `shaders.hlsl` (`brew install glslang spirv-tools`).
  - **DXIL** (Direct3D 12, Windows) — `cmake/CompileShadersDXIL.cmake` runs `dxc` (Windows SDK / Vulkan SDK) at
    build time → `<build>/generated/shaders_dxil.inc`, `D2K_HAVE_DXIL`. `D2K_DXIL=AUTO|ON|OFF`, `D2K_DXC=<path>`.

`shader_blobs.*` picks per device: MSL, else DXIL, else SPIR-V (`SDL_GetGPUShaderFormats`). `gpu.cpp` creates
the GPU renderer asking only for devices that accept the formats this build carries
(`SDL_PROP_RENDERER_CREATE_GPU_SHADERS_*`): a Windows build without dxc therefore gets Vulkan instead of
Direct3D 12; if no such device exists it retries with any GPU device (2D works, 3D falls back to Enhanced).
`SDL_GPU_DRIVER=vulkan|direct3d12|metal` forces a driver.

Verified on macOS: the SPIR-V path through Vulkan/MoltenVK
(`SDL_GPU_DRIVER=vulkan SDL_VULKAN_LIBRARY=/opt/homebrew/lib/libMoltenVK.dylib ./build/d2k --map A1V1.MAP
--graphics 3d [--models3d new] --screenshot out.bmp`) renders the same picture as Metal (mean difference
0.002/255, no pixel off by more than 16 — MSAA resolve). DXIL is compiled only on Windows (no dxc on macOS) and
is verified by the Windows CI job / a Windows build.

## Terrain

`Terrain::build` classifies every cell from its flags (the TILEATR bits copied in at setup):

- **sand** (sand bit, incl. spice and dunes): level 0; spice is raised 0.6 px per amount step
  (re-checked ~2.5x per second, so harvested fields flatten);
- **dunes** (terrain type 2): + two crossing low-frequency sine waves (7 px, crests ~5 tiles apart),
  weighted by a blurred dune mask so they fade out at the edges;
- **rock** (passable and not sand, or build-on / concrete / building cells): a plateau
  (`kRockHeight` 22 px) — with a 3-cell ramp where rock meets sand through passable cells (vehicles
  drive up a slope), full height elsewhere;
- **impassable, not sand** (cliff faces, outcrops): their level is relaxed between the fixed
  neighbours (80 Gauss-Seidel sweeps of the 4-neighbour mean), so a cliff band becomes a steep
  slope from the plateau down to the sand; impassable cells 2+ cells from anything passable rise
  0.35 levels per cell (max 3): outcrops / mesas. Impassable cells whose tile colour is much nearer
  this map's mean sand colour than its mean rock colour (crater floors) count as sand.

Mesh: 2 vertices per cell edge (cell centres are vertices: a cell's own level is exact there, so
narrow cliff bands stay steep), alternating diagonals. Per vertex: position, normal (central
differences), and sun visibility from a soft heightfield shadow march towards the sun (NW, 40°;
penumbra widens with distance) — baked, no shadow map. A 128x128 map is 66k vertices / 131k
triangles, one draw call.

Texturing: the session's `TileAtlas` (upscaled tiles or the art pack's) is blitted into a
`texture2d_array` (one layer per tile, ≤128² texels, full mip chain, generated on the GPU; built in
batches of 64 layers in a COLOR_TARGET scratch array, one command buffer each, and copied into the
SAMPLER-only array - see "Direct3D 12 / validation rules" above), and an R32_FLOAT texture holds each
cell's tile index as an exact integer (read with `Load`/`read()`, never filtered; an integer format may
not be sampled) (re-uploaded when tiles change: spice, concrete, rubble). The fragment shader projects the tiles top-down (`world xz / 32`), samples with gradients
of the continuous coordinate (no mip seams at tile borders). Light: ambient 0.62 + diffuse 0.55 ×
N·L × shadow, normalised so flat ground shows the tile colours exactly as in 2D; slopes facing the
sun get brighter, the others darker. Shroud: the Enhanced soft shroud mask (`SoftShroud::mask`)
multiplies terrain and objects (a sprite takes the darkness of its ground point, so tall sprites do
not leak past the edge). The shaders sample it with a linear clamp sampler at `world xz / map size`,
so they do not depend on its resolution: 4x4 texels per cell (8 px) since soft shroud version 2
(0.0.4; 2x2 before), with the analytic ~3-tile edge, the unit light and the reveal dissolve all in
the texels themselves (docs/enhanced-graphics.md "Soft shroud") - no shader change, and every fully
shrouded cell is exactly black over its whole area under that filter. `Options::shroudFade`
(Shroud = Soft) is passed to `SoftShroud::setFrame` with the frame's `dt` before `mask()`, so the 3D
view dissolves exactly like Enhanced 2D; the mask is brought up to date inside the frame's
motion-interpolation scope, so the unit light follows the drawn units. (With Shroud = Classic the 3D
view uses the same mask without the dissolve.) Distance haze towards a dusty fog colour (also the clear colour).

### Building foundations

Every terrain style levels the ground under buildings (`Terrain::updateFoundations`, called every frame by
`Renderer3D::render`; a sorted list of footprints is compared, so it costs nothing until a building is
placed or removed). Models stand on the levelled height (`Terrain::foundationAt`, docs/3d-models.md
"Placement"). The height sample comes from the first occupied cell. A heavy factory leaves the top-left
corner of its box empty, so that corner can be higher or belong to another building. Vehicles on the apron
stand on the same foundation as the workshop. Before foundations existed, building models were placed at
the art box's highest terrain point, so on uneven ground parts of them hovered. The 2D Enhanced terrain bake
(`terrain_bake.cpp`) keeps the natural relief (`enableFoundations(false)`). Heights come from `hNat_` (the
heightfield before foundations, kept per vertex because the faithful relief comes from the layout guide that
only exists during `build`).

- **Level** (`setFoundations`): per alive building, its occupied cells (`tilesOccupiedAll`) get one height, the
  `kFoundationLevel` = 0.3 quantile of the natural heights of their vertices. A low quantile sets a building on
  sloping ground into the slope (a cut on the uphill side) rather than onto a fill that stands out over the
  ground below as a mound.
- **Neighbours**: two footprints a gap apart may differ by at most (`kFoundationRamp` + `kFoundationRampOver`) x the
  gap, so their ramps agree. Touching footprints where a cell units drive over (an apron: `tilesOccupiedAll`
  minus `tilesOccupiedSolid`, e.g. the construction yard's bottom row) meets the other may differ by
  `kFoundationTouchStep` = 3 px: a small lip, not a wall. Solid against solid is free (a turret beside a wall
  keeps its own level; nothing drives over that border). Every pair over its limit is pulled together (64
  passes at most), the smaller footprint moving more. One shared height per touching group was tried: a base
  on a slope then sank or rose by the whole relief at its far end (30-55 px cuts).
- **Ramps** (`applyFoundations`): two bounds per vertex, geodesic cones from the footprints: U = min over
  footprints (F + the cheapest path cost to it), L = max (F - that cost), where a path step costs its length x
  the rate of the ground it crosses, max(`kFoundationRamp` = 0.3, the natural slope over +-8 px +
  `kFoundationRampOver` = 0.12). Two multi-source Dijkstra runs (8-neighbourhood) over the rectangle plus
  `kFoundationReach` = 160 px. The natural height is clamped into [L, U]: kept where it already lies inside
  (gentle ground near a building stays as it is), else the bound - a ramp from the footprint's edge down (fill)
  or up (cut) that meets the natural ground. U and L change by at most the local rate per px, so the result is
  never steeper than max(0.3, natural slope + 0.12): on the passable ground of the Reimagined guide (ramps
  <= `TerrainGuide::kReimRamp` 0.35) at most about 0.47. On a cliff face the rate follows the face, so the cone
  climbs (or drops) with it: a cliff beside a building keeps its face and top. Footprint vertices are exactly F
  (where footprints touch: the middle of their heights; likewise where two cones disagree). Paths end at
  `kFoundationReach`; the last 32 px blend back to the natural height. Only the vertices whose height changed
  (+ the shadow march's reach) get new normals and baked sun visibility; the mesh is re-uploaded.
- **Easing on removal** (`updateFoundations(w, dt)`): a building that dies keeps its pad while its death sequence is
  drawn (it stays in the footprint list until `freeBuilding`); then the ground returns to the natural relief with a
  critically damped spring per vertex (`kFoundationEaseOmega` 4.5 /s, ~1.5 s, no abrupt start) instead of snapping in
  one frame (11.4 px in one frame on H5V1 before; at most 0.63 px per frame after). `Terrain::height()`, picking and
  the mesh all follow the drawn ground. A new footprint, or one whose height moved, still levels at once (its model
  stands on that height). `D2K_FOUNDATION_INSTANT=1` = the old snap (A/B); dt < 0 (tools, one-frame renders) = instant.
  Only a footprint that is NEW (position / mask not in the old list) snaps the rectangle. A footprint that merely changed
  height - a neighbour went away and the pair limits relaxed, the usual case in a dense base - eases too (before, any
  height change disabled the easing for the whole rectangle: a destroyed refinery in E9V1 snapped the ground 22.5 px in
  one frame; now at most 0.6 px per frame). `foundationAt` adds the pad's current easing offset, so models follow the
  drawn ground; a spice refresh over an easing pad keeps its offset. `D2K_TERRAIN_JUMP_LOG=1` logs the largest
  per-frame vertex change (check), `D2K_LIST_BUILDINGS=1` with `--kill-building` lists every building.
- **Sticky levelled ground** (2026-11-29, owner: "if a building is destroyed, the terrain stays the same"). A footprint
  that disappears (destroyed or sold) becomes a permanent *ghost* pad (`Terrain::ghosts_`, a `Foundation` with `ghost`
  set): same cells, the height it was drawn at, kept for ever as a footprint in `setFoundations`, so nothing changes at
  removal (no easing back; E9V1 refinery 58 49: 0 vertices) and the concrete / scorch decals and the clutter
  suppression (`foundationAt`) stay consistent. A newer pad replaces older ghosts on the cells it covers. A new building
  over ghosts takes the pad height instead of the quantile: all its cells on pads within `kFoundationPadTolerance`
  (1.5 px) = the biggest pad's height exactly (a turret on a wind trap pad: 0 vertices changed); a partial overlap = the
  mean of the overlapped pads' heights, so only the natural cells (and the odd pad cell) change, at placement as before.
  A pad is FROZEN once levelled (`Foundation::frozen`: a live building already in `found_` keeps that height): removing
  or adding any other building never re-levels it or the ground and rocks around it; only a new building levels its own
  cells (pair relaxation moves only new pads). Selling or destroying: 0 vertices change over the whole map. Render state only, not saved: after a load (or `build()`) the pads are
  re-derived from the current buildings as at map start; pads of buildings destroyed before the save are gone (owner
  accepted). `D2K_FOUNDATION_EASEBACK=1` = the previous easing-back behaviour (A/B), `D2K_SPAWN_AT="tick:side:type:tx:ty;..."`
  cheat-spawns buildings for checks. Check (E9V1, camera lock 58 49): destroy 0 changed, turret 0, light factory at
  57,49 snaps 213 vertices (max 3.3 px) at placement.
- **Building death fade** (Reimagined + Modern effects, `ModelRenderer::prepare`; `D2K_BUILDING_DEATH_FADE=0` = the old
  pop). The original draws a destroyed building whole for its 30-tick death (state 17) and frees it on the last tick;
  its explosions are short, so in 3D the whole model (every part: roofs, pads, base plates) and its sun shadow left the
  frame in ONE frame (H5V1 wind trap, 60 fps recording: 12.9 mean abs level change in the footprint at the removal frame
  against ~3 around it). Now, from the death timer (interpolated by the real frame time against the measured tick
  period, so it moves every frame): the model chars (the vehicle hulks' shader: `Draw::wreck`), its lamps go out, from
  40% it crumbles away and sinks into the footprint (the body matrix is squashed to 10%), and from 55% it no longer casts
  a shadow; it is gone before the removal tick. Only a building seen dying from timer >= 2 does this (sold / removed
  ones, timer 0 / 1, keep their own animation). The slab (the cells' concrete flag) stays, as in the original, with the
  explosion scorch. Simulation untouched. After: 3.0 at the removal frame. Enhanced 2D crumbles its sprite already.
- **Why** (owner, 2026-11-17, 3D Reimagined: "when I build some building it ... could make some hills where the
  units can go up", a refinery south of the construction yard on 2PLAY1). The first version levelled to the mean
  and blended back over a fixed 14 px skirt. Reimagined's relief is 1.6-2.4x taller and its guide lets passable
  ground ramp up to 0.35 towards the cliff tops, so buildable cells can be anything but flat (the refinery's
  site there spans 6..51 px). The mean then sat 15-25 px off the natural ground at the footprint's edges, and the
  14 px skirt made it a terrace wall: 2.77 px per px on drive-on cells, 1141 sample pairs steeper than 0.5 with
  the base built (`--place-all`). Adjacent buildings levelled apart gave a further step on the yard's apron.
- **Measured** (`terrain_scan --refinery` / `--place-all` / `--measure-foundations`: drive-on cells without a
  building within 3 cells of a footprint, Reimagined, the slope between samples 4 px apart that the
  foundations made steeper than the natural ground): 2PLAY1 refinery steepest 2.77 -> 0.53, pairs > 0.5:
  920 -> 19; 2PLAY1 base 2.77 -> 0.53 (1141 -> 19); 2PLAY5 base 2.53 -> 0.62 (1434 -> 206); 2PLAY3 base
  1.53 -> 0.52 (930 -> 7); campaign bases (A4V1, A8V1, H5V1, H7V1, H9V1, O6V1, O8V1, O9V1, A9V2) pairs > 0.5
  down 8-30x (e.g. H5V1 4767 -> 506; the steepest that remain, up to 1.7, are on naturally rugged spots). No
  new hollows (the added pit depth stays <= 6.2 px, was up to 11.3). Building the terrain with the foundations costs a
  little more (A9V2 Reimagined, Debug: +440 ms over the no-foundation build, was +46); one building placed in play
  re-levels its neighbourhood in ~55-70 ms in a Debug build (much less in Release).
- **Not covered**: the faithful shader (`terrain3_fs`) still lights rock with the guide's macro slope, not
  the mesh normal, so a cut or fill shows in the silhouette, the shadows and the units' height, not in the
  rock's shading.

## Terrain v2 ("3D terrain: Designed")

Options → **3D terrain: Original tiles / Designed** (3D only, same row as Panel transparency; also in the
in-game options; `settings.ini terrain3d=tiles|designed|faithful`; `--terrain3d tiles|designed|faithful`). The 3D
preset and new players: Faithful ("Terrain v3" below); the struct default (one-frame runs): Designed.
Original tiles is the terrain described above, unchanged (checked pixel-wise). Designed replaces the stretched
32 px tiles with designed terrain in the spirit of OpenCNC3D; gameplay is untouched (shapes follow the cells).
Code: `render3d/terrain_v2.*` (`DesignedTerrain`), shaders `terrain_v2_msl.hpp` + the "designed terrain" part of
`shaders.hlsl` (`terrain2_fs` with `terrain_vs`, `rock_vs` / `rock_fs`).

**Assets** (`assets/terrain/`, all CC0, sources in `assets/terrain/LICENSES.md`): ambientCG 1K-JPG material sets
(albedo, OpenGL normal, displacement, AO) for sand / dunes / rock / cliff / rough / spice / concrete and Poly Haven
rock scans (Namaqualand boulders + cliff). `tools/fetch_terrain_assets.py` downloads the textures (~28 MB, stdlib
only; gitignored); the rock meshes (decimated to ~1400 triangles in Blender by `--rocks` /
`tools/terrain_rocks_blender.py`, ~50 KB each) are checked in. JPEGs are decoded with stb_image
(`third_party/stb`). Missing assets → a log line and the original tiles. Copied into the app bundle / install tree.

**Heightfield** (`Terrain::build(..., designed = true)`): 4 vertices per cell (the original-tiles mode keeps 2),
the same levels plus noise — an uneven plateau top (±1.7 px), curved asymmetric dune ridges (long windward
rise, short lee side, crests ~4.5 cells apart, bent by noise), a gentle swell of open sand, craggy rough rock
(terrain types 3 / 5) and rugged cliff bands. Every impassable rock band is raised to at least the plateau level
(a ridge / plateau rim; its faces are covered by rock meshes) instead of sloping down to the sand. Spice does not
move the ground (it is a material); `refreshSpice` only recomputes the changed region anyway.

**Materials**: per cell from the flags — concrete bit → concrete; sand class (incl. sand-looking impassable cells)
→ dunes (terrain 2) or sand; rock class → rough (terrain 3 / 5, walk-only) or rock; impassable → cliff. Two RGBA8
splat textures, 8 texels per cell: the material is looked up through a noise warp (organic boundaries, ≤0.6 cell),
blurred twice (radius ¼ cell); concrete is neither warped nor blurred: its binary channel, bilinearly filtered,
crosses 0.5 exactly on the cell edges and the shader thresholds it there (a one-pixel ramp), so slabs end in a crisp
border instead of bleeding into the rock; the slabs themselves are drawn by `concreteSlab` (docs/enhanced-graphics.md
"Concrete"). Concrete changes rebuild only the changed cells' part of the splat. Spice: an RG8 texture per cell
(presence = the amount up to thin spice, richness = what lies above it, blurred over two cells; follows
harvesting), read as an organic field (`spiceField`: three-scale noise warp, round kernel, the richness broken
into clumps - docs/enhanced-graphics.md "Spice"), broken into grains, with darker reddish mounds in the cores
of thick spice. Shader per pixel: for the materials with weight > 0 — anti-tiling sampling
(Inigo Quilez's technique 3: a low-frequency noise switches between 8 offset copies of the texture), triplanar on
steep rock / cliff / rough, normal map with a per-material strength, then a **height blend** (each material's
displacement in its albedo alpha: sand fills the cracks of the rock), a large-scale brightness variation, the same
light / shroud / haze / edge fade as the tile shader.

**Colour lock**: each material is tinted so its mean colour equals the mean colour of this map's own tiles of
that class (from the session's tile atlas at run time — nothing derived from the game data is stored): half per
channel, half by luminance (unifies the scans' hues). Spice's difference to the sand is exaggerated (×2.4; its
tiles are sand with specks). Each tileset keeps its own palette and mood.

**Modelled cliffs**: for every impassable cell, one rock per face that drops ≥6 px to a neighbour: an elongated
rock-scan mesh (40–56 px along the face, 24–36 across, long axis along the face ±17°, random variant and 180°
flip) from 5 px below the low side to 1–8 px above the ridge, plus sometimes one on the ridge (always on cells
without a face: mesa tops). Rough rock gets 0–3 small stones per cell. Instanced (one draw per rock type, 6),
rock textures recoloured by luminance to the cliff colour with a fifth of their own hue, per-instance brightness,
contact darkening near the ground, baked sun visibility of the terrain at the rock. Rocks are 1k–5k instances per
map (A5V1 ≈ 1100, a 128×128 skirmish ≈ 5200).

**Cost** (M4 Pro, Debug build, 4PLAY10 128×128 skirmish, `--battle`, zoom 0.45, tilt 50°, 600 frames):
CPU update+render avg 2.74 ms (tiles: 2.80), frames locked to vsync. First use: textures decoded in ~2 s
(Debug; once per run), terrain build ~1.3 s on a 128×128 map in Debug (well under that in Release).

Colour (owner, 2026-11-09): after the lock, sand / dunes are pushed warmer (saturation ×1.25, slight orange
bias), rock ×1.15, rough rock more saturated and darker brown, cliffs ×1.2; rock scans keep a tenth of their own
hue (was a fifth). The same terrain is baked top-down for Graphics: Enhanced (docs/enhanced-graphics.md
"Designed terrain"; the shaders' `fog2.w = 2` = bake mode: no shroud, no map-edge fade).

Not yet: sprites' depth vs rocks uses the heightfield (a unit right behind a tall
rock can be partly hidden by it). Rock shadows: see "Sun shadows" below.

## Terrain v3 ("3D terrain: Faithful" - Designed (faithful))

Option value `faithful` (label "Faithful"; the terrain of the 3D and Enhanced presets since 2026-11-11). The
designed materials laid out after the ORIGINAL tiles: the sand and the buildable rock are the Designed
ones; cliffs, non-buildable rock and concrete follow the original (owner notes 2026-11-10/11).
Code: `render3d/terrain_guide.*` (`TerrainGuide`),
`DesignedTerrain` with `TerrainStyle::Faithful` (`terrain_v2.*`), the fragment shader `terrain3_fs`
(`terrain_v3_msl.hpp`; HLSL twin in `shaders.hlsl`; its source is the head of the Designed shader - structs,
noise, anti-tiled sampling, shadows, spice - plus its own body, so `terrain2_fs` is not touched).

**Why a guide.** The original tiles are pictures of a 3D scene (seen obliquely from the south, lit from the
south-west): where the rock ends, where a cliff stands and how wide its face is, where rock is plain and
where broken, is in their pixels, not in the cell flags. `TerrainGuide::build` reads the map's tiles at run
time - like the colour lock, in memory only, nothing stored or shipped - and makes four fields (RGBA8 texture
with mips, 32 texels per cell, 16 on maps over 96 cells; the CPU copy is freed after the upload):

- **rock** - a tile pixel is sand or rock by its chromaticity between the map's mean sand and mean plain-rock
  colours (3 x 3 blur; 99 % of the plain tiles' pixels come out right); sand counts only when it connects to
  open sand (flood fill), so pale facets inside a cliff stay rock. Cells with the sand flag are all sand,
  build-on / concrete / building cells all plain rock;
- **tone** - (luminance - plain rock's) / plain rock's, thin features a little emphasised;
- **rugged** - local contrast (5 x 5 luminance std against plain rock's own grain) or dark: 0 plain, 1 broken;
- **height** - 0 sand .. 1 a cliff top. All rock stands 4 / 30 above the sand (a step 8 px wide along its
  outline). The rest follows the game's passability (owner, 2026-11-11, checkpoint 4): only a cell no
  vehicle can use - no drive-on bit, the terrain test of `World::canUnitUseSquare` for every wheeled and
  tracked unit - may carry a face, and only where the original paints one:
  - *faces*: rock whose mean tone over 13 x 13 px is 10 .. 24 % darker than plain rock (the original's
    shaded rock and crevices). The share of face in a blocked cell's rock is its *strength* (an eighth: 0,
    a third: 1); infantry-only rock and outcrops enclosed by the plateau have none;
  - *level* per cell: sand, vehicle-passable shores and crumbling edge cells (part sand, strength under
    0.35) 0; every other rock cell is relaxed (Laplace) between them and the strengths - the plateau behind
    an edge cliff is level with it and slopes away gently, a mesa's plain top stands as tall as its rim, a
    cliff tapers off towards a crumbling end;
  - *inside a cell*: passable rock lies at the bilinear level of the passable cells (no relief from a cliff
    beside it reaches in). A blocked cell rises from the sand outline across a face profile - an
    anisotropic distance (Dial), a face being 12 px wide on the south side, 9 px east / west, 8 px north
    (2D bake: 20 / 10 / 5) - to its level, and meets the level of passable rock next to it over 24 px.
  For the 2D bake `heightAt()` (the mesh) is the same relief at half height: seen from above the mesh only
  casts the shadows.

It also measures the map's colours: plain sand, plain rock, and the broken rock's five tone levels (edges at
tone -0.58 / -0.30 / -0.07 / +0.20), keeps the per-cell blocked mask (`cliffCells()`, into the splat's
alpha: the shader's gate for faces, dark tones and the rim) and lists the boulders: every blocked cell that
does not stand tall (level under 0.45) gets a boulder field - 3 - 7 rocks of 9 - 15 px, or 2 - 4 of 6 - 9 px
where infantry can walk - on the original's dark lumps first, then spread over its rock, and around the
middle of a cell whose art is no rock at all (wrecks, bones); a boulder is kept inside the blocked cells (it
does not hang over into a cell vehicles can use). No blocked cell is left looking like open
ground; no cell a vehicle can use gets relief, dark rock or a boulder (audit: README of the review folder).

**Heightfield** (`Terrain::build(..., guide)`): the designed grid and sand relief (dunes, swell); the rock's
height is the guide's x 30 px (`kCliffHeight`). Plateaus lie 4 px above the sand, cliffs and ridges are
real geometry; the plateau behind an edge cliff is level with the rim and slopes away gently.

**Shader** (`terrain3_fs`): sand <-> rock on the guide's outline (a crisp ramp, height-blended: sand lies in
the cracks); plain rock = the Designed rock material; broken rock on level ground = the rough material in
the original's own tone levels (pale crust, dark lumps; on cells vehicles can use the dark specks are held
back); a face - where the relief climbs on a blocked cell - = cliff shading in tone units that index the
original's palette (docs/enhanced-graphics.md "Designed (faithful)": darker than its top, tiers of blocky
columns with gullies and ledge lines, the original's big light and dark, a pale rim, a dark foot), the
crag scan (material layer 7, ambientCG Rock 026) for grain.
The guide is read smoothly upsampled (`guideAt`, owner 2026-11-11: zoomed in, its texels - the original's
pixels - showed as square blocks and stair-steps, a bilinear tap's kinks cut sharp by the tone levels and
the rock outline): while a guide texel covers more than about a pixel, a Catmull-Rom bicubic (5 bilinear
taps, clamped; interpolating, so the original's single-pixel light and dark keep their strength), all reads
through a slight noise warp (< half a texel, ~3 texels across) that bends the original's pixel diagonals
into curves; minified, the plain trilinear tap. 2D bake and 3D alike; at zoom 1 the bake changes by a mean
0.9 levels (A5V1), invisible side by side.
In 3D the faces are real geometry, so the side-dependent part of the shading is left to the light.
Concrete: the original's 32 x 16 slabs, used, the same with and without a building on them. The boulders
are the rock meshes, in the original's shaded-rock colour.

**Light** (lead, 2026-11-11): with the faithful terrain the whole 3D scene - terrain, sun shadow map, models -
is lit from the south-west (238°, 48° up; `DesignedTerrain::faithfulSun3D`, `Renderer3D::sun_`,
`Terrain::setSun` for the baked visibility) like the original tiles and the 2D bake, so south and west
faces are lit and the shadows fall to the north-east. Designed and the original tiles keep the north-west
sun. (Sprite billboards keep their drawn shadows, which point south-east as in the original art.)

**Cost**: guide ~0.25 s (64 x 64) / ~1.1 s (128 x 128) at map start (`terrain_guide.cpp` is compiled
optimised in Debug builds too); one more texture (16 MB with mips for 64 x 64) and ~10 guide reads per
rock pixel (5 taps each while magnified; 3D A5V1 at 2560 x 1600 stays at the 120 Hz frame time). Without the crag texture (older asset folders: run tools/fetch_terrain_assets.py) the cliff
material stands in. A tileset that cannot be classified gets the Designed layout.

Decoration props (0.0.7, docs/decoration-props.md): where the tiles paint a wreck, bones or a ruin and an art pack has
the prop's model, the guide reads clean ground there (the atlas remap) and puts no boulder field on its cells
(`Params::propMask`); the model stands on top (`ModelRenderer::addDecor`).

State and open items (checkpoint 4, 2026-11-11): docs/enhanced-graphics.md "Designed (faithful)" - cliff polish,
the wasteland tileset's near-black faces, the boulder mark on pale blocked rock, wrecks / bones art. Nothing
3D-specific was tuned since checkpoint 3.

## Reimagined (experimental) - first milestone of ROADMAP §4R

Options → Graphics → 3D: **Reimagined look (experimental)** (also in the in-game options next to Classic view;
`settings.ini reimagined=on|off`; `--reimagined on|off`). Default off, not part of any preset; Original, Enhanced
and the plain 3D are unchanged (the 3D picture with it off matched the pre-change build to within 1/255). The
owner's references: the *Defcon Zero* trailers (tall cliffs with long cast shadows over pale ochre sand,
gravel, rubble at the foot of rock, resource fields as scattered granules, big lit smoke / dust, layered
explosions). Two parts:

**Terrain** (needs 3D terrain: Faithful; `Terrain::setReimagined`, `terrain3_fs` with `F3U::reim`):
- *Taller relief*: `Terrain::reliefHeight` - plateaus 1.6x, cliff tops up to 2.4x `kCliffHeight` (~72 px, about
  2.3 cells), the faces near-vertical. The shader's macro normal / slope use the same curve (`macroH`). Gameplay,
  picking and building foundations follow the mesh as before.
- *Lower sun*: `DesignedTerrain::reimaginedSun3D` (232°, 30° up; faithful: 238°, 48°) - the shadow map casts
  ~120 px shadows from the cliffs onto the sand and the units (terrain self-shadowing is the same shadow map).
- *Palette*: one warm low-saturation family - sand pale ochre, rock greyer with its original dark tones lifted
  (faces most), so sand and rock read apart by height, texture and shadow rather than by hue; a large-scale tone
  variation of the open ground.
- *Procedural detail* (no textures, all in the shader, faded by the pixel size): wind ripples on open sand, gravel
  (`pebbles`: domed stones on a jittered lattice with their own normals), rubble along the foot of rock (from the
  guide's blurred rock coverage; only a look - no geometry, nothing on cells vehicles use changes), rock cracks in
  patches, strata bands with ledge lines across cliff faces, cavity occlusion (ground lower than its surroundings:
  crevices, cliff feet), spice as thousands of rust granules (denser and darker where thick) with a faint glow and
  view-dependent sparkles.
- *Light*: shadows tinted towards the sky's blue (not black), drifting **dust haze** veils (2026-11-17; they
  replaced the round-1 cloud shadows - Arrakis has no clouds; "Dust haze" below), a nearer distance haze (fog starts at 1.35x the camera
  distance instead of 1.8x).
- HLSL twin in `shaders.hlsl` (same functions; SPIR-V regenerated).

**Terrain, round 2 (2026-11-16)** - the round-1 cliffs were grey stretched curtains (anything sampled by x / z
smears down a vertical face). Now:
- *Sculpted cliffs* (`Terrain::reimaginedRelief`, `terrain.cpp`): the Reimagined mesh is a 4 px grid (`sub() == 8`).
  On tall cliffs only (the guide reaches >= 0.25 within 8 px) the faithful relief is cut into rock: rounded columns
  7-17 px wide with V-shaped gullies along the outline (the face recedes up to 7 px: the height read that far
  downhill), a coarse irregular warp (4 px), sandstone ledges (the height stepped into 11-16 px strata where the
  face is steep), a talus skirt (the foot keeps 6-14 px of the unsculpted profile). Every change only LOWERS the
  faithful relief: cells vehicles use get no new relief; plateau tops and the low shore steps are untouched.
- *Adaptive index buffer* (`Terrain::buildAdaptiveIndices`): an 8 px quad stays 2 triangles unless it reaches above
  12 px and a 4 px vertex deviates > 0.15 px from its bilinear surface (the cliff faces); a coarse quad next to a
  fine one is a fan around its centre vertex that takes the fine side's middle vertex (no T-junctions, no cracks).
  H5V1: 314k triangles (round 1: 179k). Picking / `height()` read the 4 px grid: identical on fine quads, within a
  fraction of a px on coarse ones. The baked sun march (shadow map off) uses 20 steps of 12 px on this grid.
  The same index buffer also holds a *far range* (every 8 px quad as 2 triangles, `Terrain::drawRange`): the
  renderer draws it (main + shadow pass) while a world px is under 1.5 screen px at the look-at point - the 4 px
  faces would be all cost, no visible detail there (the 8 px quads still sample the sculpted heights; up to a few
  px off the picked surface on cliff faces at that zoom, under a few screen px).
- *Sandstone faces* (`terrain3_fs` `reimCliff` / `sandstone`, MSL + HLSL): every steep mesh face (n.y < 0.78) is
  shaded in WORLD space on the two vertical projections (u along the face, v = height; a single projection on most
  faces): beds ~14 px (ochre, some rust, a few pale buff; wavy), each bed's lit lip and dark undercut, vertical
  fractures through several beds, fluting (rounded 5-10 px columns, in patches), varnish streaks, a darker foot and
  scree / fallen blocks on the talus. The faithful triplanar crag taps are skipped there (`reimFace`).
  `F3U::reim[3].z` switches it.
- *Soft long shadows* (`shadowSoft`): contact hardening from compares only (no raw depth reads, so the same on
  Metal / Vulkan / D3D12): a fast path (the pixel + 4 taps 7 px away agree: open ground or a shadow's core); else
  4 taps x 3 depth thresholds (0 / 40 / 120 px above the receiver) estimate the casters' distance, the penumbra grows
  0.03 px per px of it (0.6 .. 7 px), 8 rotated Poisson taps. `reim[3].x` = world px per shadow texel (from
  `lightVP`), `reim[3].y` = the growth (0 = the plain 3 x 3 PCF).
- *Light and palette*: the Reimagined terrain is lit with less sky and more sun (ambient 0.42, diffuse 0.98, still
  normalised so sunlit level ground keeps its brightness): cast shadows ~0.5 of the lit sand. Shadows get a
  stronger sky blue (`reim[2].z` 1.6), now also on faces turned from the sun. Sand a warm golden ochre, rock a
  rust-brown, spice deeper orange-red, darker where thick, mottled clumps + grit at every zoom (it went flat at
  mid zoom). Reimagined off: unchanged (screenshots identical apart from the run-to-run building animations).

**Cliffs, round 3 (2026-11-27)** - owner: "straight, table-like walls, a dotted seam along the top edge, an abrupt foot".
Reimagined only (3D Classic is byte-identical on H5V1; plain Faithful untouched):
- *Seam*: the pale `rim` line of `terrain3_fs` is computed from the UNSCULPTED guide, so on the carved relief it floated
  off the real edge as a dotted line. It is now off where the sandstone cliffs are on (`rim * (1 - reim[0].x * reim[3].z)`,
  MSL + HLSL, SPIR-V regenerated).
- *Eroded walls* (`Terrain::reimaginedSculpt`): the lookup position is warped by ~40 px waves (+-6 px effective) and
  ~12 px ones, so the outline wanders in AND out (the old cuts only lowered); rim rounding (convex edges cut towards the
  6 px ring average), +-3 % height unevenness on steep parts, strata with jittered thickness and ragged edges. `carve`
  now fades in over 1..6 px from a cell vehicles use (was 2..10): those cells are untouched, as before.
- *Foot* (`Terrain::reimaginedScree`, impassable cells only): a 45 degree scree apron, up to 26 px high, ~20 px wide;
  `DesignedTerrain::placeStones` adds small rubble blocks on it (H5V1: 512 -> 1310 loose stones).
- H5V1 cost (Debug, 128x128): terrain 527437 -> 532504 triangles, build 1560 -> 1640 ms, CPU update+render at zoom
  0.6 / 1.6: 5.3 / 2.5 -> 6.0 / 3.2 ms (noisy: another agent was running), frame 9.5 / 8.3 -> 10.2 / 8.3 ms.

**Passable ground (2026-11-16)** - owner: an MCV "dropped into a pit" on A9V2 (a 1-cell sand tongue reaching into
a rock plateau). Root cause, in the guide (not the sculpting): its height channel was not continuous on the cells
ground units use. The tiles' sand pixels (classified by colour, connected to the open sand) lie at 0 even where they
reach into passable rock cells, while the passable plateau around them is relaxed up to the level of its tall cliffs
(g 0.5..0.9). At the save's spot: g 0.61 -> 0.14 -> 0.01 -> 0.16 -> 0.49 across 32 px, all on drive-on cells - plain
faithful 18 -> 4 -> 0 -> 5 -> 14 px (a notch the eye hardly reads), Reimagined (1.6..2.4x) 38 -> 7 -> 0 -> 8 -> 28 px:
a 30-40 px hole 16-24 px wide. Every map has them (plateau sand pockets, tongues, shore cells below raised rock).
Fix (Reimagined only; `TerrainGuide::Params::reimagined`, `DesignedTerrain::prepareGuide(.., reimagined)`,
terrain_guide.cpp `encodeReimagined`): the guide's height channel is built FOR the Reimagined curve
(`Terrain::reliefHeight(g, true)` / the shader's `macroH` read it unchanged, so the mesh, picking, unit heights and the
shader's slopes agree):
- On the cells ground units use (every cell but the guide's cliff cells; plateau outcrops count as ground) the level
  is the passable cells' bilinear level with the sand cells at 0 - also on the tiles' sand pixels there (pale sand
  inside raised rock is a sand patch on the plateau, not a hole). Sand pixels inside cliff cells meet the passable
  neighbours' level like the rock beside them.
- Target height R = the Reimagined curve of that relief; on those cells it is replaced by its lower envelope L rising
  `TerrainGuide::kReimRamp` = 0.35 px per px (~19 degrees) along passable paths (chamfer passes): plateaus keep
  their full tall height where they can ramp down to their shores gently, and two passable points differ by at most
  0.35 x the passable path between them - no walls, no holes. What that lowers fades into the cliff cells beside it
  over 24 px (taken from the nearest passable pixel), so a cliff meets the ground and rises to its full height behind.
- Cliff cells keep the full Reimagined relief (and the round-2 sculpting). Stored as the curve's inverse (8 bits).
Measured with `terrain_scan` (tests/terrain_scan.cpp, all 85 campaign + skirmish maps, 4 px samples on drive-on cells;
slope = rise per px between neighbouring passable samples, pit = how far a sample lies below the highest point within
32 px in every one of 8 directions, cell pit = a cell centre below all its drive-on neighbours' centres):

| relief | max slope | samples > 1 (walls) | max pit | pit samples > 8 px | max cell pit | cells > 8 px |
|---|---|---|---|---|---|---|
| plain faithful (unchanged) | 3.74 | 27367 | 21.0 | 553 | 23.0 | 137 |
| Reimagined before | 17.18 | 133155 | 57.0 | 2754 | 51.9 | 214 |
| Reimagined after | 0.49 | 0 | 12.9 | 3635 | 11.2 | 288 |

The remaining "pits" are gentle bowls, no holes: a shore cell at the sand's level with the taller plateau ramping up
around it at 0.35 (at most ~0.35 x 32 px; more of them than in the plain relief, whose plateaus are lower). A
smaller kReimRamp makes them shallower (0.25: ~8 px) at the cost of lower plateaus near their shores. The guide takes
~0.6 s longer on a 128 x 128 map (Debug).
Plain faithful and Reimagined off are unchanged (the guide is built exactly as before).

**Ground clutter (2026-11-16)** - the biggest remaining gap to the *Defcon Zero* references (their ground is full of
small 3D stones, scrub and debris, each casting a little shadow). Reimagined only (`clutterOn_` in `Renderer3D::render`:
designed + faithful terrain with `Terrain::reimagined()`); Options → Graphics → 3D: **Ground detail** Off / Sparse /
Dense (settings.ini `groundDetail=off|sparse|dense`, `--ground-detail`; default Dense; Sparse = half the pieces). Code:
`render3d/ground_clutter.*` (`GroundClutter`), shaders `clutter_vs` / `clutter_fs` (`render3d/clutter_msl.hpp` + HLSL
twin in `shaders.hlsl`, SPIR-V regenerated).
- *Assets*: the ground clutter pack `artpacks/ground-clutter/clutter/` (gitignored; `clutter.ini` manifest, 30 piece
  types x 2 LODs as glb, 11 texture layers 512 px) made by `tools/models/clutter_kit.py` (Blender, CPU, deterministic)
  from Poly Haven CC0 scans fetched by `tools/models/clutter_fetch.py` (Namaqualand Stones 01 / Rocks 01 / Boulders 01,
  Rock 07, Rock 09, Stone 01, Dead Quiver Branch 01 / 02, Dry Branches Medium 01 - URLs in the pack's LICENSES.md)
  plus procedural pieces (dry shrubs with dead foliage clumps, straw tufts, a torn metal sheet, the rib cage of a
  long-dead machine) and two procedural textures (bark / dry foliage, rust with sun-bleached paint). Scans decimated
  (LOD 0 / LOD 1 triangles: pebble 80 / 16, slab 100 / 24, gravel patch ~370 / 70, boulder 500 / 64, rubble pile ~700 /
  110, shrub 700 / 130, dead wood ~400 / 70, scrap 136-400 / 50-90), normalised (1 unit = the piece's width, ground at y = 0), albedo = diffuse x the
  scan's AO. Without the pack nothing is drawn (logged once).
- *Placement* (`GroundClutter::place`, once per map / terrain build, ~2 ms): hashes of the cell coordinates (same every
  load), the cell flags and the terrain mesh's heights. **Cells no unit uses** (neither drive-on nor walk-on): along
  every side that meets ground units use, 3 slots of boulders / talus rubble / a dry shrub leaning against the foot of
  the face, inside the cell; then 6 candidates per cell weighted by "foot" (relief rising behind the point within
  18-36 px, gentle slope) and "ledge" (flat, little above it): boulders, rubble, shrubs, dead wood, rarely scrap (~1 %);
  nothing on near-vertical faces (slope > 1.3). A big piece is placed only where every cell its circle touches is
  unused by units and not excluded (shrunk twice to fit, else it becomes gravel / a pebble). **Cells units use**:
  only pebbles, gravel patches, flat slabs and tufts, squashed to stay under `kPassableMaxHeight` = 3 px - dense next
  to rock that units cannot use (distance 1-2 cells), slabs and pebbles on plateau rock, sparse pebbles / tufts on open
  sand, fewer on dunes. Every piece is sunk so no part of its base floats (the base plane, sheared by the class's
  share of the ground slope, under the ground at 8 footprint points; at most 3/4 of its height). The load logs the
  count per class and the check "tallest piece over cells units use" (H5V1: under 3 px).
- *Never on* buildings, walls, concrete, building footprints (`Terrain::foundationAt`) or spice: excluded at placement
  and re-checked every frame (`hidden_`, the piece's centre + 4 points of its circle) - a building placed later or
  spice that grows hides the clutter under it. Foundations re-level the ground: the pieces follow
  (`refreshHeights`). Shrouded like the terrain (the edge fade, the haze).
  Not pickable: picking reads the terrain mesh only; the simulation never sees it.
- *Drawing*: welded indexed meshes, one instanced draw per piece type per pass; instances sorted into 8 x 8-cell
  chunks, frustum-culled per chunk (box with the chunk's height range) for the camera and the sun's view, uploaded per
  frame (64 bytes each). LOD 1 below 2 screen px per world px; below 0.9 no pebbles / tufts, below 0.75 no gravel /
  slabs; below 1.6 the small flat pieces cast no shadow. The pieces cast into the sun shadow map (`clutter_vs` +
  `depth_fs`, always LOD 1: the depth bias covers the difference).
  `clutter_fs`: rock layers recoloured by luminance to the map's Reimagined rock (from the colour lock,
  `DesignedTerrain::materialColour`) a little darker (desert varnish), some of the scan's hue, sand dust on the top
  faces; wood a bleached grey-brown; plants and rust as authored; lit like the rocks with the Reimagined light (sky
  0.42, sun 0.98), contact darkening at the base, the sky's blue in shadow; two-sided (blades, sheets).
  `D2K_CLUTTER_STATS=1` logs the zoom, LOD and drawn / casting counts; `D2K_CLUTTER_PACK=<dir>` picks another pack
  folder (a missing one = no clutter: the A/B switch used for the numbers below).
- *Cost* (M4 Pro, Release, 2560x1440, Quality High = MSAA 4x + HDR, 3D resolution 100 %, vsync off; other agents'
  GPU jobs ran on the machine, so the cost is measured inside one run: `D2K_GPU_TIMING=1 D2K_CLUTTER_AB=1` switches
  the clutter on / off in alternate 30-frame blocks and logs the 3D GPU pass per state, 2280 frames): H5V1 zoom 1
  (normal, cliff-heavy; 3763 pieces drawn, 215k triangles + 204k in the shadow pass) +0.66 ms; A1V1 base zoom 2
  +0.21 ms; H5V1 zoom 0.6 (zoomed out) +0.79 ms; `D2K_VFX_DEMO=bigfight` zoom 2.5 +0.62 ms. Whole frames against
  dev (same scenes, back to back, noisy): H5V1 zoom 1 16.0 -> 15.7 ms, zoom 0.6 14.1 -> 14.9 ms, big fight 24.0 ->
  23.9 ms. The first version (1200 / 300-triangle boulders, triangle soup, the shadow pass at the scene's LOD) cost
  1.1-1.4 ms: the cost is the many small triangles, not the pixels (no shadow sampling: -0.1 ms; half the pieces:
  -0.3 ms), hence the welded indexed meshes, lighter LODs, LOD 1 in the shadow pass and no gravel / slabs below 0.75.
  Placement ~2 ms per map, the per-frame cull + upload well under 1 ms CPU.
- Evidence: d2k-compare/ground-clutter/README.md. (private review notes)

**Cinematic particles** (needs Modern effects; `render3d/cinematic_fx.*`, shaders `fx_vs` / `fx_fs` in
`cinematic_msl.hpp` + `shaders.hlsl`): a render-only GPU-instanced particle system on top of the Modern effects
(second round 2026-11-15: everything procedural, weapons, lights). Inputs: `render::Effects::recordEvents` (set by
the session while the option is on) makes the effects log this frame's events - explosions (by size), impacts,
vehicle and building deaths, and for weapons `Muzzle` (a shot leaves the barrel: point + aim), `Tracer` (a
machine-gun round, start -> end) and `Projectile` (a shell / rocket in flight this frame, keyed per bullet;
`FxEvent::weapon` = `Effects::WeaponClass`); `Effects::smokeSources` lists burning buildings' fire points.
- *Look, all procedural* from one tileable 3D noise texture (64^3 RGBA8: Perlin-Worley value + its gradient, 1 MB,
  built on a worker thread in ~0.5 s; particles appear once it is ready). Puffs are a sphere eroded by animated
  noise (the edge eats in as they age), with a normal from the sphere + the noise gradient, lit by the sun (wrapped,
  self-shadowed by the density towards the sun, weaker where the cloud is thin so rims stay light), the sky (darker
  underside), light let through thin parts, and fires nearby from below; they fade softly into the ground.
- *Explosions*: a white-hot flash, a hot core plus fireball puffs with a temperature ramp in HDR (white-yellow ->
  orange -> dark red -> soot; the dense middle stays hot longest, the hot part breaks up and shrinks as it cools),
  sparks streaking with gravity (a third land as glowing embers), lit debris chunks (big blasts: some trail smoke),
  a shock dust ring rolling out on the ground, a scorch mark (burnt, ragged, embers while fresh; fades over ~30 s),
  a smoke column. Each fireball adds a short point light to the 3D light grid (`CinematicFx::lights`, candidates
  `src == 2` in `Renderer3D::buildPointLights`; radius 34-60 px by size, 90-140 px for a building).
- *No double blasts*: the Modern effects tag the sprites of a weapon blast (`Effects::kFxBlast`, inherited by its
  trail / landing puffs) and their fireball lights (`Effects::Light::blast`); while the cinematic particles run the
  3D renderer skips both (they draw and light the blast themselves). 2D never looks at the tags.
- *Building death*: several blasts over ~1.3 s around the footprint after the first big one, a long burning column.
- *Weapons*: HDR muzzle stars pointing along the shot, machine-gun tracers, glowing shell streaks, rocket smoke
  trails with a motor glow. In Reimagined 3D a single cannon flash on a vehicle model follows the
  model's animated attachment for 67 ms, including the displayed turn, bounce and recoil. The effect starts
  at the centre of its quad and tapers along the projected model axis. The projectile and smoke leave from
  the initial position.
- Reimagined 3D can also follow a directed flash on the Siege Tank and alternate between two on
  the Missile Tank. The oriented glTF nodes `fx_flash_N` share the positions of `fx_muzzle_N`.
  Their local +Y gives the direction in glTF coordinates. Each event remembers its own slot while
  the pose changes. With two valid markers, the existing moving streak and smoke are visible on
  their own. An extra HDR glow over the same spot used to cover both housings. Other packs and
  sprite fallbacks keep the earlier effect. The projectile, its timing and the game's shot log
  are unchanged.
- *Smoke*: burning wrecks and ruins send up bigger, longer columns; impacts throw dust on sand and sparks on armour;
  ground vehicles leave dust trails (thin on rock, none on concrete). Drop-in landings (building placement) feed the
  dust ring; with Reimagined on, the Modern effects' own landing dust is switched off (`Effects::setDropInDust`).
- *Drawing*: one draw call; camera-facing quads from `vertex_id` (no vertex buffer; one instance buffer of 128 bytes
  per particle), sparks stretched along their on-screen velocity, ground marks lying on the terrain (corner heights
  per instance); sorted back to front (ground marks first), premultiplied alpha (light-only kinds write alpha 0 =
  additive). Budget 7000 particles (spawns thin out as it fills, the nearest-to-dying is replaced); its own xorshift
  RNG; time stops when the game ticks stop.

**Models (2026-11-16, first Reimagined models)**: with Reimagined on, the Reimagined model pack
(`artpacks/models-reimagined`) overlays the 3D models: so far the Atreides combat tank, construction yard, refinery
and wind trap, with PBR maps (ORM + normal map: rounded edges, panel lines, rivets, wear; the house colour as a
mask) drawn by `model_pbr_fs`, and simplified versions for small views. docs/3d-models.md "Reimagined models".

**Third round (2026-11-16, "effects v3")** - scale, smoke, cost, ground:
- *Scale per explosion*: everything of a blast is sized from one fireball radius `CinematicFx::fireballRadius(k)` =
  24 px x k^0.78 (k = `FxEvent::scale`, now clamped 0.3..8 instead of 0.6..4): ~13 px for the small bursts of a
  building's death chain, 24 for a tank shell / rocket (a fireball ~50 px across - a tank is ~32), ~42 for a vehicle
  death or a howitzer shell, ~52 for a building, ~85 for the Devastator, ~112 for the Death Hand. Fewer, bigger
  puffs than round 2 (a tank-shell blast: ~23 puffs instead of ~33); the hot phase lasts longer (0.8-1.2 s) and
  cools to black soot. Building deaths: the follow-up blasts are bigger with it; the glow 130-220 px.
- *Smoke*: puffs carry a soot amount (`Part::soot`, instance aux.w): column smoke and cooled fireballs are dense
  dark brown-black (albedo 0.13 -> 0.4 as it thins), darkest at the base (shader: x0.6 near the ground -> x1 at
  ~80 px up), stronger contrast (a steeper sun term, darker underside, less light through thin parts), firelight
  caught in the base. Columns linger 9-16 s and lean further downwind the higher they rise (wind 14 px/s,
  x0.35 at the ground .. x2.4 high up). Burning wrecks / ruins (`addBurner`: one column per spot - a wreck hit
  again is stoked, not doubled) add a low flickering fire light (lights the ground and the base of the column).
- *Ground*: scorch marks are craters now - a burnt bowl with an ejecta rim in the ground's dust colour (carried in
  the instance velocity), shaded from a radial normal - 2.3-2.8 R across, ~1 minute, embers while fresh; a new mark
  near a fresh one renews / widens it instead of stacking (`scorchMark`). The shock dust ring is for big hits only
  (k >= 1.4), 5 R wide.
- *Half-resolution pass*: puffs and big glows (90+ % of the particle pixels) are drawn at half resolution in their
  own pass after the scene pass: a half-size depth target is filled with the scene's terrain (`terrainDepthPipe_`),
  rocks and models (their depth-only shadow pipelines from the camera; models only round the smoke: `ModelFrame::
  depthCull`, the half set's bounds + 96 px), the puffs are drawn on a half-size RGBA16F target (depth tested), then
  `fxc_vs` / `fxc_fs` blend it (premultiplied, bilinear) over the resolved scene before bloom / tone map. Ground
  marks, sparks, debris, tracers and muzzle stars stay in the MSAA scene pass (sharp, under the units).
  `D2K_FX_HALF=0` draws everything in the scene pass (the comparison); `D2K_FX_STATS=1` logs particles and covered
  pixels per set. Without the depth pipeline / targets it falls back to the scene pass.
- `D2K_VFX_DEMO=tankfight` (sim_test.cpp, with `--vfx-demo --at 40 40` on H5V1): two tank groups 7 tiles apart
  fighting, a wind trap destroyed at tick 200 - the scale / video check.

**Artillery hits and the smoke flicker (2026-11-16)**:
- *Artillery* (`FxEvent::Artillery`, `CinematicFx::artillery`; the Modern effects' `Effects::spawnArtillery` for
  Enhanced 2D and the plain 3D): EX_155MMGUN (the siege tank's howitzer; the grenadier's grenade at 0.6 size -
  a hit where a grenade in flight comes down, `Effects::grenadeTargets_`; the crate trap) is no longer a fireball
  (it was ExClass::Big 0.85). On the ground: a white flash for a few frames + a 0.2 s light, a fountain of sand
  and earth thrown up steeply (puffs 90..260 px/s up with drag and gravity: the column tops out ~30-110 px, the
  low puffs spread wide), a grit spray and clods of earth falling back, rolling ground dust, a shock ring
  (4.5 R), a brown-grey dust / smoke cloud drifting with the wind for 4-6 s and the crater (a 0.35 s glow, no
  embers: `scorchMark(..., embers)`). On armour: the flash, sparks and a small burst of dark smoke. Its Modern
  sprites are tagged `kFxBlast` (the cinematic version replaces them). Rockets, deaths and bombs keep their
  fireballs; tank shells (EX_TANKGUN) stay heavy impacts (`ExClass::Shell`). `D2K_VFX_DEMO=artillery`
  (sim_test.cpp): howitzer / tank-shell / rocket rows, two grenadiers, a howitzer shell onto a parked tank.
- *Smoke flicker* - root cause: the draw order of overlapping puffs changed from frame to frame. (1) The
  cinematic sort key was one float, depth + 1e9 / -1e8 per set: at 1e8 a float's step is 8 px (128 px at 1e9),
  so puffs within 8 px of depth tied, and `std::sort` (unstable) over a list reshuffled every frame by
  swap-removal put tied puffs in a different order each frame - a pale dust puff over / under a dark column,
  alternating. Now `CinematicFx::Order` = {set, depth, spawn id} with the spawn id as the tie-break (stable).
  (2) The Modern effects (Enhanced 2D and plain 3D) draw their particle list as it is (3D breaks depth ties by
  it): dead particles were swap-removed (the newest puff jumped under older ones) and a spawn at the 9000 budget
  replaced a random live particle; now the list is compacted in order and a spawn at the budget is dropped.
  Measured on fixed-step recordings (60 fps, 1920x1080), mean |L(t+1) - 2 L(t) + L(t-1)| over the smoke region:
  Reimagined tank fight 1.89 -> 0.81 (pixels over 12/255: 3.1 % -> 1.1 %), bombardment 1.78 -> 0.93
  (2.9 % -> 1.2 %), plain 3D tank fight 0.32 -> 0.28; the rest is real motion (muzzle flashes, explosions). The
  particle budgets were never reached in these scenes (~1000 cinematic particles of 7000), and the
  half-resolution pass was not involved. Cost unchanged (frame time pinned at the 120 Hz display in both builds;
  3D GPU pass tank fight 4.48 -> 4.50 ms, bombardment 2.41 -> 2.55 ms, within the run-to-run noise).
  Evidence: d2k-compare/artillery-and-smoke-flicker/README.md. (private review notes)

**Effects intensity (2026-11-16)** - "with a lot of tanks it's just smoke and explosions": the cinematic particles
follow Options → Graphics → Effects intensity (docs/enhanced-graphics.md "Effects intensity"; `render/fx_budget.hpp`).
`CinematicFx::update` copies the Modern effects' busy level; `add()` budgets every event particle (`budgetSpawn`):
puffs capped in time (Balanced 3 s calm .. 1.2 s busy - a blast's own 9-16 s column now clears within ~3 s; the
look before the cap is unchanged), smaller / thinner / fewer / sandier as the view gets busy, sparks and debris
thinned; lasting columns (`addBurner`, building fire points; `lasting_`) merge within 48 px, at most a few per
screen (the oldest die down over 4 s), rate / life x(1 - 0.35 busy). `seeThrough()` fades puffs in front of units
(`unitPins()`, filled by `Renderer3D` from the world before `prepare`; the player's selected units / buildings
more), applied with the cap fade to the instance alpha (no shader change). Cinematic = no budget (light
see-through only). Bigfight (32 tanks a side, `D2K_VFX_DEMO=bigfight`, zoom 2.5), share of the view changed > 48/255
by the effects / unit pixels kept within 40/255: Cinematic 16.8 % / 70.0 %, Balanced 6.8 % / 86.5 %, Clean
5.1 % / 88.9 %; bombardment 24.8 / 10.1 / 6.6 % covered. Evidence: d2k-compare/effects-readability/README.md. (private review notes)

**Lit smoke (2026-11-18)** - "the smoke still reads as dark, unlit, round balls" (docs/reimagined-audit.md gap 5):
- *The unlit part was not ours.* Half of the dark smoke in a Reimagined scene came from the Modern effects' own
  sprites (drawn as plain billboards by `Renderer3D::addEffects`, no lighting): the columns of burning buildings
  (render/effects_fire.cpp), the damage smoke of vehicles and buildings (EX_SMOKE3, `Effects::spawnDamageSmoke`), the
  smoke of small fires and of a dead building's ruin (render/effects.cpp). With `recordEvents_` (Reimagined) these
  sprites are now tagged `kFxBlast` (the renderer skips them while the cinematic particles run) and the cinematic
  particles draw that smoke: building fire points and ruins as before (`smokeSources`, burners; the fire points'
  rate x1.45, they carry the whole column now), damage smoke and small fires from a new event `FxEvent::Smoke`
  (one puff per original smoke event; `armour` = a building's smoke point). Tags and events only: the Modern
  effects' RNG stream and every other presentation are untouched.
- *One plume lighting for every puff* (`fx_fs`, the ground dust's sun-lit mode generalised; `soot` = how much light
  the puff swallows): wrapped sun diffuse on a normal from the puff's shape + the noise gradient, self-shadowed by
  the density towards the sun (one extra noise sample, as before; soot shadows itself more), sky light from above
  (cooler), the sunlit ground's warm bounce on the underside, firelight from below (the effect lights, as before:
  at dusk and at night that is most of what the smoke shows); thin edges scatter the sun - a little on the sun side,
  a bright rim when the sun stands behind the smoke (`pow(-dot(sun, toEye), 3)`); soot stands in its own shade at
  its base (the first 80 px) and in its dense core. No term is ever 0 in daylight: the darkest fresh soot comes out
  a dark brown, not black.
- *Shape*: the outline is no longer the quad's disc - the noise's value and gradient push the puff's own
  coordinates about before the sphere falloff (`qw`; more as the puff ages), then the erosion eats in; the noise
  amplitude grows with age (wisps), and the noise scale differs per puff (x0.86..1.16 from the seed) so no two puffs
  carry the same grain. Same three noise samples per pixel as before.
- *Colour by kind and age* (`CinematicFx::sootColour`, `smokePuff(..., Smoke kind)`; albedo before the lighting):
  fresh soot (fireballs, burners, falling flyers) (0.18, 0.14, 0.105) -> warm grey (0.54, 0.5, 0.45), three quarters
  of the way by half its life (`1 - (1 - t)^2`); a burning building's column dense brown-grey (0.27, 0.205, 0.15) ->
  (0.5, 0.45, 0.39), alpha 0.7; a hulk's column lighter and thinner (darkness 0.45, alpha 0.5); damage smoke a thin
  grey wisp (darkness 0.25-0.65 with the damage, alpha 0.34, 1.6-2.4 s). Smoke born at the ground takes up the
  ground's dust (`mixGround`: `dustTint` there x0.8, a share of 0.25-0.3 fading out by 60 px up): a column's foot is
  brown dust, its top smoke. The dust of blasts, impacts, artillery and crashes is `dustTint` of the ground it hits
  (spice orange, sand, rock grit) instead of the fixed sand / rock pair.
- *Not changed*: motion (buoyant rise with drag, growth easing out over the life, the wind lean - calm at the ground,
  x2.4 high up), the Effects intensity budget (caps, thinning, see-through over units; damage smoke follows the
  column rate), the half-resolution pass, fireball heat ramp, sparks, debris, ground marks.
- Checks: `D2K_VFX_DEMO=fire|tankfight|tankhit|wrecks|crash|bigfight` with `--effects-intensity cinematic|balanced`
  and `--time-of-day dusk|night`.
- Cost (this Mac, Debug build, 1280 x 800, 3D resolution 100 %, vsync off, `D2K_GPU_TIMING=1`, the old and the new
  binary run alternately; other jobs were running, +-0.4 ms from run to run): `D2K_VFX_DEMO=fire` (8 burning
  buildings) 3D GPU pass 4.3-5.0 ms -> 3.8-5.0 ms, frame 8.6-8.8 -> 8.6-8.9 ms; `bigfight` zoom 2.5 3D GPU pass
  7.4-8.4 -> 7.8-8.3 ms, frame 15.5-17.5 -> 15.6-17.5 ms. The shader samples the noise three times a pixel as before;
  the smoke the sprites drew is now half-resolution puffs (fire: 1.6 -> 2.3 Mpx of half-resolution quads).
- Other presentations: Original, Enhanced and 3D without Reimagined render the same frames as before (the map area
  bit for bit; the fire demo's "RADAR OFFLINE" panel differs from run to run with one binary).

**Cost** (M4 Pro, Debug build, 2560x1440, MSAA 4x, HDR, vsync off, `D2K_GPU_TIMING=1`), first milestone: A1V1 base
3D GPU pass 3.49 → 4.55 ms; H5V1 `--vfx-demo` bombardment 6.34 → 9.06 ms. Second round, H5V1 `--vfx-demo` at zoom
2: 3D GPU pass ~10-11 ms → ~11-12 ms, frame 14.3 → 15.6-16.0 ms avg (~63 fps; p95 18.5 ms); `--battle` 14.9 ms avg
(67 fps). Reimagined off: 10.2 ms. The SPIR-V (Vulkan) build renders the same picture through MoltenVK.
Third round (Release build, 2560x1440, 3D resolution fixed 100 %, rest as above; round 2 and round 3 run alternately,
`--smoke --frames 1800`): H5V1 `--vfx-demo` bombardment at zoom 2: frame 10.36 → 9.47 ms avg (97 → 106 fps), p95
12.4 → 10.6 ms (81 → 94 fps); `D2K_VFX_DEMO=tankfight` at zoom 2.5: 9.14 → 8.70 ms (109 → 115 fps), p95 11.6 → 9.9 ms;
3D GPU pass (bombardment) ~11.2 → ~10.0 ms. The half-resolution pass alone (`D2K_FX_HALF=0` vs on) saves ~1 ms; its
depth of only the models round the smoke is within the noise (all models on screen cost ~0.8 ms). Plain Modern effects without the
particles: 8.4 ms GPU. (Measure with `--resolution3d 100`: Auto lowers the 3D resolution of GPU-bound runs.)

Open (next steps): real cliff meshes (overhangs and free-standing columns need more than a heightfield; the
sandstone is still a pattern on a smooth sculpted sheet up close),
volumetric lighting of the smoke from the shadow map, smoke casting shadows,
crater geometry (the craters are shaded decals), more clutter variety (scrub variants, debris by map theme), wind per map, a dedicated colour grade per
map; smoke is lit per puff (no light marching through the column: a puff does not shade the one behind it), a
column seen close is still a string of overlapping billows (no flipbook / volume), a depth-aware upsample of
the half-resolution pass (bilinear now: a 1-px soft halo where smoke meets a model's silhouette).
Comparison shots and an honest assessment: d2k-compare/reimagined-v1/README.md (private review notes) (first milestone),
d2k-compare/reimagined-effects-v2/README.md (private review notes) (effects, second round),
d2k-compare/reimagined-effects-v3/README.md (private review notes) (effects, third round),
d2k-compare/reimagined-terrain-v2/README.md (private review notes) (terrain, second round).

## Sun shadows (shadow map)

Options → **Sun shadows** (3D only, same row as Factory rally points; `settings.ini shadows3d=on|off`;
`--shadows3d on|off`; default on). Works with both terrains. Off = the baked soft heightfield shadows of stage 1.

- **Light**: the existing sun (`Terrain::sunDirection`, NW, 40°). One 4096² depth texture (D32F, else D16),
  orthographic along the sun, **fitted every frame to the visible ground** (`Renderer3D::fitLight`: the view
  corners' rays hit y = 0 and y = highest terrain + 64; depth range = the whole map box, so every caster between
  the sun and a visible point is inside — in an orthographic light view a caster and its shadow share the light
  x / y). Extents rounded up to 64 px and the origin snapped to whole texels (no edge crawl while panning). Zoomed
  in it is a few texels per world px, at the widest zoom on a 128×128 map about one.
- **Depth pass** (own render pass before the scene, no colour target, slope-scaled depth bias, no culling):
  terrain (both styles, `terrain_vs` + `depth_fs`), the designed terrain's rock instances (`rock_vs`), 3D models
  (PS1 / glTF; `ModelHook::drawShadowDepth`, opaque ones only). Sprite billboards do not cast: they keep their
  original drawn shadows (the art's shadow masks as decals).
- **Receivers**: `terrain_fs`, `terrain2_fs`, `rock_fs`, `model_fs`, `sprite_fs` — 3×3 PCF of hardware 2×2
  compares (comparison sampler, `sample_compare` / `SampleCmpLevelZero`; the HLSL is a macro, `SHADOW_PCF`), 1 world
  px of extra bias. The sun's diffuse term keeps 12 % in full shadow (`kShadowKeep`; ambient untouched). Models:
  the PS1 shadow polygons / projected glTF shadows are skipped while the shadow map is on. Billboards (units,
  infantry, buildings, effects in alpha mode) take the shadow of their ground point (+3 px) for the whole card:
  units darken in a cliff's shade; decals per corner.
- **Cost**: one extra depth pass (terrain mesh + ~1-5k rock instances + models). M4 Pro, 4PLAY10 128×128
  skirmish, `--battle`, zoom 0.45, tilt 50°, 600 frames: CPU update+render avg 1.97 ms on / 2.15 ms off (noise),
  frame p50 9.05 ms in every configuration (tiles / designed, shadows on / off) — vsync-bound. 64 MB of GPU memory
  for the shadow texture.

## Sun glare (Modern lighting, low sun)
`Renderer3D::drawSunGlare` (owner 2026-11-13): when the camera looks towards a low sun, a subtle lens glare over
the finished picture (after the tone map / bloom, SDL_Renderer, additive; no shader). The sun never stands in the
view (the camera looks >= 24° below the horizon, the sun >= 20° above), so it is the light from just outside the
frame: a wide faint wash + a warmer core at the screen edge towards the sun (the sun's direction in the camera's
right / up), and five faint ghosts (rings, slightly tinted) on the axis from that edge point through the centre.
Strength = facing^1.6 (the view's horizontal direction against the sun's azimuth) x tilt (smoothstep 14°..60°)
x low sun (smoothstep of `elK` 0.9 → 0.66: dawn / dusk 1, Day and Night 0) x (0.75 + 0.25 bloom / 0.5) x 1.15
with HDR; the colour is the sun's. No option: part of Lighting: Modern; Classic, Day and Night draw nothing.

## Objects: models only, no original sprites (2026-11-13)

Owner: "we should not allow original sprites to go to 3D mode, because they don't work well". So:

- Every unit / building is drawn from 3D models: the OpenD2K 3D art pack's glTF models (`Settings::models3d`
  New, the default and the 3D preset's) or the PS1 disc's (PS1; real 3D models, no infantry). The old choice
  "Sprites" is gone; settings.ini `models3d=sprites` reads as `new` (docs/3d-models.md).
- **The 3D art pack** = an `artpacks/<name>/` folder with `pack.ini`, `models/` and `DATA/`
  (`render::ArtPack::threeDPack(Settings::modelPack)`: the chosen `modelPack` when it is such a pack, else the
  first by name). In 3D the objects' 2D art is that pack whatever the "Art" row says (`Session::syncVisuals`;
  the 3D tiles still follow the "Art" row). A type without a model is a billboard of the pack's **redesigned
  frame**; a frame the pack lacks is not drawn (`Renderer3D::objectSprite`; `D2K_3D_ORIGINAL_FALLBACK=1`
  draws the original for debugging). **Exception - PS1 models** (2026-11-25, docs/3d-models.md): the types the
  disc lacks are billboards of the ORIGINAL sprites (the player's data), and the camera keeps its default yaw.
  **Exception - community campaigns' own art** (docs/community-campaigns.md
  §8): a frame a mission's mods folder changed, or a type whose template / art it changed, has no model or
  redesign; it is a billboard of the campaign's own sprite (log: `billboard of the campaign's own sprite`).
  Each such type logs a `3D fallback` line with its name, reason and frame.
  After loading the models the session logs
  `3D coverage: N unit / building types without a model, M of them without a redesigned frame`
  (`D2K_3D_COVERAGE=1`: one line per type).
- **No 3D art pack installed** (`Settings::modelPackInstalled()` false, e.g. a public build without the redesign
  pack): Options → Graphics shows the 3D tab with the note "needs the OpenD2K 3D art pack" (`Settings::kNeeds3dPackNote`,
  translated) instead of applying the preset, the Custom page's mode choice offers only Original / Enhanced (the
  "Mode" and "3D" headers carry the note), and a saved or
  `--graphics 3d` choice runs as Enhanced with the log line `Graphics: 3D needs the OpenD2K 3D art pack ... using
  Enhanced`. The built-in `assets/models` pack (13 procedural models, no frames) does not count; it can still be
  picked with `modelPack=new` while a full 3D art pack supplies the billboards.
- With `opend2k-redesign`, every standard unit and building type has a model. **FR NON STEALTH**
  shares the Fremen model when its own type and group both lack a model (2026-12-12).
  Concrete never becomes an object. With PS1 models: the infantry (light infantry,
  trooper, engineer, thumper, Sardaukar, Fremen x 2, saboteur, grenadier, MP Sardaukar), the Fremen barracks and the
  three walls are billboards (walls: flat decals) of the original sprites (since 2026-11-25; before: redesigned
  frames).
- Not objects, still from the original art in 3D: **crates** (ground decals; Modern effects draw the spice bloom
  mound), the **craters** (terrain damage decals), the repair wrench icon, and with **Classic effects** the
  explosions and projectiles (14 explosion and 10 projectile types in the weapons gallery; Modern effects - the 3D
  preset - replace them all). A travelling worm appears as moving sand. A swallow can show the
  [Epic sandworm](#epic-sandworm). Tab still shows the 2D 1998 battlefield.

## Objects

`Renderer3D::collect` mirrors `MapRenderer::draw` (same frames, same rules, citing the same
original functions):

- **Billboards** (screen-aligned quads): units (body + turret; with Modern effects the eased
  facing picks the frame and the residual angle turns the quad, as the 2D `blitUnit`), infantry,
  flyers / carried units / delivery cargo at their height, bullets at their height, explosions
  (Normal / Half / Additive / Subtract / Brighten / Red- and Green-tint as add + subtract passes
  with channel masks), the repair wrench, and **buildings**: upright, standing on the footprint
  edge nearest the camera with their columns centred on the footprint (at yaw 0 exactly the 2D
  placement relative to the south edge), sorted by the footprint centre. Billboards are sorted
  back to front and write no depth.
- **Billboard depth** (the "fragmented sprites" bug): a whole quad takes ONE depth. Stage 1 used
  the depth of the anchor (the unit's ground point), but the part of the image below the anchor
  covers ground *in front of* the object, which is nearer to the eye — so the terrain hid the
  lower half of every vehicle / infantry / the front of buildings (the image looked cut into
  pieces and the shadow detached). Now `pushBillboard` pulls the quad towards the eye until its
  lower edge is in front of the ground it covers: three eye rays through the bottom corners are
  intersected with the heightfield (`terrainDepthThrough`, a short march + bisection around the
  corner height), at least the flat-ground amount `below * tan(tilt)`, at most 24 px more (so
  real hills / plateaus in front still hide what is behind them). The vertex shader is unchanged
  (the anchor is moved along the eye ray to that depth).
- **Walls and concrete** lie flat on the ground as decals (thin; as standing cards they read as
  panels). Everything else stays an upright card (tried decals with a lean: foreshortened
  buildings and units drawn over buildings standing behind them read worse).
- **Facing relative to the camera**: the frame for unit/turret/building-turret facing
  `(facing - yaw/11.25°) & 31`, i.e. what the camera sees; the ground shadow keeps the world
  facing (only relevant once models unlock the yaw).
- **Decals** (ground-aligned, draped on the terrain or flat at a footprint's height, drawn first in
  2D order): craters, tread marks, building base slabs, the sandworm sand spray, crates, sprite
  shadow masks (multiply, like the 2D shadow blit), flyer / projectile silhouettes, selection rings
  (own green, others red), selected buildings' footprint frames, effect light glows.
- **Overlays** (SDL_Renderer, after the composite): health bars / harvester load at the projected
  positions (Settings::healthBars rules as Enhanced), placement footprint cells lying on the
  terrain, the cheat spawn / reinforcement preview, the factory rally flag + line (projected),
  the Modern vignette / grade (`Effects::drawPost`).

Batches: consecutive quads with the same texture and blend pipeline are one draw call.

### Flyers (flight ground, 2026-11-17)

**2026-11-18:** cruising flyers keep **one map-wide height** (`flightCeiling`: the 98th percentile of the
terrain heights, cached per terrain) instead of riding up and down over every hill; the glide slope below only
matters over rarer, higher spikes, and landing / lift-off still blend to the plain ground. Their **facing eases**
(tau 90 ms, the short way round; `ModelRenderer::easeInfantryYaw`, flyer entries) instead of snapping one of 32
slots per tick; a carryall and its cargo turn together.

The sim flies carryalls, ornithopters, frigates (and the Death Hand) at the original's 2D altitude
(`posZ` low byte: 60 px cruising, 10 px when it lands on / lifts off a drop or pickup cell; a
carried unit hangs 10 px under its carryall). Measured from the terrain under the flyer's centre, a big
model (a carryall with a harvester under it) sank into a cliff next to it (Reimagined cliffs reach
~72 px, higher than the flight path) and jumped by a cliff's height at every cliff edge. Render-only
fix (`render3d/flight.hpp`, the sim is untouched): the altitude is measured from a **flight ground** -
the highest terrain over a world-fixed 16 px lattice around the flyer, where a sample farther than
36 px (a carryall + cargo's half size and a margin) counts 0.8 px lower per px (a glide slope: the
flyer climbs ahead of a cliff and comes down after it). Fixed lattice + the glide term + samples that
only enter beyond 36 + 100 / 0.8 px (where they cannot yet be the maximum) make it continuous as the
flyer moves: no pops. Between 50 px and 10 px of altitude it blends (smoothstep) to the plain ground
under the centre, so a delivery still touches down exactly on its cell. The same height
(`flyerGround` / `flyerLift`, a carried unit uses its carryall's altitude) is used by the model
(`ModelRenderer::unitPlacement`: body, delivery cargo, picking `rayUnit`, `unitAnchors` for muzzle
flashes), the sprite billboards (`Renderer3D::addFlyers`: body + cargo), the screen-radius picking
and the health bars; the projected shadow and the sprite silhouette stay on the real ground. Both
terrain styles use it (the plain faithful relief only lifts flyers a little); the 2D presets are
unaffected. Check: `D2K_VFX_DEMO=carryall D2K_VFX_DEMO_SITE=15,13 D2K_VFX_DEMO_EDGE=2 ./build/d2k
--map A1V1.MAP --graphics 3d --reimagined on --reveal --zoom 2 --at 15 17 --camera-tilt 60
--camera-yaw 90 --vfx-demo --record DIR --frames 800 --record-fps 30` (a carryall reinforcement of a
harvester flying up the rock spine from the south edge; `D2K_VFX_DEMO_UNIT=name` another unit). With models,
the cargo's extra hang under the carrier's belly: docs/3d-models.md "Carried cargo".

### Flyer motion (2026-11-26, ROADMAP 0.0.4 "Flyers that feel airborne")

YouTube feedback ("flying units need some motion to look like flying objects"): the 3D flyer models (carryall,
ornithopter, frigate) flew rigid. Render-only (`render3d/flyer_motion.hpp` `FlyerMotion`, stepped per drawn frame by
`ModelRenderer::updateFlyers` before any draw, per flyer `side << 16 | index`; applied in `unitPlacement`):

- **Bank** into turns: roll = the eased facing's yaw rate x 0.13 rad per rad/s, faded in with the flying speed
  (full from 40 px/s: a carryall turning on the spot over its cargo hardly banks), clamped to 0.40 rad (~23 degrees;
  frigate 0.21 rad, ~12), through a critically damped spring (7 rad/s, ~0.5 s). + = right side down, into a
  clockwise turn. Measured in the airlift demo at GameSpeed 100: up to ~22 degrees in a carryall's turn.
- **Pitch**: nose down while speeding up, nose up while braking (along-track acceleration x 0.00045 rad per
  px/s^2) and up to 0.07 rad more while coming down to land (descent >= 18 px/s), clamped to 0.12 rad (~7 degrees),
  spring 5 rad/s. Measured: about +-5 degrees as a carryall sets off / stops.
- **Hover** while a flyer holds position (slower than 10 px/s, gone above 32 px/s, eased over 0.6 s: a carryall
  coming down to a pickup or a drop, hanging with its cargo, waiting): a time-based bob of 1.3 px (every ~2.6 s),
  a sway of 2.6 degrees roll / 1.7 degrees pitch at other slow rates and a 1 px drift sideways, phase per unit.
  Never terrain-based: the cruising height stays "Flyers" above's one level.
- Everything fades out over the last 25 px above the sim's touch-down height (10 px), so a carryall still lands
  on its cell / on its cargo's roof exactly; the bank / pitch turn about the model's middle (`GpuModel` top /
  bottom).
- The flyers' eased facing (`easeInfantryYaw`) runs on the same render clock (it stepped with the game clock, i.e.
  in tick-sized jumps, which a banked turn showed). The clock is the frame time while the game runs; a pause holds
  everything.
- The ornithopter's wings beat fast and continuously: docs/3d-models.md "Wing beat".
- **Cargo** hangs rigidly under the carrier's drawn body (`unitPlacement`: the carrier's matrix x the old height
  difference) - a delivery's cargo (drawn with the carrier's slot) and a picked-up unit (`carrierOf`: its carryall,
  `World::dragCargo`) alike, so it banks and sways with the carryall. This also removed a slide: over the tick of a
  pickup the picked-up unit's own tick interpolation moved it from its old ground position to the carryall's
  (up to ~16 px in 3 frames at GameSpeed 75). Without flyer motion the cargo is drawn where it was before. Shadows
  follow (the projected / sun shadows use the body matrix); picking (`rayUnit`) and anchors use the same placement;
  health bars keep the simulation's heights.
- **Gate**: `ModelRenderer::setFlyerMotion` from the session = Reimagined on, Vehicle animation Modern and Effects
  Modern (the 3D (Reimagined) preset). 3D Classic, Original vehicle animation / Classic effects and the PS1 models
  keep the original's rigid flight, the 3 wing poses and the stepped facing clock; the Death Hand keeps its own
  flight. The simulation is untouched.

Checks: `D2K_FLYER_LOG=1` logs every flyer's speed / acceleration / yaw rate / roll / pitch / hover / bob per frame.
`D2K_CAM_FOLLOW=carryall|ornithopter|frigate` keeps the camera on the player's first flyer of that kind (a carryall:
one that carries, delivers or comes down for a unit). `D2K_VFX_DEMO=airlift --vfx-demo --at 21 28 --map H5V1.MAP`
(a refinery 16-24 tiles from the spice, a nearly full harvester and an idle carryall that airlifts it both ways);
`D2K_VFX_DEMO=ornithopter` (air strikes, docs/3d-models.md); `D2K_VFX_DEMO=carryall` (a delivery). Unit test:
game_test `testFlyerMotion`.

### Shroud and the map edge

Same visibility as 2D, and nothing ever shows against the void:

- objects on a fully shrouded cell (units, flyers, explosions, bullets, crates, craters, effects,
  selection rings, health bars) and buildings whose whole footprint is shrouded are **not drawn
  at all** (with their shadows and bases); anything outside the map (arriving carryalls /
  frigates) is hidden as well. Exception (owner 2026-11-27): a flyer's **shadow** (and its cargo's) still falls
  where the sun puts it - while the model is gone or fading at the fog edge, a full copy of its draws stays in the
  sun's shadow map / the projected shadows only (`Draw::shadowOnly`; a translucent model casts none) - so it glides
  on over revealed ground while the craft is over the shroud and shows exactly as the ground under it (black under
  full shroud, faded by the soft shroud). Cloaked enemy units still leave nothing;
- every remaining pixel takes the shroud darkness of the map point it covers **in the 2D view**
  (billboards carry the 2D top-left of their image per corner; decals the ground under them), so
  partly revealed buildings are cut exactly like by the 2D overlay; fully dark pixels are
  discarded (no black silhouettes); pixels whose 2D point lies outside the map are hidden;
- the clear colour (beyond the map) is black, the terrain fades to black in its outer 8 px, and
  the distance haze is darkened by the shroud too (shrouded ground stays black at any distance).
  Reimagined with **World beyond the map** on (below): no edge fade, and the land beyond the map never
  depends on exploration: it sits at one fixed, dim fog level (`shroudAt`, below), with a soft blend
  over ~3 cells from the map edge's own shroud. Objects stay hidden outside the map as before.

2D (Enhanced / Original): the map draw is clipped to the map rectangle, so a view larger than a
small map (zoomed out) no longer shows effects / flyers / shadows beyond its right or bottom
edge.

### World beyond the map (Reimagined, 2026-11-18)

**2026-11-18 (owner's choice): "Near" follows exploration for a few cells.** With the shroud on, the land beyond an
explored edge opens like the map (the edge's own darkness, blurred sideways - no stripes) for ~3 cells and fades to full
darkness by ~5.5 cells; beyond an unexplored edge it stays black (`shroudAt`, `edge.x` = 1);
the setting **World beyond the map: Off / Near / Full** picks it (settings.ini `mapSurroundings` + `mapSurroundingsFull`,
`--map-surroundings off|band|full`; `D2K_SURROUND_FULL=1` forces Full): Full keeps the earlier whole landscape to the
horizon (`edge.x` = 2, gentle vignette). With
`--reveal` (no shroud) the whole landscape shows as before.

Not original, render only, Reimagined only (needs 3D terrain: Faithful, like the Reimagined terrain itself). Owner:
on a modern screen a small map looked like a tabletop standing in a black void. Now the battlefield sits inside a
larger desert: a decorative, non-playable landscape around the map, a subtle boundary, and a little camera travel
past the edges. Setting **World beyond the map** (Options -> Graphics -> 3D, and in the in-game options next to
Aerial haze in 3D; settings.ini `mapSurroundings` on|off, on by default, not part of a preset; `--map-surroundings
on|off`; env `D2K_SURROUND_OFF=1`). Off - and in Original, Enhanced and the plain 3D - everything is as before (black
void, the 8 px edge fade, the old camera clamp): one-frame screenshots of those are byte-identical to the build
before it. Nothing in src/game changed.

**Geometry** (`render3d/surround.*`, class `Surround`; built once per terrain build, ~40-50 ms, by
`Renderer3D::render` right after the terrain):
- A ring `Surround::kMarginCells` = 20 cells wide on an 8 px grid round the map's rectangle, then a flat *apron*
  (4 trapezoids out to 60000 px: enough for any zoom at the steepest tilt, where the top ray still meets the ground
  ~2.6 camera distances away - the horizon is never in view, so no pixel is left to the black clear colour).
- *Next to the edge* the ground is the map's own, **mirrored** across the edge: the ring's heights are
  `Terrain::height` at the mirrored point, and `terrain3_fs` reads the map's guide / splat / spice textures through
  mirrored-repeat samplers. So type, height and texture continue exactly: a rock edge goes on as rock, sand as
  sand, a cliff that crosses the edge keeps going, a levelled building foundation at the edge goes on as level
  ground. (Stretching the edge texels outward - a clamp - smears every outline into streaks; a mirror keeps the
  map's own detail at full resolution.) No concrete and (after ~1 cell) no spice out there.
- *The seam*: the ring's first row ARE the map mesh's edge vertices (position, normal, baked sun copied from
  `Terrain::vertices()`), including the 4 px vertices where the map draws its edge quad fine
  (`Terrain::quadFine`, the adaptive index buffer) - the row is a fan there, so no T-junction and no crack; the far
  index range (8 px quads everywhere) has its own plain first row (`Surround::drawRange(far)` mirrors
  `Terrain::drawRange`). While the surround is on, the map's own draw uses the mirror samplers too, so both sides
  filter the edge texels alike. When the map's heights change (a building placed or removed near the edge:
  `Terrain::updateFoundations`) `Surround::refresh` re-reads the mirrored zone and the seam (only when the terrain
  was re-uploaded that frame; a no-op compare otherwise).
- *Further out* (blend weight 0 for the first 1-2 cells, 1 from ~3-4; the weight is noisy, so no line shows. A
  mirror kept longer read as a copied block - a ledge inside the map came back as a ledge parallel to the edge) the
  ground is a **procedural desert** (`Surround::farAt`), read at coordinates shifted by a hash of the map's cell
  classes and levels (the same map always gets the same land; the game's RNG is never touched):
  - the edge's own rock carried on outwards - the map's rock cells and their heights, blurred, read under a cell
    inside the edge (so it is the edge's rock and level that run out) - as plateaus that end 90-470 px out in a
    cliff (tall rock) or a low shore (the 6 px buildable rock). So that it does not read as a block pushed out of
    the map: the read point is warped at two scales (up to ~115 px + 30 px, growing with distance), a noise
    threshold eats into the outline (bays, spurs, rounded corners), the rock narrows outwards, the end distance
    changes quickly along the edge, and tall rock gets a lower terrace along its rim and a slow swell of its top;
  - free-standing mesas (30-90 px tall, ~100 px across) and small outcrops, held back near the map by a slow
    ramp of the noise threshold (never by a cut: their outline is the noise's, not a front parallel to the edge);
  - dunes across the wind (`CinematicFx::kWind`; crests ~230 px apart, a long windward side and a short lee side,
    bent and broken up by noise, up to 20 px) over a broad swell; lower near the map, none on rock;
  - everything flattens to 0 before the ring's outer edge (from a distance that wanders, so nothing ends along a
    line parallel to the map), where the apron takes over as endless plain sand.
- *Nothing out there hides the battlefield*: the ring never rises faster than `Surround::kOcclusionSlope` = 0.42 px
  per px from the map edge's own height (the cotangent of the steepest tilt, 66 degrees, is 0.445). A mirrored
  cliff right outside the edge therefore becomes a ramp up to its plateau; what the map's ground shows through
  a pixel is never covered by scenery, so picking (which ignores the ring) and the picture agree.

**Shader** (`terrain3_fs`, MSL + HLSL; the same pipeline, textures and light as the map - sun shadows cast and
received, dust haze, aerial haze, point lights; one more draw call + one in the shadow pass):
- `F3U::reim[2].y` = the ring's margin (px), `.w` = the mode: 0 off, 1 the map with the surround on, 2 the ring.
- A ninth texture, the *far texture* (RGBA8, one texel per ring vertex: R rock coverage, G relief height in the
  guide's units via the inverse of `Terrain::reliefHeight`, B the blend weight, A the cliff mask). `guideX` returns
  the mirrored guide blended into (R, G, a procedural tone / ruggedness) by B; the splat's sand becomes dunes and
  its cliff mask the far texture's by the same weight. Where the weight is 1 the map's guide is not read at all. So
  the procedural land gets the same materials: rippled sand, plain / broken rock, sandstone faces on every steep
  mesh face (`reimCliff`), rubble at the foot of rock.
- `fog2.w` = 3 (shroud, no edge fade; 2 = neither) for terrain, rocks and clutter: the map no longer fades to black
  in its outer 8 px.
- **The boundary**: the land beyond is 15 % darker and 22 % greyer (ramped in over 20 px), and a faint pale line
  (+5 %, ~2 px, wider but weaker zoomed out) runs along the edge. Nothing permanent glows.
- **Shroud** (2026-11-18, modern-RTS style; owner: one explored edge cell lit a strip to the horizon, an unexplored
  one cast a black stripe outward). The land beyond the map **never depends on exploration**: it is drawn at one
  fixed, dim, slightly desaturated fog level - shroud darkness `PointLightsU::edge[1]` = 0.5, and the boundary tint
  is then 30 % greyer / 12 % darker (instead of 22 % / 15 %), together ~44 % of the lit land, not near-black.
  - *The blend*: at the edge itself the outside takes the map's own shroud value (no seam); over ~3 cells (92 px)
    outward it blends into the fixed level - an unexplored edge fades from black into the dim land, an explored edge
    darkens from the map's brightness into it. The edge value is blurred along the edge (7 taps, Gaussian, reach
    growing from 0 at the edge to ~2.5 cells), so no per-cell stripes or columns; in a corner region the taps along
    the two edges are weighted by the direction (continuous with the side regions). The map itself is unchanged:
    no shroud value inside the map is altered (no peeking at unexplored edge cells).
  - *Further out*: a gentle vignette (up to 22 % darker from ~4 to ~35 cells out, `edge[2]`) and the land fades
    into the distance haze with its distance from the map (up to 30 %, `edge[3]`; terrain and clutter: `edgeHazeK`),
    both under the fog darkness, so nothing out there glows.
  - At mission start the map is black while the outside shows at the fog level: only the map's outline is visible
    (the radar shows it anyway). Intended.
  - One rule for everything that reads the shroud: the shared helper `shroudAt` (MSL, `lights_msl.hpp`) / macro
    `SHROUD_AT` (HLSL, top of `shaders.hlsl`) gives the darkness of a world point; `PointLightsU::edge` (x = on)
    is set only with the surround on and the shroud shown (all 0 otherwise: the mask exactly as before, so
    every other mode is byte-identical). Used by `terrain3_fs`, `rock_fs`, `clutter_fs` (fog2.w 3), `model_fs`,
    `model_pbr_fs` and `sprite_fs` (relief decals; other sprite pixels outside the map are still hidden, as are
    objects outside the map - arriving carryalls etc.). The cinematic particles never read the shroud (their emitters
    are skipped under the shroud on the CPU, `CinematicFx` `hidden`). With `--reveal` (no shroud) the outside is as before (tint only).
- The sun shadow map's fit (`Renderer3D::fitLight`) reaches over the ring while the surround is on (its mesas cast
  onto the map and take the map's shadows); a view inside the map fits as before.

**Ground clutter** (`GroundClutter::placeBeyond`): a sparser scatter on the ring - mostly pebbles / gravel / tufts
on sand, rubble and boulders at the foot of its rock, flat stones on rock tops (1600-2000 pieces per map; its own
list and chunks, never hidden by a cell, the shroud of the edge through the shader, greyed like the ground). The
faithful terrain's boulder meshes, models, effects and track marks stay inside the map.

**Camera** (3D only, only while the setting is on - `Session::surroundWanted`): the scroll clamp lets the view go
`Session::kSurroundScroll` = 5 cells past each map edge (the yaw-turned half extents as before, so every edge
stays reachable at any yaw), so a base on the edge is no longer jammed against the screen border or under the
sidebar. 2D (Original, Enhanced) and 3D without the surround keep the old clamp exactly.

**Input** - unchanged game logic: `Session::screenToWorld` / `Renderer3D::pick` do not know the ring (a ray past
the map still ends on the y = 0 plane as before, and no object lives out there), so a click outside the map gives
exactly the order it gave before, or none. New, feedback only: `Renderer3D::outsidePoint` (the ray did not reach
the map's ground -> march over the ring) marks the point with a small **red cross** (`render::OrderFeedback::
addOutside` / `hoverOutside`): a click out there pops a cross that fades within 0.8 s; the moving pointer drags a
fainter one that fades 0.45 s after it rests or leaves.

**Cost** (M4 Pro, Debug build, 1280x800, 3D resolution 100 %, `D2K_GPU_TIMING=1`): ring 2PLAY1 (64x64) 109.9k
vertices / 217k triangles, O7V1 (80x80) 130.9k / 259k, a 128x128 map 193.9k / 379k. GPU memory: vertex buffer
3.1 / 3.7 / 5.4 MB, index buffer 2.6 / 3.1 / 4.5 MB, far texture 0.7 / 0.9 / 1.8 MB; CPU: the vertices again +
the procedural heights (0.4-0.8 MB) + the far texture (the index list is freed after the upload). 3D GPU pass:
a view inside the map 5.28 -> 5.35 ms (within the noise: the ring is clipped); a tilted view at the top edge with
half the screen beyond the map 5.5 -> 5.9 ms (those pixels were black before). No per-frame allocation.

**Check**: `./build/d2k --map O7V1.MAP --graphics 3d --reimagined on --terrain3d faithful --reveal --frames 200
--at 0 0 --screenshot out.bmp` (a campaign base in the map's corner; add `--map-surroundings off` for the old
picture), `--map 2PLAY1.MAP --skirmish ... --camera-tilt 60 --zoom 0.45 --at 32 30` (the whole small map in its
desert), `--camera-tilt 0 --zoom 0.3` (from above); the red cross: `D2K_DEMO_CLICKS="1.0:R:520:130" ... --record-fps
30 --frames 38`.

**Not done / known**: the far rock is plainer than the map's (no original tile detail to read out there) and its
cliffs are an 8 px mesh (no sculpted columns); the mirror can be recognised where a distinctive shape lies within
2 cells of the edge; spice fields are cut at the edge; the minimap does not show the land beyond.

### Realistic grade (Reimagined, 2026-11-18)

**Default since 2026-11-21: Off (the vivid look).** The owner: with photo terrain, ambient occlusion and the
redesigned models the vivid colours read right for Dune; the grade stays as the optional, Defcon-like look
(Options -> Graphics -> 3D tab "Realistic grade", the Custom tab, the in-game options).

Batch 1 of the visual audit against the *Defcon Zero* trailers (docs/reimagined-audit.md, gaps 1, 4, 7 and the
shader-only part of 2): the Reimagined picture read as cheaper mainly because of **value and colour** - pale cream
models on saturated orange sand and near-neon spice, all at about the same value. With the grade the ground is pale
and calm, the objects are darker and worn, the shadows deep and neutral. Shader / code only, no new assets.

Options → Graphics → 3D and the in-game options in 3D: **Realistic grade** (`settings.ini naturalGrade=on|off`,
default on; `--natural-grade on|off`; env `D2K_GRADE_OFF=1`). It needs the Reimagined terrain (3D terrain: Faithful +
Reimagined); render only, not part of a preset. **Off = the vivid look from before, unchanged**: every shader change
is behind one flag, the splat's extra channels stay 0 and the picture's grade pass is not run (compared with the
pre-change build: Original, Enhanced, the tile 3D byte-identical; Faithful 3D and Reimagined with the grade off
equal within the run-to-run noise of their animations, a frame of the new build matching a frame of the old one
byte for byte).

**1. The picture's grade** (`tonemap_fs naturalGrade`, `render/hdr.* Grade`; `Renderer3D::render` end). The final
pass of the 3D picture (the tone map of the HDR scene; without HDR the same shader runs over the 8-bit scene just
for the grade: `Options::gradePass`). After the shoulder, before the display adjustments, on linear light and by one
luminance curve (hue-preserving; the UI is not graded):
- saturation -22 % (`Grade::desaturate`);
- a filmic toe `y (y + 0.35 t) / (y + t)`, t = 0.035: the darks sink (linear 0.03 loses a third, 0.1 a sixth), the mids
  and lights keep their place - cast shadows and shaded sides go deep;
- the shadows a little cooler (below linear 0.2: red -7 %, blue +7 %);
- the highlights lifted 3 %.
By night the time of day's own blue grade keeps its colour and units stay readable (`Grade::natural(day)`: less
desaturation, a smaller toe, no cooling).
`D2K_GRADE="desat,toe,cool,lift"` overrides the four numbers (tuning).
With Lighting: Modern the day's warm cast is held back (`render::calmDayCast`, session): the sun a pale straw yellow
(1.10, 1.07, 0.89) instead of orange (1.20, 1.05, 0.84), the haze halfway to neutral, no extra saturation; dawn,
dusk and night keep their colours.

**2. The ground palette** (`terrain3_fs reimagine` / `reimCliff`, `F3U::reim[3].w`; MSL + HLSL):
- *sand*: pale ochre / khaki - 32 % of the tiles' saturation (vivid: 42 %), tint (1.0, 0.95, 0.845);
- *spice*: rust / cinnamon instead of near-pure orange - recoloured by luminance to (1.42, 0.84, 0.52) x 0.9, thick
  spice (1.42, 0.78, 0.46) x 0.72, the granules darker rust, the orange glow cut to a third (`reim[0].y` 0.07). Still
  the most saturated thing on the ground; thick is clearly darker than thin;
- *buildable rock*: 40 % less albedo contrast (its luminance pulled towards the plain rock's mean tone, the cracks
  mostly in the cavity light instead of the albedo), a warm khaki-brown instead of rust; the normals and the cavity
  occlusion keep the detail. Rock stays darker and rougher than sand (building, worms);
- *cliff faces*: the sandstone 40 % less saturated (the same family as the ground, no orange wall);
- *concrete*: a cooler grey (reads man-made against the khaki rock);
- loose stones (`rock_fs` tints) and the ground clutter (`GroundClutter::draw`) follow the palette.
The world beyond the map is drawn by the same shader, so the land out there matches without its own code.

**3. Models** (`model_fs`, `model_pbr_fs`; `PointLightsU::grade` / `dustColor`, `ModelFU::gplane` / `dust`):
- the albedo x 0.7 (a third darker); the house colour keeps its strength (its luminance is taken before the
  darkening) and gets 35 % more chroma, so it stays an accent after the picture's grade;
- **sand dust** (`sandDustK`): fine sand in the ground's colour on up-facing surfaces (patchy, 14-44 %) and over the
  foot of each model (the bottom 15 % of its height: buildings 3-12 px, vehicles 2.5-6 px above their ground plane;
  not flyers), matt on PBR models (roughness up, metal off). The patches use the model's uv, so they stay on a moving
  unit. Light and fine, not grime (the owner rejected a heavy-grime redesign: "grime doesn't suit cream buildings").
  `D2K_GRADE_MODELS="albedo,dust"` overrides (tuning).

**4. Grounding**:
- *Buildings and walls*: no new texture or pass - the designed terrain's splat B (4 px per texel, map-sized) has two
  spare channels. `DesignedTerrain::setGroundOcclusion(true)` fills B.b with the cells a building (1.0) or a wall
  (0.7) stands on, blurred (the splat's 2 x box blur: +-16 px), and B.a with the concrete's coverage, blurred. It is
  rebuilt with the splat: the whole map when the setting is switched, afterwards only the cells round a building
  that appears or goes (the same 2.5 Hz check that follows spice and concrete; changes far apart rebuild their own
  8 x 8 cell blocks, not the rectangle between them; `D2K_SPLAT_LOG=1` logs each rebuild). `terrain3_fs` multiplies the sky
  light by `1 - 0.62 smoothstep(0.04, 0.72, B.b)` (and the sun by a fifth of that): a soft dark band about 10 px wide
  where walls meet the ground, deeper inside cast shadows.
- *Units* move every frame, so they are not in the texture: one soft dark blot per ground unit
  (`Renderer3D::addContactShadows`: a decal quad turned with the unit, 1.5 x its hull from the model's running
  gear, alpha 0.42, infantry 0.3), under the track marks' layer of the batch. Not under flyers, carried units,
  sandworms or anything cloaked / stealthed.
- *Sand over the slabs' edge* (`terrain3_fs`, from B.a): no straight grid line where concrete ends - in places
  tongues of sand reach 10-15 px over the slabs and break up into grains, elsewhere the edge stays bare, a thin veil
  further in, a little drifted sand on the ground along the slabs.

**Cost** (this Mac, 1280 x 800, Debug build, `D2K_GPU_TIMING=1`, 20 tanks + a base, Modern lighting + HDR): the 3D
GPU pass 4.4-5.5 ms with the grade and 4.4-5.2 ms without (inside the run-to-run spread), CPU update + render 7.8 ms
either way. With HDR the grade is a few instructions in the existing tone-map pass; without HDR one extra full-screen
pass. No per-frame allocation (the blots go into the existing decal batch). The occlusion is rebuilt on the CPU only
when buildings change: 5.8 ms for a 6 x 6 cell base appearing, 30 ms for 20 buildings at once (Debug), then one
splat upload.

**Check**: `D2K_VFX_DEMO=reimagined ./build/d2k --map 2PLAY1.MAP --skirmish --graphics 3d --reimagined on --terrain3d
faithful --reveal --frames 200 --at 10 17 --zoom 2.6 --vfx-demo --screenshot out.bmp` (tanks and a base on sand; add
`--natural-grade off` for the old picture, `--lighting modern --hdr on` for the HDR path), `D2K_VFX_DEMO=harvest ...
--at 10 9` (spice with harvesters), `--map H5V1.MAP ... --at 5 22 --zoom 3.4` (a base on rock: the slabs' edges).

**Not done / known**: the dust band follows the model's ground plane, so on a building whose model stands on a plinth
the band lies on the plinth's side only; the occlusion uses the footprint's cells, so a model much smaller than its
footprint (wind trap) gets a band a few px away from its walls; unit blots are not clipped by a building's deck (a
harvester on the refinery's pad has its blot under the pad); the sprites of types without a model are darkened only
by the picture's grade. Asset work (baked AO / wear, gap 2) and SSAO are later batches.

### Epic sandworm

Reimagined and 3D Classic with Modern effects, since 0.0.7. **Epic sandworm** is on by default in
Options → Graphics → Custom → 3D and in the in-game Graphics menu. A change persists across presets
(`settings.ini` key `epicSandworm`, command line `--epic-sandworm on|off`). The switch also controls the travelling
worm's raised sand and compact blue sparks in 3D. Enhanced 2D with Modern effects always shows the
[shifting sand](enhanced-graphics.md) and keeps its 2D swallow. Original and Classic effects stay unchanged. The separate **Worms eat thumpers** rule governs a deployed thumper. Ordinary
infantry remain safe from worms.

To watch a swallow with the local game and art pack, run this from the checkout. The camera looks at H5V1,
where the demo wakes a worm near three parked vehicles.

```sh
D2K_VFX_DEMO=worm D2K_VFX_DEMO_SITE=42,38 build/d2k --map H5V1.MAP \
  --vfx-demo --reveal --ticks 87 --game-speed 100 --graphics-preset 3d \
  --effects modern --epic-sandworm on --window 1600x900 --at 43 37 \
  --zoom 2.78 --camera-tilt 59 --tilt-with-zoom off
```

- `World::wormSwallow` records a `WormMeal` with the victim's pose before death and the original mouth animation
  slot. Like shot events, the log covers the last 16 ticks. Loading clears it. The original state change, counters,
  sound and explosions all run on the original tick. Save bytes, simulation hashes and network messages exclude
  the log.
- `render3d/sandworm.cpp` tracks visible meals, suppresses the matching maw and dead unit, and fixes the direction
  of the bend at the instant of the strike. Both eyes see the same geometry. The pose clock stops on pause.
  A second meal can hurry the dive at high game speeds. A very slow game keeps the old mouth hidden for its
  remaining frames. Up to six strikes share a frame. Additional attacks use the existing maw sprite.
- `render/worm_sand.cpp` records the sand pushed aside along the rendered course. `Renderer3D::uploadWormSand`
  submits the raised surface to the terrain passes. The mesh follows the map grid so it can share the underlying
  tile material, shadows and lighting. Collision, picking and the heights sampled by units stay on the original ground.
- `sandworm_mesh.cpp` builds the continuous segmented body and throat along a curved spine. The lit wildlife
  pass draws them, the broken ground and falling pieces, even with decorative wildlife off. Close views get
  finer folds and six rows of teeth. `ModelRenderer::addSwallowed` lifts the unit in its own colours, bends the
  hull and throws the turret loose. A thumper uses the infantry rig. Units without an installed model use their
  sprite. The victim is visual only, so it cannot be selected or issued an order.
- The teeth support the vehicle during the lift. It leaves them with the velocity of the lip, then gravity tips
  it into the throat. The hull, lights and beams share one transform as it tumbles. The lamp positions come from
  the captured victim and its model, so reusing its live unit slot cannot move the lights. They go out with the
  explosion inside the mouth.
- `sandworm_fx.cpp` samples the earlier pose of a ring to release grains of sand. Dust stays outside the moving
  throat. Forked discharges follow the flank and share the travelling worm's glow and ribbon renderer.
  `sandworm3d.cpp` puts these effects into the view with terrain depth, shroud checks and the effects budget.
- `D2K_TEST_WORM_ONLY=1 build/game_test` exercises both game rules, the animation, the mesh, the effects and
  infantry motion. The complete suite runs the same cases.

### Vehicle wrecks (Reimagined, 2026-11-18)

Setting "Vehicle wrecks" (`settings.ini vehicleWrecks`, on by default; `--vehicle-wrecks on|off`, env
`D2K_WRECKS_OFF=1`; Options → Graphics → Effects since 0.0.4, and the in-game options; it also gives Enhanced 2D its sprite hulks: docs/enhanced-graphics.md "Vehicle wrecks"). It needs Reimagined, Modern effects
and 3D models (the cinematic particles and a model to leave behind). Off = a vehicle's death exactly as before.
`render3d/wrecks.*` (state), `render3d/models.*` (the hulk's draws), `render3d/cinematic_fx.*` (its fire). The same
setting covers shot-down flyers ("Aircraft crashes" below).

The owner's report: at a slow GameSpeed a destroyed tank "just disappears". The original removes a destroyed unit
from the world and frees its cell, and that stays exactly so - nothing in `src/game` changed. The picture alone
keeps a short-lived wreck:

- **Fireball.** The death explosion's fireball is 1.5x the radius, it cooks off twice more (three times for the
  large class) within ~0.9 s, and hot glowing debris flies out in arcs trailing smoke. Its soot thins out in 60 %
  of the usual time and it leaves no lingering column of its own (the hulk smokes), so the hulk shows after ~1 s.
  The scorch mark keeps its old size.
- **Hulk.** The vehicle's own model stays where it was drawn (the pose of its last frame: Smooth driving's /
  the Modern effects' eased facings, the hull's lean), burnt black-brown with rusty patches (`wreckChar` in
  `lights_msl.hpp` / `shaders.hlsl`, driven by `dust.zw` of the model shaders' fragment block), ember veins
  glowing in patches and, on PBR models, in the seams (the baked occlusion), flickering and dying down. Small
  flames lick over it, a thin grey-brown smoke column rises off its top and leans with the wind, a small fire
  light flickers on the ground. The hull hops with the blast and comes down askew (the lighter the vehicle the
  more).
- **Turret pop.** A model with a turret part loses it 0.55 s after the blast: it flies up ~20-30 px, tumbles
  top over and lands upside down 12-25 px from its ring, trailing smoke, with a puff of dust where it lands.
  Vehicles without a turret part (trike, quad, harvester, MCV) only hop and lean.
- **End.** After 7 s (trike, quad, raider), 8.5 s (tanks) or 10 s (harvester, MCV, Devastator; + up to 0.8 s)
  the hulk sinks ~40 % of its height over the last 1.8 s and crumbles away (a noise dissolve with a glowing
  edge, no alpha fade). The scorch mark stays (~1 min) and a few dark pieces of debris lie about for 16-24 s.
- **Not an obstacle.** A live unit within ~25 px of the hulk (infantry: 11 px) makes it crumble away in 0.22 s
  and it never comes back; the turret where it lies is checked on its own. Units drive through the cell as they
  always did.

**Telling a death from the other ways a unit leaves the map.** DestroyUnit 0x49cde0 alone starts EX_WHITEN1 (the
white flash under the death explosion) on the unit's own pixel and leaves the unit in state Dead for its dead-state
timer (10 ticks). The Modern effects already log that flash as `FxEvent::VehicleDeath`. A hulk is made only for a
ground vehicle (not infantry, not flying / carried / hidden) that is in state Dead within 2.5 px of such an event.
So: a worm's meal, a deviated or captured unit's old slot and a delivery carryall flying off are state Dead
without the flash; a harvester in the refinery, a unit on the repair pad or under a carryall never reach state
Dead; a load or restart resets the pool (`ModelRenderer::settle`, or the tick counter running backwards). The
dying unit, still in the pool for those ticks, hands the hulk its drawn pose and is not drawn a second time.

**Time.** Real seconds only: `Wrecks::pose` is a pure function of the hulk's age (the frame time, frozen while the
game is paused), so the sequence is the same at GameSpeed 75 and 100.

**Budget.** 24 hulks (`Wrecks::kMax`), the one nearest its end is replaced; no allocation per frame. The blast's
particles go through the Effects intensity budget like any explosion; only the newest hulks up to the column cap
smoke (the others keep their flames), at the budget's column rate / life. A hulk replaces the 16-22 s burning
column a vehicle's death had, with a column about a third of its width: a big fight has less standing smoke
than before.

**Checks.** `D2K_VFX_DEMO=wrecks` (sim_test.cpp): a row of trike, quad, combat tank, siege tank, missile tank,
harvester, MCV and Devastator destroyed at tick 40 (`D2K_VFX_DEMO_KILL`, `_STAGGER=N` ticks apart, `_UNIT=NAME`
one vehicle on the site, `_DRIVE=N` a tank drives through the wrecks N ticks later). `--game-speed N` sets the
GameSpeed of a run.

**Not done / known**: the turret's flight starts inside the thinning fireball, so at a close zoom it is seen only
from about halfway; infantry is untouched; a vehicle type without a model keeps its old death; the hulk's char
pattern follows the model's uv, so models with very uneven texel density get uneven vein sizes; a crumbling hulk
stops casting its shadow at 35 %. Flyers: "Aircraft crashes" below.

### Aircraft crashes (Reimagined, 2026-11-18)

Part of the setting "Vehicle wrecks" (no row of its own; the same `--vehicle-wrecks` / `D2K_WRECKS_OFF=1`, the same
needs: Reimagined, Modern effects, 3D models). Off = a flyer's death exactly as before. `render3d/wrecks.*`
(`Hulk::crash`, `Wrecks::crashOf`, the fall in `Wrecks::pose`), `render3d/models.*` (`poseWreck` / `addWrecks`),
`render3d/cinematic_fx.*` (`crashHit`, `crashTrail`, `crashImpact`).

The owner's report: a destroyed aircraft just vanishes in mid-air. The original removes a destroyed flyer where it
is hit (DestroyUnit 0x49cde0: the flash and the death explosion at that point, drifting on along its heading; the
unit flies on in state Dead for its dead-state timer, then is gone; what a carryall carries is destroyed with it,
a delivery's cargo is never made). All of that stays exactly so - nothing in `src/game` changed, nothing falls in
the simulation, the crash does no damage. The picture alone:

- **Hit.** A fire burst on the hull where it flew (a small fireball, no ground dust, its soot clears fast), sparks,
  and 3-5 glowing parts thrown off with the flyer's way on, trailing smoke.
- **Fall**, 0.7-1.6 s by the height it falls (`0.55 + drop / 57` s: 1.6 s from the cruising 60 px, ~0.7 s for a
  carryall shot at its 10 px landing height). It keeps some of its way on and arcs down (forward speed easing off,
  sink speed growing): an **ornithopter** goes into a flat spin that winds up (~1.5 turns) and banks over to
  60-80 degrees, nose dropping, its wing beat stopped in the pose it was hit in; a **carryall** (and a frigate,
  should one ever be destroyed) noses down ~30 degrees and rolls slowly ~25 degrees. The hull chars on the way,
  flames lick over it, and it drags fire, sparks and a smoke trail that is black at the hull and thins to grey
  (lit puffs: the sun lights them like any smoke). Its shadow (the shadow map's, cast by the falling model) runs
  in to the impact point.
- **Where.** 38-60 px (1-2 tiles) on along its heading from the death point, less from low down (a carryall
  landing / lifting off comes down almost where it is). The point is clamped 20 px inside the map; if that cell is
  a building, the nearest open point along the heading (+-16, +-32, +48 px) is taken; never higher than the flyer
  was. If no open point is found (over the middle of a base) it comes down where it is and leaves **no hulk** - the
  impact only (a hulk must not stand in a building).
- **Impact** at the terrain height of that point (`Terrain::height`, as the wrecks and the flight ground use): an
  explosion about a vehicle's death in size with its shock ring, rolling dust, thrown sand, sparks and debris, a
  ring of dust puffs, a scorch mark, one cook-off, glowing parts thrown on along its way.
- **Hulk.** The model lies where it came down, askew and part buried, charred, burning with small flames and a
  thin smoke column, for 4.5-5.5 s (shorter than a ground vehicle's 7-10 s), then sinks and crumbles away like any
  hulk; the same not-an-obstacle rule (a live unit within ~25 px: gone in 0.22 s; not checked while it is in the
  air).
- **Cargo.** What the carryall carried falls with it - 10 px under it, let go, tumbling a little - and hits with
  a smaller burst of its own ~15-20 px beside the carrier and a little short of it. A vehicle leaves its own hulk
  (turret on; 5-6 s). A carried unit of a pickup is a unit (it dies in the same DestroyUnit call); a delivery's
  cargo is no unit: the first type of the delivery's list, as it was drawn under the carryall. Infantry cargo: no
  hulk.

**Telling a shot-down flyer from the other ways a flyer goes.** The same test as for ground vehicles, in a second
pass: DestroyUnit starts its flash (EX_WHITEN1, logged as `FxEvent::VehicleDeath`) for a flyer too - on the ground
under it - and leaves it in state Dead with the dead-state timer at 10. A crash is made only for a unit with the
flying flag (not the Death Hand: flag 0x20000 / its behaviour), in state Dead with the timer still >= 5, with a
death explosion in its template and a 3D model, where that flash lies on its heading line (within 3 px across,
40 px behind .. 16 px ahead: the dead flyer flies on and the flash drifts on, each at its own pace). So: a
delivery carryall or a frigate that has flown off the map is put in state Dead without DestroyUnit - no flash, and
it is outside the map (hidden) anyway; a carryall putting its cargo down or picking one up never is in state Dead;
the Death Hand ends in its warhead without the flash; a flyer whose death point is under the shroud is skipped
like any hulk. The frigate: the air defence never targets it (the flyer spiral of FindNearestEnemy skips its
type), so it normally cannot be shot down; if area damage ever destroys one it falls like a carryall.

**The ground under the hit.** The Modern effects started a wreck fire and a hulk mark on the ground under every
death flash - right for a tank, wrong under a flyer that now comes down somewhere else. `Effects::airCrashes(true)`
(set by the session for the 3D frame when the crashes are on, cleared after the effects' update) skips them for a
flash with the explosion's drift flag (only DestroyUnit of a flyer sets it) and for the flash of what a carryall
carried (no drift: a dead unit with the carried flag on the flash's pixel). 2D and wrecks-off: unchanged.

**Time / budget.** As the wrecks: `Wrecks::pose` is a pure function of the hulk's age in real seconds (frozen while
paused; the same at GameSpeed 75 and 100). A crash is one hulk of the pool of 24 (a carrier and its cargo: two);
the particles go through the cinematic particle pool and its intensity budget; nothing is allocated per frame.

**Checks.** `D2K_VFX_DEMO=crash` (sim_test.cpp): flyers of the player destroyed in flight (the real DestroyUnit) at
tick 40 (`D2K_VFX_DEMO_KILL`). `D2K_VFX_DEMO_UNIT=ORNITHOPTER` | `CARRYALL` (carrying a harvester as after a pickup;
`D2K_VFX_DEMO_CARGO=NAME` another unit) | `EMPTY` | `DELIVERY` (a carryall reinforcement to the site, destroyed
within 5 tiles of it); default an ornithopter and a loaded carryall 6 tiles apart. `D2K_VFX_DEMO_LOG=1` logs the
deaths. E.g. `D2K_VFX_DEMO=crash D2K_VFX_DEMO_UNIT=ORNITHOPTER ./build/d2k --map H5V1.MAP --graphics 3d --reimagined
on --terrain3d faithful --effects modern --lighting modern --hdr on --reveal --zoom 3 --camera-tilt 55 --at 21 34
--vfx-demo --record DIR --frames 160 --record-fps 30` (the death is at frame ~60).

**Not done / known**: the fall is a fixed arc, not physics - it does not use the flyer's real speed (a hovering
carryall at cruising height still travels 1-2 tiles) and it passes through a cliff or a building that stands
between the death point and the landing point; a flyer shot down over the middle of a large base leaves only the
impact (on the roof it is over, drawn at the terrain height); the wings of the ornithopter stop rather than
flutter; a flyer type without a 3D model keeps its old death, but with the crashes on it no longer leaves the fire
on the ground under it; the house-colour stripes stay bright on the falling hull until the impact chars it; no
sound of its own (the original's death explosion sound plays at the hit, nothing at the impact).

### Building life (Reimagined, 2026-11-18)

An idle base used to stand still. With Reimagined, Modern effects and 3D models, building models now move and give off
smoke, driven by state the game already has. There is no setting row: it is part of Reimagined's cinematic effects.
`D2K_BUILDING_LIFE_OFF=1` turns it off; Reimagined is then pixel-identical to the build without it. Render-only: the
World is read, never changed, and the game RNG is not used (spawn jitter uses the cinematic particles' own RNG; phases
come from a hash of the building's slot). Code: `render3d/models_life.cpp`
(`ModelRenderer::buildLife` / `buildingLife`, `Renderer3D::buildingLifeFx`) and `CinematicFx::buildingLife`.

**Timing.** Everything runs on real seconds (the frame's dt, `ModelFrame::frameDt`). The clock freezes when no game
tick has come for 0.2 s (paused), the same rule as the cinematic particles. Speeds are therefore the same at
GameSpeed 75 and 100. Spinner turns are integrated per building (`LifeState`, side x 1000 + slot, reset when the
slot's type / timeAdded changes), so a change of speed never jumps.

**Moving parts by node name.** These rules apply to building models only. A part must be a glTF node of its own,
with its origin on the spin axis. The axis is the node's local **+Y** (Blender local +Z). The meshes of the node and of
its children move with it, and a spinner on a spinner is composed. The pose goes through the joint palette, as wheels
and pose variants do (`model_vs`, no shader change). The CPU mesh is read once at the upload, before `MeshPart::slim`.

| name prefix | motion | speed |
|---|---|---|
| `turbine*`, `fan*`, `rotor*`, `propeller*` | spin (5 / 8 / 7 / 7 rad/s at full speed) | the building's power: a power plant runs at 0.3 + 0.7 x health; any other building is also scaled by the base's power percent. It eases up over ~2 s and down over ~1.4 s, and is 0 while the building is built up / sold / dropping in / assembling |
| `anemometer*` | spin, 4.5 rad/s with slow gusts | the wind: always, except during build-up |
| `vane*` | turned so its tail (area-weighted centre of its triangles) points downwind (13, -6) | swings about ±9° with the gusts |
| `dish*`, `radar*` | turn, 0.9 rad/s | while the original animates it (animation flags permanent/once + HAS_ANIMATION, at least half health: the outpost's radar). It replaces the original's stepped pose variants (smooth instead of 10 steps) |
| `searchlight*` | sweeps ±70° about its rest angle (sine, ~10 s a period, slot-hash phase); anchors under it (`fx_beam_0`) turn with it (`ModelRenderer::buildingAnchors` applies its pose, `LifeState::searchM`) | at night only: eased in (tau 1.5 s) when the time of day's lamp strength gives night = clamp((lamps - 0.35) / 0.45) > 0.05 (Night, Dusk; not Day / Dawn), back to rest by day and while built up. Harkonnen barracks v2 (2026-12-04) |
| `flag*` (not `*pole*`) | cloth strips chained parent -> child (`flag_0_0` -> `flag_0_1` -> ...), each hinged at its origin about local +Y, the strip running along its local +X. Each strip turns relative to the one before it by amp x sin(w t - 0.9 depth + phase) (+ a 0.35 x harmonic), so a wave runs out along the cloth; the root strip's mean angle points the chain downwind (13, -6), as a vane. amp = 0.10 rad at the root, 0.16 + 0.03 x depth further out | the wind clock (as `anemometer*`: w = 7.5 rad/s x the gusts); the amplitude follows the gust (x 0.4..1.6); no wave while built up / sold / dropping in (the lean stays). Ordos barracks v3 (2026-12-03) |

A `turbine` / `fan` / `rotor` / `propeller` part may be modelled with another thin axis (a fan disc thin along local X).
It then spins about its thinnest local axis if that axis is clearly thinner than local Y (< 0.5x). If its vertices are
not centred on the axis (centre offset > 0.3 x radius), it is no rotor and stays still; the built-in pack's pipe run
named `turbine` is such a case. Found parts are logged at the upload: `3D models: KEY: building life: ...`.

**Turret idle scan.** A building turret (template turns: `barrelArt` or `actLikeTurret`, model with a turret part) whose
game facing has not changed for 3 s starts a slow look-around. That needs state 2 (normal), no build-up, and power when
the template requires it. The offset is ±0.5 rad, a sine of period ~22 s that dwells at its ends, faded in over 2 s.
When the game turns the facing (a target), the offset eases back to 0 with tau 80 ms, so the game's aim takes over at
once. Muzzle anchors keep the game facing, so the offset is ~0 by the time a turret fires.

**Effect anchors.** `Renderer3D::buildingLifeFx` reads these per visible, standing building, at most 48 per frame.
Per building type, the anchor set is looked up once.

| anchor | when | effect |
|---|---|---|
| `fx_smoke*` (else `fx_flue*`, never on a refinery) | the building works (production holds the animation flag *permanent*: factories, barracks, palaces) | a thin light-grey lit wisp (`kStackWisp`: 6 puffs/s x sqrt(size), ~5 s, leaning downwind) |
| same | a power plant (`powerConsumption < 0`) standing | faint white steam (`kSteam`: 5/s, ~2 s) |
| `fx_vent*` | works / produces power | a barely visible warm puff (`kVentHeat`, alpha 0.07) |
| `fx_beacon*` | standing | a red blink every 1.9 s (0.16 s), each beacon in its own phase: a small HDR flash point. At night it also gives a small red point light (x the time of day's lamp strength) |
| `fx_glint*`, and every `eye*` node (the loader adds `fx_glint_<name>` at the node's origin) | standing, at least half health | a gem catching the light (the eye twinkle, owner 2026-12-03): one flash per cycle of 6-15 s (period and offset from the building's key), on one of its glint anchors picked per cycle; a 0.35 s rise and fall of a small additive four-pointed star (`kFlash` with `rays = -4`: fx_fs draws thin straight rays and a white-hot core, no muzzle tongue; cyan 0.45 / 0.95 / 1.0 x 7, 9 -> 11 px, turning ~0.9 rad/s), placed 3 px up / 3 px south of the anchor so the head round the gem does not cut it; its colour by family (below). Effect seconds: none while paused. `D2K_LIFE_LOG=1` logs each glint. 2D Enhanced: not yet (the redesign pack's models.ini has no glint anchors and its Ordos barracks frames are still the previous model) |
| `fx_light*` | (unchanged) | the night lamps of `SceneLights` |
| `fx_snort*` | the building turns out a unit (below) | a double puff of white steam (0 and 0.28 s) out along the anchor's axis, drifting downwind, gone in ~1.2 s; every 8-15 s a faint breath (30 %, both nostrils together) |
| `fx_roar*` | the same signal | a faint pale heat puff rolling out along the axis (three, 0.12 s apart) and a dust ripple ring on the ground ~10 px ahead (the ground's dust colour, 6 -> 40 px, 1 s). For the Emperor barracks' lion (model to come) |
| `fx_brazier*` | standing (not dropping in / assembling) | a small flickering flame (the hulk flames, smaller: 16 puffs/s) and a thin darker wisp, plus a warm flickering point light (x (0.22 + 0.78 x lamps): the ground glows orange at night). x 0.6 below half health. (`fx_fire*` stays the damage fires' place, render/effects_fire.cpp) |
| `fx_beam*` | at night (night > 0.02, as `searchlight*`) | a steady glow on the lens, faint motes along the beam (34/s x night) and a pale pool of light on the ground under the beam 60 px out (or where it meets the ground, if nearer) |
| `fx_hornglow_<name>` (every `horn_light*` node: the loader adds it at the node's origin) | standing | rest = the node's own emissive material; every 6-15 s (the building's key: its horns together) a 1.5 s sine swell: a red-orange glow sprite (`kFlash`, round) and a small red-orange light (x (0.35 + 0.65 x lamps)). Glow sprites + light, no per-node emission multiplier in the shader (no shader change) |
| `fx_spark*` | below half health (the damaged model has them) | a burst of 5-10 sparks and a tiny white flash every 2-6 s (the particles' RNG) |

**Anchor axis.** A glTF anchor node now carries its own axis: its local **+Y** in the glb (Blender local +Z) through its
world transform (`AnchorPoint::dir`, `AnchorWorld::fwd`; models.ini anchors have none). `fx_snort` / `fx_roar` /
`fx_beam` leave along it; without one they go south.

**Unit-ready signal** (snort, roar; render-side, `Renderer3D::buildingLifeFx`): the unit slots are watched per tick
(side x 1000 + slot -> type); a slot newly holding a ground unit on or next to the footprint of a building of that
unit's factory group (`prereq1BuildingGroup`) whose model has `fx_snort` / `fx_roar` = that building turned it out.
Primed on a new world and after a gap of > 20 ticks (no puffs for the units already there). `D2K_LIFE_LOG=1` logs it.

**Glint colour** by the building's family (its template name): Ordos cyan (as before), Harkonnen deep red, Emperor /
Imperial / Sardaukar red-gold, Atreides warm amber.

All signature effects: nothing while built up / sold / dropping in / assembling; effect seconds (none while paused);
no game RNG. Check: `D2K_VFX_DEMO=exits D2K_VFX_DEMO_HOUSE=HARKONNEN D2K_VFX_DEMO_DX=11 D2K_VFX_DEMO_DY=2 ./build/d2k
--map H5V1.MAP --graphics-preset 3d --reimagined on --reveal --vfx-demo --ticks 138 --at 40 40 --zoom 6 --frames 45
--screenshot OUT.bmp` (a snort: the second soldier comes out at tick ~143); `--time-of-day night` (braziers,
searchlight); `D2K_VFX_DEMO_HEALTH=40:BARRACKS` (now also in the exits demo: sparks, the damaged model).

The refinery's flues are left to the Modern effects' refinery vent: flames and smoke while it unloads, already placed
on `fx_flue*`. Strength = the anchor's size x (0.5 + 0.5 x health). Life puffs are spawned as lasting smoke, so the
transient-smoke cap (1 s at the busier intensities) does not cut a wisp before it rises. Their rate follows the effects
intensity's column rate (at least 0.5) x the particle load.

**What got something** (pack models of 2026-11-18; Harkonnen barracks v2 2026-12-04: `fan_0`, `searchlight_0` +
`fx_beam_0`, `fx_snort_0/1`, `fx_brazier_0/1`, `horn_light_0/1`, `eye_0/1` (red glint), damaged `fx_spark_0/1`):
- Reimagined ATREIDES_WIND_TRAP: `turbine_s`, `turbine_n`, `fan_0`, `anemometer`, `vane`; steam from `fx_smoke_0`; heat
  from `fx_vent_0..2`; beacon `fx_beacon_0`. The turbines sit behind the louvres and are hard to see from the default
  view; the cooler fan is plainly visible.
- Reimagined HARKONNEN_WIND_TRAP (docs/3d-models.md "Wind trap redesigns"): `turbine_s`, `turbine_n`, `fan_0`
  (the extractor on the generator drum, plainly visible), `fan_1` (the bunker's wall fan), `anemometer`, `vane`; steam
  from `fx_smoke_0/1` (the two stacks); heat from `fx_vent_0..2`; beacons `fx_beacon_0/1`.
- Reimagined ORDOS_WIND_TRAP (the same section): `fan_0` (the big fan of the cooling pit, 12 px across: seen at any
  zoom), `turbine_s`, `turbine_n` (in the open mouths between three slim louvres: pale gold blades with lit tips in
  front of a glowing ring, plainly visible), `fan_1` (the kiosk's roof extractor), `anemometer`, `vane`; steam from
  `fx_smoke_0` (the relief vent on the transformer); heat from `fx_vent_0..2`; beacon `fx_beacon_0`.
- Reimagined ATREIDES_REFINERY (docs/3d-models.md "Refinery redesign v2"): `fan_2` (the cooler in the north-east
  corner, 5 px across: the one seen at the default zoom), `fan_0`, `fan_1` (the extractors on the two roofs),
  `anemometer`, `vane` (the mast on the bridge); heat from `fx_vent_0..2` while it works; beacons `fx_beacon_0` (the
  mast) and `fx_beacon_1` (the tallest flue's rim); lamps `fx_light_0..3`. Its flues `fx_flue_0..4` are unchanged
  and stay with the refinery vent effect.
- Reimagined ATREIDES_CONSTRUCTION_YARD (docs/3d-models.md "Construction yard redesign v2"): `fan_0` (the cooler in
  the north-east corner, 4.6 px), `fan_1` (the crane house's roof extractor), `anemometer`, `vane` (the mast on the
  conveyor's end block); a wisp from `fx_smoke_0` (the crane engine's exhaust) while the yard works; heat from
  `fx_vent_0..1`; beacons `fx_beacon_0` (the mast) and `fx_beacon_1` (the crane's pivot); lamps `fx_light_0..5`. Its
  crane keeps its pose variants (the pack's own, for the new node list).
- Outposts with a `dish` node: Atreides (Reimagined + main), Harkonnen, Ordos and the two special ones. The dish turns
  smoothly.
- Atreides light factory (`fx_flue_0/1`) and Atreides heavy factory (`fx_flue_0`): stack wisps while producing.
- Main-pack Harkonnen / Atreides wind traps (`fx_flue_0`): steam (seen without Reimagined models, or with
  `D2K_MODEL_PREVIOUS`).
- Medium and large gun turrets, and every model with a turret part: the idle scan.

Checks: `D2K_LIFE_LOG=1` logs every animated building's state (clock, speed, integrated turns, turret offset). Scenes:
- `D2K_VFX_DEMO=reimagined D2K_VFX_DEMO_ANCHOR="40 31"` on H5V1 (`--at 36 28 --zoom 5`): the wind traps;
- the same with `D2K_VFX_DEMO_BASE=full D2K_VFX_DEMO_WORK=1`: every Atreides building, with the factories holding
  the producing flag. The light factory is at tiles 30, 43 (`--at 35 45`).

Not yet:
- no heat-haze refraction (the vent puffs stand in for it);
- the dish ignores the outpost's own stepped variants;
- the turbines' speed follows health, not the side's actual power balance (a wind trap always "produces").

### Wildlife (0.0.4)

Settings::wildlife (docs/enhanced-graphics.md "Wildlife": the animals, their meshes and animation, their life, settings,
debug switches). In 3D (any terrain, any "3D models" setting - Sprites included -, with or without Reimagined)
`Renderer3D::Options::wildlife` hands the frame's `render::Wildlife` to `Renderer3D::addWildlife` (in `collect`) and
`Wildlife3D` (`render3d/wildlife3d.*`, owned by the renderer, created on first use):

- **The meshes** are real geometry drawn with the 3D models' own shaders - `model_vs` / `model_fs` through
  Wildlife3D's own pipelines and buffers (nothing of `ModelRenderer` is used; no new shader, so nothing to
  regenerate for SPIR-V / DXIL). `Wildlife3D::collect` poses every animal that is on screen or whose shadow is, at a
  level of detail by its size on screen, stands the ground animals on the terrain under them (height + the slope
  from four height samples), and writes all of them into one dynamic vertex / index buffer in the model vertex
  layout (world-space positions, the model matrix is the identity; vertex colour = the painted albedo, a little
  more saturated and warmer than in 2D against the cool sky light; `params` = lit, untextured, two-sided; `pbr.x`
  = the vertex's gloss, so they get the models' sky + fill light and the sun's highlight - broad and faint on fur,
  a glint on eyes and chitin). `prepare` uploads; `draw` runs in the scene pass right after the models:
  depth-tested and depth-writing, opaque (a hawk fading at the map's edge goes through a blended pipeline), with
  the frame's `ModelFrame` uniforms - sun and sky of the time of day, the sun shadow map (received), ambient
  occlusion, the battle's lights from the light grid, dust haze, shroud, fog. With the Realistic grade the model
  shader scales every model's albedo down; the animals get that factor back (they are not worn machines).
- **Shadows of the ground animals**: `drawDepth` adds mice and scorpions as casters to the sun shadow map (a
  smaller depth bias than the models': their shadows must start at their feet) - a mouse casts the shadow of its
  ears and tail, long at dusk - and all animals to the ambient occlusion's camera depth. A faint contact blot
  (0.11) under them ties them to the ground.
- **Shadows of the flyers**: soft silhouettes laid on the ground. (They are not in the shadow map: the Reimagined
  terrain's contact-hardening filter - `shadowSoft`, made for cliffs - loses a wing's thin shadow.) Each flyer's
  mesh is rasterised from straight above along the sun (`WildRaster::shadow`, the same code Enhanced 2D uses) into
  a 512 x 512 atlas texture, blurred more the higher it flies, and `addWildlife` lays it on the terrain as a decal
  (`groundQuad`: it follows slopes) where the sun puts it - 5-7 cells from a soaring hawk at the Reimagined day's
  30 degree sun. A banking hawk's shadow thins to a line and widens again as it circles. With "Sun shadows" off
  the ground animals get the same silhouettes.
- **On the ground** (`addWildlife`, the sprite pipeline): burrows (a dark mouth, the pale fan of thrown sand) and
  hop prints as soft decals, the thrown sand as small soft billboards.

The flyers are kept under 45 % of the camera's height over the ground, so in a close view a hawk passes well below
the eye instead of filling the screen (at the 6x zoom it flies at ~90 px instead of 100-134). While an animal is
small on screen (under 5 screen px per world px) its posed mesh is kept for a few frames (`Wildlife3D::posed_`: a
sitting animal is posed 12 times a second, a soaring hawk 20, a bat 40, a hopping one 60) and so are the flyers'
silhouettes (`WildSpriteCache`; the decal itself moves every frame). Cost: one draw call per pass for all of them;
CPU see docs/enhanced-graphics.md "Wildlife" (0.4 ms a frame in the busiest measured case, 128x128 map).

### Photo terrain (Reimagined, 2026-11-18)

The second finding of the audit against the *Defcon Zero* trailers (docs/reimagined-audit.md, gaps 7 and 10): after
the Realistic grade our ground still read as **procedural patterns** - fingerprint ripples, dotted gravel, brick-like
strata - where Defcon shows photographed ground. With the photo terrain the detail of every ground material is a real
CC0 photogrammetry scan; the layout, the palette and the spice stay ours.

Options → Graphics → 3D and the in-game options in 3D: **Photo terrain** (`settings.ini photoTerrain=on|off`, default
on; `--photo-terrain on|off`; env `D2K_PHOTO_OFF=1`). It needs the Reimagined terrain (3D terrain: Faithful +
Reimagined) **and the photo terrain pack**; render only, not part of a preset. Without the pack (or with one of its
files missing or unreadable) the setting does nothing and the procedural Reimagined ground is drawn - one log line
says so. Off = the procedural ground from before.

**The pack** (`artpacks/photo-terrain/`, 78 MB, not in git; docs/art-pipeline.md "Photo terrain pack"): seven Poly
Haven scans (CC0 1.0), 2048 x 2048, built by `tools/fetch_photo_terrain.py` from `tools/photo_terrain_manifest.json`:

| Layer | Scan | Used for | World px per repeat |
|---|---|---|---|
| 0 sand | Sandy Gravel 02 | the open desert | 160 |
| 1 ripples | Aerial Beach 01 | wind-rippled sand: dune cells | 200 |
| 2 gravel | Coast Sand 01 | stony sand: strewn stones everywhere, patches, the foot of rock, under the spice | 220 |
| 3 rock | Sandstone Cracks | buildable rock | 150 |
| 4 rough | Rock Boulder Cracked | the rock the original draws broken (rims, infantry-only rock) | 130 |
| 5 cliff | Cliff Side | cliff faces (two vertical projections) | 104 |
| 6 concrete | Dirty Concrete | the slabs | 96 |

Per layer three block-compressed, mip-mapped `.d2kt` files, uploaded as they are into three texture arrays
(`render3d/photo_terrain.*`, loaded on the first Reimagined frame that wants them, ~0.4 s): colour (BC1), normal x / y
(BC5), and occlusion / roughness / height (BC1). 78 MB of GPU memory; a device without BC textures decodes them to
RGBA8 from the second mip on. The scales are larger than life on purpose (a 2 m scan over 3-5 cells): at an RTS
camera's distance a true-scale scan is one flat colour; these keep cracks, stones and ripples a few pixels wide at the
default zoom and real grain zoomed in. `D2K_PHOTO_SCALE="s0,...,s6"` overrides them, `D2K_PHOTO_LOOK="share,normal,
sheen"` the scans' share in the colour, the normal strength and the sun sheen, `D2K_PHOTO_PACK=<dir>` the folder.

**Shader** (`terrain3_fs`: `photoTap`, `photoAdd`, the photo block of `reimagine`, `reimCliff`; HLSL twin in
`shaders.hlsl`; `F3U::photo`; texture slots 9-11):
- *The palette stays.* A scan gives `colour / its mean colour` (the mean is in the file's header), multiplied into the
  colour the terrain had: the colour lock, the Reimagined / graded palette, the original's tone levels on broken
  rock, the spice. Only 55 % of the scan's own hue differences are kept. The old 1K scans still give that colour and
  the height blend between materials, but 70 % of their own light and dark and 75 % of their normals are taken out
  (`calm`), so the detail is the photograph's alone. Small gains keep the palette's brightness (rock +20 %, sand
  +5-10 %, concrete +22 %: the scans' cavities and rougher normals take light away) and broad warm / cool patches keep a
  whole plateau from being one flat brown. Mean picture brightness against the procedural ground: within 1-4 %.
- *What replaces what*: the procedural wind ripples, pebble dots and grain on sand -> the sand scan, the rippled scan
  on dune cells, and the stony scan shown **by its own height**: everywhere its tallest stones lie strewn over the
  fine sand (27 % cover), in noise patches / along the foot of rock / under the spice nearly all of it; the rock's
  noise-contour cracks -> the cracked sandstone scan; the strata bands on top-down faces -> the fractured rock scan;
  the procedural `sandstone()` of the mesh's cliff faces -> the layered sandstone scan projected on the two vertical
  axes (strata horizontal, nothing stretched down a face) in the same ochre, with its own normal and cavity light;
  the slabs keep `concreteSlab3` (seams, stains, sand over the edges) and take the concrete scan's grain.
- *Spice stays procedural* (the organic field, rust granules, mounds, thick darker than thin): under it only the
  stony scan's grain shows, without its colour.
- *No visible repeat*: (1) the converter flattens every scan's large-scale brightness (what is larger than a sixth
  of the scan), so a repeat has no blotch to recognise; (2) `photoTap` switches between offset copies of the scan by
  a low-frequency noise (as `sampleTiled`; two copies are read only inside a transition, so most pixels cost one tap
  per texture); (3) a second, 3.4 x larger and turned copy of the colour modulates the first - detail that survives
  zooming out. Checked at zoom 0.55-3.
- *Normals, occlusion, roughness*: the scans' normals light the ripples, cracks and strata (strength per layer); their
  occlusion (rescaled by the converter so open surface = 1) goes into the cavity light; `1 - roughness` gives a
  faint sheen of the low sun on smoother rock (`photo[0].w`).
- With the calm photographed rock the guide's 8-bit height steps showed as contour lines under the low sun (they were
  hidden in the procedural mottle): relief slopes under 0.2 px / px are left to the mesh in photo mode.

Track marks, scorch marks, contact blots and the placement ring are decals over the terrain and unchanged; the ground
clutter and the loose stones keep their palette. The world beyond the map draws through the same shader with the same
textures, so the land out there matches.

**Cost** (this Mac, 1280 x 800, Debug build, Modern lighting + HDR, `D2K_GPU_TIMING=1 D2K_PHOTO_AB=1`: on / off in
alternate 30-frame blocks of one run): A5V1 base 5.70 ms with, 5.80 ms without; 2PLAY1 zoom 0.6 5.44 / 5.70 ms; at
2560 x 1600 12.98 / 13.35 ms - not slower (the procedural pebbles and sandstone it replaces cost a little more than
the taps do).

**Check**: `./build/d2k --map 2PLAY1.MAP --skirmish --graphics 3d --reimagined on --terrain3d faithful --effects
modern --lighting modern --hdr on --reveal --screenshot out.bmp` (sand, rock, spice, cliffs; `--zoom 3 --at 12 14`
close up, `--zoom 0.55` wide, `--photo-terrain off` for the procedural ground), `--map A5V1.MAP` / `O7V1.MAP` (bases
on rock, slabs), `--map H5V1.MAP` (the other tileset).

**Not done / known**: the cliff scan is softer than the ground at close zoom (104 px per repeat over faces up to 70 px
tall); the stony scan carries a little dark organic debris (its darkest values are lifted); the plateau's large mesh
facets show as faint straight tone edges on the calmer rock; the scans' roughness is used only for the sun sheen;
Reimagined with the photo terrain off differs from the previous build in a handful of pixels by 1 / 255 (the shader
was recompiled; Original, Enhanced and 3D without Reimagined are byte-identical).

### Ground cache (Reimagined, 2026-12-22)

What the ground looks like - materials, scans, spice, concrete, roads - depends on the place only, but `terrain3_fs` worked it out for
every pixel of every frame: half of the graphics chip's time (docs/performance.md, change 14). Now it is drawn once into square tiles seen
from above, and each frame only lights them. Same picture, no option in the menus: `settings.ini groundCache=auto|on|off` (auto = on;
Android too since `soft`, 2026-12-23); `D2K_GROUND_CACHE=0|1` wins. 3D Classic, the Designed styles and Enhanced's baked ground do
not use it.

**Tiles** (`render3d/ground_tiles.hpp`, no SDL, tested by `ground_tiles_test`). A tile has 256 x 256 texels and a border of 8 for the filter.
On level l it has 2^(l / 2) texels per world px (l = -6 .. 8). A pixel reads the level that has at least one texel per pixel at its depth, so
a tilted view shows bands of two to four levels, and they follow the zoom. A small page texture (64 x 64 entries per level, repeating) says in
which slot a tile is; the slot nobody has asked for the longest is used again.

**What a tile holds**, 5 bytes per texel in two texture arrays with one layer per tile: at full size (RGB10A2) the brightness, the normal and
where open sand is (for the sand drift); at half size (RGBA8) the colour as two ratios to the brightness, the gloss, and the spice's glow or
the cavity light on slopes.

**Baking** (`render3d/ground_cache.*`, in the frame's own command buffer before the shadow map). `groundbake_fs` draws the ground's mesh from
above into two float textures (8 tiles in one pass), `groundpack_fs` sharpens it slightly, because the picture filters it once more (measured
per level so that the detail stays that of the old picture; Quality: Low, without an anisotropic filter, was always softer and gets softer
tiles; a device without that filter - Direct3D 12 - at any quality reads the scans still softer) and packs it, and it is copied into the slots. Per frame about 0.2 texels per pixel of the picture, 4 to 12 tiles. First what changed, then what
is in view and missing, from the middle outwards, then what the camera will see a quarter of a second later.

**Nothing is ever missing or blurred.** The ground is drawn in blocks of 8 x 8 cells (`Terrain::blockRange`, `Surround::blocks`). A block
whose tiles are not all there is drawn by `terrain3_fs` as before, only slower. After a jump of the camera that is all of them, for a few
frames. While the minimap is dragged about nothing is baked at all.

**On phones, tablets and TV boxes (`GroundTiles::Params::soft`, 2026-12-23).** There "only slower" was half a second per frame: on an
iPhone 16 Pro Max the direct ground costs about 30 times what the tiles cost, so every pinch froze the game. With `soft` the base of
the view is always there: the tiles two to five levels coarser (every fourth level: -6, -2, 2, 6), baked at once whatever the budget
says, and `ground_fs` reads them when nothing better is there. The ground is soft for some frames instead; 6 tiles per frame at most.
`D2K_GROUND_SOFT=0|1` wins. There "3D resolution: Auto" also starts with half the pixel budget and aims at 60 fps.

The minimap's ground picture (`Renderer3D::drawRadarTerrain`) is drawn by the same slow shader. Only the 8 x 8 cell blocks that changed are
drawn again (`markRadar`), on these devices two per frame and the first picture in parts of four (the minimap shows its tiles until it is
complete): the whole map at once took 550 ms on the iPhone. The depth pre-pass draws only the ground blocks in view (`GroundCache::inView`;
`D2K_DEPTH_SKIP` leaves parts of that pass out).

**What stays live**: the shadow map, the sun and the sky, ambient occlusion, point lights, sand drift, dust haze, the shroud, fog, the tint
beyond the map; the sandstone of steep cliffs (`reimCliff`: seen from above there would be too few texels), bridges, and the sand the worm
lifts. The baked relief of the spice knows the direction of the sun: when that has moved by 2 degrees the tiles are baked again, one per frame.

**Changes.** `DesignedTerrain::update` names the cells whose look changed (spice, blooms, concrete, buildings, walls) and `Terrain::takeChanges`
the places whose height did (foundations, spice relief). There the tiles in view are baked again first, the old picture stays until then,
and the mirror image beyond the map's edge follows. A rebuilt terrain (a scripted bridge, another map) and another look (photo terrain,
grade, the world beyond the map) start from nothing.

**Memory.** One tile is 0.35 MB. The pool starts with about as many tiles as the view needs (1920 x 1080: 118 tiles, 42 MB) and grows by half when a view
needs more for ten frames, which happens with a low camera; at most 384 tiles (136 MB), 256 with less than 12 GB of memory and 128 with less
than 6 GB. When that is too few the picture gets fewer texels per pixel until it fits. Without memory for it the ground is drawn as before.

**Checks.** `D2K_MODEL_TEST=direct-ground D2K_MODEL_AB=1`: every second frame the old way (`tools/perf/measure.py --ab direct-ground`).
`D2K_GROUND_SYNC=1` bakes everything in view at once, `=2` everything anew in every frame: two recordings of the same scene with 1 and with 2
must be equal, else something changed and was not baked again. `D2K_GROUND_TILES=N` fixes the size of the pool, `D2K_GROUND_LOOK` tunes the look.
`D2K_FRAME_LOG` has `groundBaked`, `groundWanted` and `groundBias` (1 = full sharpness).

### Ambient occlusion (Reimagined, 2026-11-18)

The other half of the same audit round (gap 4, "SSAO only later"): objects lacked the soft darkening in corners and
under overhangs that makes them sit on the ground. Now the 3D view has screen-space ambient occlusion: dark creases
where a building meets the ground and between its parts, under tank hulls, in cliff crevices and between rocks.

Options → Graphics → 3D and the in-game options in 3D: **Ambient occlusion** (`settings.ini ambientOcclusion=on|off`,
default on; `--ambient-occlusion on|off`; env `D2K_SSAO_OFF=1`). Reimagined terrain only; render only, not part of a
preset. Off = no pass, no texture, the shaders' occlusion term is exactly 1.

**Passes** (`render3d/ssao.*`, `ssao_msl.hpp`; `Renderer3D::render` before the scene pass):
1. *Depth pre-pass*, half resolution: terrain, loose stones and every model through their depth-only pipelines
   (the shadow map's, but **without its slope bias** - terrain, stones and models alike) from the camera into a
   sampleable depth texture. (Fix 2026-11-18, the owner's "flickering blotches" on rock at a low tilt: the terrain
   and the stones were drawn with the shadow map's slope-scaled bias, which pushes each triangle back by its own
   screen-space depth slope - neighbouring triangles of bumpy rock got depth steps that the taps read as occluders:
   dark seams along the mesh's triangle edges and blotches on broken rock / slabs, changing shape whenever the
   camera moved because the slopes are the camera's.)
2. *Occlusion* (`ssao_fs`, a full-screen triangle with `fxc_vs`): per pixel the view-space position and normal from
   the depth's own differences (the nearer neighbour on each axis, so no normal buffer), then 10 taps on a rotated
   spiral within 14 world px on the screen. A tap counts by how high it stands above the pixel's tangent plane (the
   sine of its elevation, minus a 0.16 bias that ignores gentle slopes), fading out with its distance in space over
   a 48 px **reach** - the roof two storeys above the foot of a wall still counts, nothing far in front or behind
   does, so a unit gets no halo on the ground beyond it. Zoomed so far out that the radius is under a pixel: none.
3. *Blur* (`ssaoblur_fs`): 5 x 5, weighted by depth with a tolerance that follows the tilted ground's own depth
   slope: the rotation's noise goes, edges stay.

**Use**: `PointLightsU::ssao` (the block every lit shader already has: xy = pixel -> uv, z = strength 1) and one
more texture slot in `terrain3_fs` (12), `rock_fs` (3), `model_fs` (3) and `model_pbr_fs` (5); `ssaoAt()` /
`SSAO_AT`. It scales the **sky light only** - the sun's term is untouched, so sunlit faces keep their brightness and
the creases deepen most in shadow. No double darkening: on the terrain the darker of it and the Realistic grade's
building occlusion (`min`, the same crease), on rocks the darker of it and their own baked value, on PBR models times
the baked map (fine cavities times broad ones), and the blot under each ground unit is drawn at 55 % while the
occlusion is on. The sprites of types without a model, the clutter and the particles do not take it.

**Stronger on the models (0.0.4, owner 2026-11-24 from a YouTube comment "add AO to all units to make the shapes
stand out").** Before, the models got only the sky-light share above, so their sunlit faces - most of a model - barely
changed (~1.5/255), and the buildings got nothing at all: the redesign buildings' textured body carries an emissive
map, so it is loaded as a pre-lit part (`model_gltf.cpp` `lit` 0.35: the baked atlas holds the light, model_fs's
flat branch only tints it by the time of day) and never reached the lit code. Now:
- *A crease term* (the occlusion texture's **green**, R8G8 now; `ssao_fs`): the same taps at a small scale - 6 taps
  within 5 world px, an occluder counting within 10 px, strength 3 - computed in the same pass, blurred with the red
  one. It finds the creases between a model's parts, under a turret, between hull and tracks, a building's recesses
  and pipes; zoomed out until its radius is under a half-resolution pixel it fades out like the broad one.
- *The models' use* (`ssaoModelAt` / `SSAO_MODEL`, model_fs + model_pbr_fs): the sky light x broad x crease (strength
  `ssao.z` = 1, as before plus the crease); the **sun's light x mix(1, crease x mix(1, broad, 0.3), 0.6)**
  (`PointLightsU::ssao[3]`). The sun gets mostly the crease term: the broad one also falls over whole sloped roofs (the
  barracks' arches went uniformly grey with it at full share), so only 30 % of it reaches the sun term. The pre-lit
  parts (the buildings' bodies, flat-shaded skin) take the sun share too, their texture standing for the sun.
- The ground, rocks and spice keep reading the red channel only (`ssaoAt`): unchanged. Off = no pass, and the
  models' factors are exactly 1, as before. 3D Classic (tile terrain, Reimagined off) and Original never run it.

Candidates shown to the owner (T7 `OpenD2K-work/0.0.4/ao/`: H5V1 with `D2K_VFX_DEMO=base-units`, day and dusk, normal
zoom / zoom 2 / ~4x, each off | today | new | stronger, plus 1:1 details): **new** (default: sun 0.6, crease strength 3)
and **stronger** (`D2K_SSAO=14,4.5,0.16,1,48,0.85,5,4.5,10`: deeper, the barracks' roofs start to look grimy). Mean
change against AO off on the ~4x view (day): today 5.4/255, new 7.5, stronger 9.1; on the models alone new vs today
~3/255 mean, up to ~32 at the 99th percentile. Not done: (c) baked AO in the generated models (Blender) - not needed.

**Sun shadows**: the contact-hardening filter asked for with this already exists on the terrain (`shadowSoft`,
"Reimagined": the penumbra grows with the distance to the caster); the models' own 3 x 3 PCF is unchanged.

**Cost** (this Mac, 1280 x 800, Debug build, Modern lighting + HDR, `D2K_GPU_TIMING=1 D2K_SSAO_AB=1`): A5V1 base
+0.35 ms (5.52 ms with, 5.17 without), 2PLAY1 zoom 0.6 +0.17 ms, the big-fight demo at zoom 2 +0.23 ms; at 2560 x 1600
(A5V1) +0.74 ms. Most of it is the depth pre-pass's geometry; the two
full-screen passes run over a quarter of the pixels. The crease term (0.0.4) adds ~0.05 ms (H5V1 base-units demo,
1280 x 800, `D2K_SSAO_AB=1`: zoom 2 +0.14 -> +0.20 ms, normal zoom +0.16 -> +0.14 ms, i.e. within the noise).
`D2K_SSAO="radius,strength,bias,share,reach,sun,crease radius,crease strength,crease reach"` overrides the numbers
(tuning; defaults 14,4.5,0.16,1,48,0.6,5,3,10; trailing ones may be left out; `...,0,0` = the look before 0.0.4).

**Check**: `./build/d2k --map A5V1.MAP --graphics 3d --reimagined on --terrain3d faithful --effects modern --lighting
modern --hdr on --reveal --zoom 2 --screenshot out.bmp` with and without `--ambient-occlusion off`. The models:
`D2K_VFX_DEMO=base-units D2K_VFX_DEMO_SITE=6,8 ./build/d2k --map H5V1.MAP --graphics-preset 3d --reveal --vfx-demo
--frames 3 --at 9 10 --zoom 4 --screenshot out.bmp` (a base and a parked group: tanks, harvester, quad, devastator).

**Not done / known**: half resolution, so a crease's edge is 2 px coarse (visible only on flat colour, zoomed in);
only what the camera sees occludes - the ground behind a building (north of it) gets its crease from the building
occlusion, not from this; small relief on broken rock gets short horizontal shadows (slopes facing away from the
camera); no temporal filter (none needed at 10 taps + blur, and nothing to ghost).

### Spice fields in 3D (Reimagined, 2026-11-18)

Gap 3 of the audit against the *Defcon Zero* trailers (docs/reimagined-audit.md): the spice was a flat cinnamon stain
on the ground, where Defcon's resource field is three-dimensional (lit chunks with cast shadows, the harvester sitting
in it). Melange is spice sand, so the field is built from **drifts, mounds and clumps, not crystals**. Reimagined
terrain only (3D terrain: Faithful + Reimagined); Original, Enhanced, Designed, plain Faithful and Reimagined off are
unchanged (byte-identical against the previous build). No new setting: the clumps belong to **Ground detail** (Off =
no clumps, Sparse = half of them), and the relief stays at every Ground detail.

**1. Relief in the mesh** (`Terrain::spiceRelief`, `terrain.cpp`). The Reimagined heightfield (4 px grid) adds the
spice's height to the natural one. Per cell it reads the *presence* (the amount up to thin spice: 2 of 7) and the
*richness* (what lies above thin: thick spice 1, blooms up to 1.25), sampled bilinearly between the cell centres:
- an envelope that is 0 where the presence drops to half - on the border between a spice cell and a bare one, so the
  cells beside a field never move (the clutter there keeps its height) - and fades out within ~24 px of the map's edge
  (the world beyond mirrors the edge and draws no spice);
- inside it a low base layer (0.6 px + 1 px x richness), soft mounds (~34 px, 0.8 + 2.6 px x richness) and wind drifts
  across the sand ripples' wind (0.8, 0.6): crests ~30 px apart, a long windward rise and a short lee slope, 0.5 +
  1.4 px x richness. Thin spice is ~2 px at most, thick ~7 px, a bloom ~8.5 px.
- the quads that carry spice relief are drawn at 4 px (`Terrain::quadWantsFine`: before, only tall relief was), so the
  drawn surface is the one `Terrain::height` returns. Units, the harvester's wheels, track marks, contact blots and
  the clumps all stand on it; picking reads the same mesh.
- *Harvesting*: the renderer's existing ~2.5 Hz spice check (`Terrain::refreshSpice`) recomputes only the changed
  cells (grouped in 8 x 8 cell blocks: two harvesters far apart are two small boxes): heights one cell round a change
  plus the foundations, normals and the baked sun visibility down-sun as far as the shadow march reaches. Only those
  vertex rows are uploaded (`Terrain::dirtyRows`, a partial upload in `Renderer3D::render`); a bloom's new relief on
  coarse quads rebuilds the index buffer (`Terrain::indexGen`). The natural height without the spice is kept per
  vertex (`hBase_`, 1 MB on a 64 x 64 map), so no guide is needed after the build.

**2. Fine relief in the shader** (`terrain3_fs`, after `reimagine()`; `spiceRelH`, MSL + HLSL): small drifts across
the wind (crests ~10 px apart) and crumbly lumps, up to ~1 px on thick spice, fading out when a world px is under ~1/3
of a screen px. Its normal is taken from three taps, and two taps towards the sun test whether the relief rises above
the sun's ray (30 degrees): those points lose up to 55 % of their light (self-shadow on the lee of each crumb). The
mesh's mounds and drifts are lit by the mesh normal and cast into the sun shadow map like any terrain.

**3. Ragged edge** (`terrain3_fs`, Reimagined only): beyond the field's noisy cover, stray specks and small patches of
spice on the sand (round spots of 7 px cells, in noise patches, where the presence is just above 0).

**4. Clumps** (`GroundClutter::placeSpice` / `refreshSpice`, `ground_clutter.*`): instanced low lumps, flat crusts and
small drifts in the spice's colour, drawn with the clutter's pipeline and shaders (no shader change).
- *Meshes and texture are procedural* (`GroundClutter::addSpicePieces`, no assets, so they also appear without the
  clutter pack): a polar grid with an irregular outline; the lump a heap of two or three lobes with every vertex a
  little up or down (two shapes, 0.34 / 0.3 of their width tall, LOD 0 / 1: 70 / 18 triangles), the crust a flat cake
  (0.13, 60 / 18), the drift a little dune long across the wind with a short lee side (0.24, 84 / 24). A 512 px grey
  grain layer (large pale grains and dark pores: a clump shows the whole layer) in the clutter's texture array, tinted
  to rust / cinnamon a little darker than the spice ground: (0.64, 0.33, 0.17) with the Realistic grade, (0.74, 0.37,
  0.16) without.
- *Placement* per cell from hashes of its coordinates (never the game's RNG): on a spice cell of amount a, ~0.8 P +
  1.7 R clusters (P presence, R richness; thin 0-1, thick 2-3) - a main lump, crust or drift with 1-4 crumbs round it -
  drifts turned with the wind, taller and darker where it is thick; on a bare sand cell next to a field, now and then a
  small stray towards the spice. Every clump stays under `kPassableMaxHeight` (units drive through spice), follows the
  ground's slope and is bedded about a third of its height in the spice (its darker foot hidden).
- *Per chunk* (8 x 8 cells): each chunk keeps its own instance list and height range. On the spice check the chunks
  round every cell whose amount changed (its strays lie on the neighbours) are placed again - a harvested cell's
  clumps get fewer and lower and are gone at 0, a bloom brings new ones. 0.03-0.06 ms per chunk.
- *Bounded*: at most 640 per chunk and 24 000 per map (2PLAY1: ~2900; Sparse halves it). Drawn from 0.6 screen px per
  world px, casting into the sun shadow map from 1.2; hidden on buildings, walls, concrete and footprints (not on spice,
  unlike the rest of the clutter); LOD 1 below 2 screen px per world px as the clutter.

**Cost** (this Mac, 1280 x 800, Debug build, Modern lighting + HDR, `D2K_GPU_TIMING=1`): GPU time was noisy because other agents' GPU jobs ran on the machine. Back-to-back runs of dev and the new build over the 2PLAY1 field gave 5.0-5.2 ms against 4.5-5.7 ms at zoom 1, and 2.8-4.2 ms against 3.6-5.8 ms at zoom 3: within the spread, no clear cost. The clutter A/B in one run (`D2K_CLUTTER_AB=1`: rocks and clumps together) measured +0.16 ms at zoom 1 (LOD 1, 1360 pieces drawn) and -0.04 ms at zoom 3 (noise). The shader's fine relief adds 5 noise evaluations on spice pixels only. The mesh gains ~53k triangles for the fine spice quads (2PLAY1: 303k -> 356k), and the terrain build takes ~90 ms longer (Debug). CPU: re-placing a chunk takes 0.03-0.06 ms; a relief refresh covers one box per changed 8 x 8 block and uploads only those vertex rows, at the 2.5 Hz check. Nothing is allocated per frame (the chunk lists keep their capacity).

**Check**: `D2K_VFX_DEMO=harvest ./build/d2k --map 2PLAY1.MAP --skirmish --graphics 3d --reimagined on --terrain3d
faithful --lighting modern --hdr on --reveal --vfx-demo --at 10 9 --zoom 2.2 --frames 300 --screenshot out.bmp`
(harvesters in a field; `--frames 2500` after harvesting; `--zoom 3 --at 8 9` close up; `--ground-detail off`: the
relief without the clumps); `D2K_VFX_DEMO=bloom` for blooms. `D2K_SPLAT_LOG=1` logs every re-placed chunk and the
relief refresh.

**Not done / known**: the clumps are lit by the clutter shader, so their foot gets its contact darkening (hidden
mostly by bedding them in); the fine relief's self-shadow is an occlusion of all light, not only the sun's; the mesh's
spice relief changes in steps of the game's amount (thick -> thin -> gone: two visible steps per cell), refreshed at
2.5 Hz; the ragged strays are drawn by the shader and the clump strays by hash, so they do not line up; the harvester
model's flat underside may clip the top of a tall mound on thick spice (its wheels follow `Terrain::height`).

### Modern effects in 3D

`Settings::effects` applies as in 2D: the session advances the same `render::Effects`
(`MapRenderer::updateEffects`, emitter culling with a ground rectangle twice the 2D view) and
`Renderer3D::addEffects` draws its primitives in world space through the bridge in
`effects.hpp` (`particles()`, `treads()`, `lights()`, `particleLook`, `texRect`...):
particles = camera-facing quads at their height above the terrain (alpha / additive / Light =
`dst * (1 + src)` pipelines; sparks stretched along their projected velocity; depth like the
sprites, flat-ground estimate), track marks = lit relief strips ("Track marks" below), ground marks (scorch, wreck hulks,
shockwave / dust rings, ruins) = terrain quads, screen shake = an offset of the look-at point after
the camera easing, the vignette / warm grade over the composite. With Modern effects the original
explosion / muzzle / projectile sprites are skipped (`Effects::replacesExplosion` / `replacesBullet`).
Classic = none of it. With 3D models, effects that leave a part of a model (the refinery's flue tops)
use the model's anchor points instead of their 2D offsets (docs/3d-models.md "Anchors").

### Ground marks on slopes (2026-11-19)

Owner report: a wrecked tank's scorch "floats in the air" beside a rock edge. Every ground mark used to be one quad
whose four corners sat on the terrain: a scorch ~50-110 px wide (2-3 tiles) spanned a slope, a bump or a cliff edge
as a single plane, so where the ground fell away under it the mark hung in the air (and where the ground rose it was
buried). `D2K_FX_MARK_LOG=1` measured up to 41 px between the ground and the corner plane next to an H5V1 spire.
Now ground marks follow the terrain: the mark's square is split into an n x n grid (cells about two terrain steps
wide, n <= 8) with heights sampled per grid point, and stays one quad where the ground under it is within 0.5 px of
its corner plane (flat ground draws as before).
- Cinematic marks (scorch / crater, shock ring, ground dust shadow): `CinematicFx::emitGroundMark` emits one
  instance per cell with its own corner heights, measured each frame at the size drawn now (a ring grows; the old
  `Part::ch` were measured at the final size); `extra.y = n * 256 + row * 16 + column` tells `fx_vs` which part of
  the mark (q range) the instance is.
- Renderer decals (`decalTex` on the terrain, `groundQuad`: Modern effects' building scorch / rubble / rings,
  crater decals, contact blots): `Renderer3D::pushGroundInst`, the same grid with sub-rects of the uv.
- Marks never climb walls: per grid point `Terrain::markFade` = smoothstep(0.55, 0.85, the normal's up component)
  x (1 - smoothstep(4, 8, ground height - the centre's height)), so a crater at a spire's foot leaves soot at the
  base only, not a blackened face. Cinematic marks pack it into the corner floats (height in 1/4 px + fade x 0.99
  as the fraction; `fx_vs` scales the alpha); renderer decals use `Inst::ka`. Scorch / craters / Modern ground
  marks fade; contact blots, unit shadows and selection rings (`decalTex`) do not. A fade inside a mark forces
  the grid even on flat ground.
- `D2K_MARK_GRID=0`: one quad per mark as before (comparison).

### Track marks (2026-11-17)

The vehicles' trails are imprints in the sand, not paint (`render3d/track_marks.*`,
`Renderer3D::addTrackMarks`; Modern effects, every 3D look):
- **Trails, not stamps.** `render::Effects` records each ground vehicle's trail as linked nodes
  (`Effects::Tread`: drawn position + hull heading, the px driven and the heading turned along the trail,
  ground softness, unit type): one every 4 px driven or ~7 degrees turned, in a ring of 8192 near the view
  (the view + 512 px). Each node points at the one before it (`prev` serial), so the 3D view joins them into
  continuous strips that bend with the drawn path (Smooth driving's curves included); a vehicle turning on
  the spot lays nodes with only the heading changed: its bands sweep arcs, drawn with the smeared "scuff"
  pattern (a scuffed ring when it turns round).
- **Per vehicle bands.** One strip per track / tyre band: from the model's running gear
  (`DriveGear::contacts`: ground wheels and track loops, model_drive.hpp; a glTF's skeleton `wheel*` nodes
  that touch the ground, not the harvester's drum), overlapping contacts merged per side, mirror pairs made
  equal, track belts 50 % wider than the links found. Without a model: a table by unit name
  (`fallbackTrackContact`). `D2K_TRACK_LOG=1` logs the bands per type. Patterns: tracks = a flat floor with
  grouser ridges (4 per period), small tyres = chevron lugs (trike / raider: three bands), wide tyres =
  rounded floor with broad diagonal lugs (harvester: its two rows of balloon tyres, MCV, quad).
- **Lit as depressions.** The relief texture (one column per pattern, one period high, mipmapped,
  repeating along the trail) holds a normal map (groove walls, grousers / lugs, a raised berm of pushed sand
  along both edges), a tone (pressed sand a little darker, the berm lighter) and a ragged coverage edge. It is
  drawn with the `kRelief` pipe: blend `dst * 2 * src`, sprite_fs mode 3 shades the normal by this frame's
  sun (passed per strip in its own frame in the vertex colour) relative to flat ground, with the terrain's
  ambient / sun split and the sun shadow map - so the wall facing the sun is lit, the other in shade, and
  the marks follow the time of day. 0.5 = the ground unchanged, so the sand's own colour shows through.
- **Where.** Ground softness per node is bilinear over the cell centres: sand / dunes / spice 1, rock and
  concrete 0. A trail fades out over a sand edge, ends on rock, and starts afresh (fading in) on the next
  sand; nothing on rock or concrete.
- **Fading.** Full for ~11 s, gone at 45 s (smooth); a trail's first node eases in; when the ring is about to
  reuse a node, the oldest fade early (many vehicles). Each node wanders a little (lateral line, width) so
  long straight runs are not ruler lines.
- 2D (Enhanced) keeps its tread stamps (the `stamp` nodes: tracked vehicles on sand, 9 s).

### Atmosphere: dust haze, vehicle dust, placement dust, aerial haze (Reimagined, 2026-11-17 / 18)

Not original, render only, Reimagined only (Original, Enhanced 2D and the plain 3D are byte-identical to before: checked
with one-frame screenshots of H5V1 against the previous build). After the *Defcon Zero* trailers (a bright desert that
looks alive). Settings, both on by default and not part of a preset (Options -> Graphics -> 3D, and in game next to
Ground detail in 3D): **Dust haze** (settings.ini `dustHaze` on|off, `--dust-haze on|off`, env `D2K_HAZE_OFF=1`) and
**Ground dust** (vehicle dust trails + placement dust ring; settings.ini `groundDust` on|off, `--ground-dust on|off`,
env `D2K_GROUND_DUST_OFF=1`; needs Modern effects, scaled by Effects intensity: Clean 0.6, Balanced 0.8, Cinematic 1).
One wind for everything: `CinematicFx::kWindX/kWindZ` (13, -6 px/s: east-north-east) - smoke and dust drift with it,
the haze veils move along it.

**Dust haze** (replaces the round-1 cloud shadows of `terrain3_fs`: Arrakis has a cloudless sky). Wind-blown dust high
up: broad soft veils, long along the wind (~950 px) and narrow across it (~250 px, meandering), drifting with the wind
at `kHazeSpeed` = 15 world px per game second (game time: frozen while paused, so screenshots repeat). Under a veil the
light is dimmed by up to ~14 % and warmed towards sand (multiplier (0.92, 0.86, 0.75) at the core, soft edges, ~40 % of
the map under some haze at any time). At night (the time of day's lamps on) half as strong.
- One procedural function of the world position + the drift, `dustHaze` (MSL `lights_msl.hpp`, HLSL top of
  `shaders.hlsl`): three octaves of value noise in wind-aligned coordinates, a smoothstep of the sum. Its parameters
  ride in the point light block every lit shader already binds (`PointLightsU::haze`: wind direction xy, px drifted,
  strength; the block grew 96 -> 112 bytes), so terrain (`terrain_fs`, `terrain2_fs`, `terrain3_fs`), rock meshes
  (`rock_fs`), ground clutter (`clutter_fs`), models (`model_fs`, `model_pbr_fs`) and billboards (`sprite_fs`, at
  the sprite's ground point) all pass under the same veil. Strength 0 (off, every non-Reimagined view, the 2D
  terrain bake) returns before any noise.
- Cost: ~16 hashes per lit fragment while on.

**Vehicle dust trails** (`CinematicFx::vehicleDust` / `trailDust`; they replace the earlier single-puff trail). For
every tracked ground vehicle (`Effects::unitVisual`: no infantry, no flyers) from its drawn position (tick
interpolation and Smooth driving's curves included): an eased speed (px/s) and heading of motion; two plumes from
the rear corners (one per track side, alternating), thrown back a little, rising, growing from ~5 to 26-34 px x speed
and drifting with the wind; they hang and settle for 2.5-3.5 s (x 0.9-1.04 with speed: ~2.3-3.6 s), thinning out over
the last ~78 % of their life (fade + edge erosion), so a trail dissolves instead of popping. Speed factor = speed / 40 px/s
(0.25 .. 1.4): faster = more puffs per px, bigger, denser (a harvester ~17 px/s leaves a thin trail, a trike
~52 px/s a thick plume). Ground softness bilinear over the cell centres like the track marks: sand / dunes / spice
full, rock a faint grey grit (x 0.2), none on concrete slabs. Not thinned by the busy budget (Effects intensity
scales it directly); the particle pool (`kMaxParticles`) and `load()` bound it.

**Ground dust colour, light and shadow** (round 2, 2026-11-18; all under Ground dust - other puffs are unchanged).
- Colour by ground (`CinematicFx::dustTint`, sampled at spawn: the trail at the vehicle's rear, the ring at each
  puff's edge point): bilinear over the cell centres of three airborne-dust albedos - spice / spice fields
  (0.94, 0.6, 0.36) orange-rust (thin spice partly sand: weight = amount / 2), sand / dunes (0.95, 0.84, 0.65) warm
  sand, rock / concrete edges (0.74, 0.68, 0.6) grey-brown grit; 12 % paler at the end of a puff's life. Lighter and a
  little less saturated than the lit ground, as dust in the air is.
- Plume lighting (`fx_fs`, a `Part::dust` weight sent as `corners.x` of a puff instance, 0 for every other puff):
  the same sun, sky and self-shadow inputs as the other puffs, but sun-weighted - `pow(N.L * 0.6 + 0.4, 1.5)` times the
  self-shadow (85 % of it at full density), less of the flat fill of thin parts (0.08 instead of 0.3), sky light
  0.5 .. 1.0 from underside to top; the sun term warmed (1.08, 1, 0.88), the sky term cooled (0.94, 0.97, 1.04). The
  sunlit top / sun side come out brighter than the ground, the underside and the side away from the sun darker and a
  little cooler, never black.
- Soft shadow: for every visible ground-dust puff `prepare()` adds one extra instance (mode 6, `kShadow`; not a stored
  particle, the pool is unchanged) drawn with the ground marks in the scene pass: a ragged soft dark blob lying on the
  terrain (corner heights like the scorch marks), where the sun ray through the puff's upper part (height + 0.3 x
  size) meets the ground - so it peeks out on the side away from the sun instead of hiding under the puff - 1.15 x the
  puff's size (wider the higher it hangs), alpha = puff alpha x 0.6 (at most 0.4), fainter with height, faded by the
  fog. Premultiplied black: it only darkens the ground. Not drawn with the sun below ~3 degrees.
  **stormedge (2026-12-19; owner recording 2026-12-19: large black blotches all over a battle)**: the shadows stacked
  (hundreds of trail puffs at up to 0.4 each) into black blots, and each was a grid of up to 8 x 8 instances with 81
  terrain look-ups a frame. Now (`CinematicFx::dustShadows`, before the draw order): alpha x 0.25 (at most 0.1),
  fainter with height (/ (1 + h / 40)), its own fade gone by 60 % of the puff's life; the summed alpha is capped per
  area (bilinear splat into a 32 px world grid, every shadow where the sum passes 0.16 scaled by 0.16 / sum - order
  independent and continuous as puffs move, so nothing pops); past 320 shadows a stable hash of the puff's spawn number
  keeps a share, fading over a 15 % margin; at most a 3 x 3 grid each on uneven ground; the shader's blob is softer
  (noise contrast 0.6 instead of 1.6). Bigfight (H5V1 `--reveal --at 30 30`, zoom 1, tilt 40, 1280 x 800, Debug, 900
  frames, `D2K_FX_STATS=1` now also prints the dust shadows and `prepare()`'s CPU time): scene-pass instances
  3300 .. 6100 -> 740 .. 1420, `prepare()` 3.1 .. 4.5 ms -> 1.2 .. 1.8 ms CPU, frame avg 16.0 -> 14.3 ms.
- Cost: one more instance per dust puff in the same draw call (2 noise samples per pixel of a ground blob), 5 terrain
  height lookups per dust puff per frame on the CPU; no allocations (the instance array and the order list are the
  ones that already grow to the frame's size).

**Placement dust ring** (`CinematicFx::placementRings` / `placementRing`). Render-side detection, nothing in src/game:
every building slot is remembered with its `timeAdded`; a slot first seen (or holding a new building) with its
build-up just started (`kBuildup`, counter <= 12) raises a short ring: low dust rolling out of the footprint edges
(the solid cells' box), a few slower billows at the corners, a faint ground ring; it rolls out in ~1 s, then hangs and settles (ring puffs 1.8-2.8 s, billows 2.4-3.4 s, coloured by
the ground at their edge point, lit and shadowed like the trails).
The buildings standing when a world is first seen (mission start, a load, a restart) raise none. An MCV deploying is
a new construction yard, so it gets one too. With Building placement: Drop-in the landing raises its own dust
(`dropIn`), so no ring there. Check: `D2K_RING_DEMO=<s>` rings every building in view every s effect seconds, e.g.
`D2K_RING_DEMO=2 D2K_BUILDUP=0.6g D2K_BUILDUP_AT=27,12 D2K_BUILDUP_ROW="REFINERY,HEAVY FACTORY,WIND TRAP"
D2K_BUILDUP_HOUSES=1 ./build/d2k --map H5V1.MAP --graphics 3d --terrain3d faithful --models3d new --reimagined on
--effects modern --reveal --zoom 2.4 --camera-tilt 50 --at 31 14 --record-fps 30 --frames 76 --screenshot out.bmp`.
Dust trails: `D2K_FACING_DEMO="ATREIDES COMBAT TANK,TRIKE" D2K_FACING_DEMO_COLS=2 D2K_FACING_DEMO_AT=6,29
D2K_FACING_DEMO_MOVE=22,0 ./build/d2k --map 2PLAY1.MAP --skirmish --graphics 3d --terrain3d faithful --reimagined on
--effects modern --reveal --record-fps 30 --frames 120 --at 16 32 --zoom 2.2 --screenshot out.bmp` (one-frame runs
use the struct defaults: pass `--terrain3d faithful`, or the Reimagined terrain is not used).

**Aerial haze** (round 2, 2026-11-18; Reimagined only, on by default, not part of a preset: Options -> Graphics -> 3D
and the in-game options in 3D; settings.ini `aerialHaze` on|off, `--aerial-haze on|off`, env `D2K_AERIAL_OFF=1`).
Aerial perspective by view distance (not screen y, so zoom / tilt / yaw behave), and a gentle day bloom.
- Haze: the fog term every 3D shader already applies (`mix(colour, fogColor, smoothstep(start, end, distance to the
  eye))` in terrain_fs / terrain2_fs / terrain3_fs / rock_fs / clutter_fs / model_fs / model_pbr_fs / sprite_fs and
  the cinematic particles) is re-aimed while on (`Renderer3D::render`, after the camera update): start = 0.8 x the
  camera distance D (the default tilt's bottom edge is ~0.87 D, its top ~1.27 D), end = 2 D, and capped: the shaders
  scale the fog factor by `aerialK = 1 - PointLightsU::info.w` (the particles: `1 - fog2.y`), info.w = 1 - cap, cap
  = 0.5 by day (`kAerialCap`), x (1 - 0.55 x night). Result: nothing at the near edge, ~3-5 % mid screen, ~15 % at the
  far edge of the default view, more the further a view is tilted (top of a 60 degree view ~25-35 %), never more than
  50 %. Colour: a pale warm desert sky (0.9, 0.81, 0.69) x (0.5 + 0.5 x the sun's colour) x the time of day's fog tint
  (dawn / dusk / night tint it; night = dark blue and weak). Replaces the Reimagined fog (1.35 D .. 6 D towards the
  dim brown kFog) while on. info.w = 0 / fog2.y = 0 everywhere else, so the fog is bit-identical there (x 1.0).
- Bloom: the existing `render::Bloom` (quarter / eighth resolution, 4-level tent blur chain, ~12 small draws) at
  strength max(Modern lighting's, 0.24 x day) and threshold min(Modern lighting's, 0.8 by day) (`kAerialBloom*`):
  a soft glow on the brightest sand and highlights. With Classic lighting the session now creates the Bloom for it
  too (not on the lite profile). Night keeps the Modern lighting's own (stronger) bloom.
- Cost: no extra shader work for the haze (one multiply per fragment); the bloom pass when it was not on already.
- Check: `./build/d2k --map 2PLAY1.MAP --skirmish --graphics 3d --reimagined on --terrain3d faithful --reveal
  --camera-tilt 60 --at 32 36 --frames 30 --screenshot on.bmp` and the same with `--aerial-haze off`.

### Sandstorm shroud (2026-11-27)

Settings **Shroud look: Sandstorm** (docs/enhanced-graphics.md "Sandstorm shroud": the look, the lightning, the edge,
the setting, the preset, the leak check; storm-v3 2026-11-27: a slow brown haboob instead of lit clouds, no pale
streaks, the edge part of the cloud and kept off small explored pockets, lightning every 3 .. 8 s - the shader is shared,
so 3D got all of it). Render only; `Options::sandstormShroud` / `stormLightning`;
`render3d/shroud_haze3d.*`, shader `haze3d_fs` (render3d/haze_msl.hpp + shaders.hlsl, SPIR-V regenerated), the noise
textures `render3d/haze_textures.*`.

After the scene pass (and the cinematic particles' half-size composite), before the submit - so the tone map, bloom,
Realistic grade and display adjustments treat it like the rest of the picture - one full-screen pass over the
resolved scene (`fxc_vs`):
- **darkness per pixel** = that of the surface it shows: the half-size camera depth of terrain, rocks, models and
  animals (the ambient occlusion's pre-pass when it ran this frame, else the same draws - `viewDepthPass` - into the
  class's own half-size depth), each texel's world position from the depth and the camera basis, then the shroud mask
  there with the lit shaders' own rule (`shroudAt` twin incl. the world beyond the map; without it the terrain's 8 px
  edge fade, and the storm's edge stages within the map's last 16 px). The four nearest texels' darknesses (and
  ground points) are blended bilinearly. Nothing drawn (the void
  beyond the land): darkness 1, so the sandstorm goes on beyond the map instead of a black void;
- **the world beyond the map** (2026-11-27; owner: the explored map edge ended in a hard sawtooth line and the storm
  replaced the surroundings): with Shroud look: Sandstorm the half-size depth pre-pass (`viewDepthPass`, also the
  ambient occlusion's) now draws the surroundings' mesh too (black shroud: the depth as before) - before, the pass saw the void there and covered the land beyond with the full storm,
  cut along the terrain mesh's half-res silhouette (the sawtooth). With the pass on, the lit shaders' `shroudAt` /
  `SHROUD_AT` and the pass's `hz3Shroud` use one rule beyond the map for both surroundings modes: the edge's darkness
  blurred along the edge (an unexplored edge's storm goes on) over the distant storm's ramp `hazeBeyond` =
  smoothstep(16, 224 px) - clear land at the edge, full storm 7 cells out (Near used 96 .. 176 px, Full a fog level
  and a vignette: both unchanged with the black shroud). The stages (`hz3Upwind`) read the same ramp, the look-ups
  are bent beyond the map too (`hazeEdgeWarp`: none only right at the edge), and a thin airlight `hazeBeyondVeil`
  (0 at the edge, 0.3 from 5 cells) lies over the land - so the land beyond fades into the storm in billows, clumps
  and veils like the shroud's own edge, never along a line. 3D Classic (no surroundings): unchanged;
- **the lit shaders leave the soft band to the pass** (second pass 2026-11-27, for the staged edge): while the pass
  runs - `ShroudHaze3D::ready()` is asked before the scene is drawn and sets `PointLightsU::storm.x` - every lit
  shader passes its shroud darkness through `shroudLit` (lights_msl.hpp; HLSL `shroudLit` / `SHROUD_AT`): black
  where the mask is black as ever (full shroud: nothing hidden shows, whatever the pass does), nothing from 80 % of
  the mask's darkness down, `1 - x^2` of the way between. So the ground in the outer band is lit ground - the storm's
  clumps and veils lie over it instead of over a dark rim. Without the pass (black shroud, a failed pipeline, the
  `D2K_SANDSTORM_AB` off blocks) the flag is 0 and the shroud darkens as before;
- **blend** (premultiplied; alpha ZERO / ONE so the target's alpha stays): the storm's colour times its coverage is
  added, and of the scene - already lit x (1 - shroudLit) - the pass keeps (1 - coverage) / (1 - shroudLit): lit x
  (1 - coverage) in the end. The coverage is never below shroudLit (`hazeFloor`); towards full darkness the pass
  covers the scene whatever was drawn (alpha -> 1 over darkness 0.8 .. 0.98), so a fully shrouded pixel is the
  storm alone. The edge's other look-ups (bent point, 64 / 128 px upwind) read the mask at the surface's ground
  point;
- **no relief**: the storm's pattern comes from where each pixel's view ray meets a flat plane at the camera's own
  ground height (the eased terrain height under the look-at point), never from the terrain - no cliff, height or
  parallax shows through; the footprint for the noise's mip level comes from the plane point's screen derivatives, so
  the far part of a tilted view goes soft by itself. (A plane at a fixed height let the camera's terrain-following
  height change the pattern's scale - visible in the leak check, fixed.) The light: the terrain style's own sun
  turned by the time of day (`hazeLook(..., baseSun)`);
- the lightning's and the small gusts' view is the ground the screen's four corner rays reach (far ones cut short at
  three camera distances);
- objects on fully shrouded cells are not drawn at all (above), so they are in neither the scene nor the depth; a
  hidden object could only ever add darkness 1 at its own position anyway.
- **left out while no shroud is near the view**: when the whole view lies inside the map (the screen's four corner
  rays reach the storm's plane inside it) and the shroud mask is clear for eight cells round the ground they span
  (`SoftShroud::anyDark`; the storm's veils and gusts reach about five cells from the mask's own band, and the
  mask's reveal dissolve counts as dark), nothing of the storm would be drawn: no pass that frame, and the lit shaders
  get the plain shroud rule (the same picture: checked pixel-identical with the pass forced,
  `D2K_SANDSTORM_ALWAYS=1`). The pipeline and the noise textures are still made at the start, and the clock runs on.
- at night the lightning's light gets a little less blue than in 2D (the night grade deepens it);
- **Cost** (M4 Pro, window 2560x1600, `D2K_GPU_TIMING=1 D2K_SANDSTORM_AB=1`: the pass on / off in alternate 30-frame
  blocks of one run - the GPU time of the frame's command buffer, submit to fence; 540 frames each). The 4PLAY10
  skirmish start, nearly the whole view storm: **1.9 ms** (eight runs: 1.77 .. 1.96; a frame 12.0 ms with it, 10.2
  without: +18 %; the same without the ambient occlusion's depth; ~0.2 ms at 1280x800). The first version measured
  the same way: 2.0 .. 2.4 ms (+21 %) - the "0.2-0.4 ms" noted for it came from separate runs and was within their
  noise. Of the 1.9 ms the storm's pattern is ~0.65 ms (1.1 .. 1.25 ms with a flat colour instead), the rest the
  pass itself with its depth / mask look-ups. A fully explored view inside the map: 0 (left out; 0.6 .. 0.7 ms with
  the pass forced, every pixel leaving after its look-ups). So: not the 0.5 ms hoped for when the view is full of
  storm - a little less than the first version, and nothing when there is no shroud to draw. Ideas (not done): the
  storm at half resolution (its body is soft), or as the last draw of the scene pass instead of a pass of its own.
- `D2K_SANDSTORM_OFF=1`: the black shroud (A/B).

### Sand smoke (3D Reimagined default, smoke 2026-11-27)

Owner (recording 2026-11-27, volstorm2): the raymarched storm "walks on its own when the camera moves and rotates" and
"still looks like a carpet on top of the map - I want something like sand fog in 3D, like smoke". In his frames the storm
was a flat streaky sheet with a soft edge, no 3D structure. So **3D (Reimagined)** now draws the storm the way RTS games
draw cloud-like fog of war: an opaque flat base plus many large soft puffs standing in the world over the shrouded
ground. The raymarched volume stays for comparison (`D2K_STORM_RAYMARCH=1`, "Volumetric sandstorm" below), v5's flat
storm with `D2K_STORM_FLAT=1` (also the fallback); **3D Classic, Enhanced 2D and Original are unchanged**.
`ShroudHaze3D::drawPuffs` (render3d/shroud_haze3d.*), shaders `haze3dpuff_vs` / `haze3dpuff_fs` / `haze3dpuffc_fs`
(render3d/haze_msl.hpp `kHaze3dPuff` + the HLSL twin at the end of shaders.hlsl, SPIR-V regenerated). Inputs: the
volume's height texture and 3D noise (`uploadVolumeInputs`).

- **Base**: v5's flat pass (`draw`, unchanged code, so v5's rules hold: opaque wherever the shroud is full, the edge's
  stages, the clear discs, the lit shaders' soft band) with its detail toned down (`HazeLook::mid.a` x 0.45) - the dense
  bottom of the storm; the puffs carry the structure.
- **Anchored in the world**: under full shroud the storm's floor - the base's plane and the puffs' ground - is the sand's
  own level (`kStormFloor` 0 world px), no longer the camera's eased ground height: v5 / the volume moved the whole storm
  up and down with the camera (up to ~50 px between sand and plateaus) whenever it panned over hills. Nothing uses screen
  space, a frame counter or a history: each frame is a pure function of the camera, the storm's clock, the light and the
  explored map. Checks: two camera moves from opposite starts to the same pose give the same storm to the bit (only the
  chimney smoke differs); straight down, a yaw turn of 37 degrees with the clock stopped (`D2K_STORM_FREEZE=1`) is a pure
  image rotation - rotated back, yaws 37 / 90 / 160 / 250 leave a storm residual of median 2 / 1 / 2 / 2 levels (mean
  4.0 / 1.7 / 3.9 / 4.1), at or below the terrain's own (resampling of sharp edges; 90 degrees is nearly lossless: 1.7
  vs 1.6). Path independence with tilt and zoom: three poses (60 degrees / zoom 2, 35 degrees / yaw 200 / zoom 3.2,
  top down / zoom 1.2), each reached by two camera moves from opposite starts (yaw +-130, tilt 10 vs 62, zoom 1 vs 4, the
  look-at 20 cells apart), clock stopped: only the buildings' chimney smoke differs (the cinematic particles' own clock),
  the storm to the bit. Clip `frozen_camera_all` (smoke-review): the storm stopped while the camera pans, turns, tilts
  and zooms at once.
- **Puffs** (`haze3dpuff_vs`, one instance each, 6 vertices from the vertex id, no vertex buffer, one draw): a world grid
  of slots (52 px) over the ground the view's corner rays reach between the lowest ground and the tallest puff (+ a puff's
  reach and drift, within the map and its 256 px storm margin), two lifecycles per slot. The grid is the same at every
  zoom (never coarsened: the largest map with its margin is ~16000 puffs, the cap 40000 is only a safety net), so zooming
  never re-shuffles the puffs; the window's edge stays off screen. Each lifecycle (14 .. 26 s) is born at a hashed point of its slot, drifts with v5's local wind
  (`pfMotion`, hzMotion's twin; 6 px per unit of v5's drift - the billows' pace), grows, turns, rises and fades in and
  out; then the next incarnation starts elsewhere in the slot. **The animation lives at the edge** (owner 2026-11-27:
  "STATIC, not moving from any side, with smoke-like animation at the edges"): deep inside a puff grows by 30 %, rises
  15 % of its radius and turns at 0.05 rad/s at most - slow, heavy, calm; at the storm's edge it grows by 70 %, rises
  0.9 of its radius, curls at up to 0.22 rad/s and erodes into wisps as it ages (its density's floor rising to 0.5), so
  the dust billows out over the explored edge and dissolves; the mask under its drifting centre fades it out where it
  reaches revealed ground. Everything
  comes from a hash of the slot, the lifecycle and the incarnation, so the same storm is drawn every frame.
  The mask decides where and how: none where its darkness is below 0.45 (explored ground), small (x 0.6), low and thin
  at the storm's edge, big, tall and dense well inside (the mask 80 px round it; the tallest only where it is full
  160 px out). A slow world field (~8 cells, drifting with the wind) piles them into billow towers (up to 136 px + the
  radius) with lower, darker dust between them. Their ground: the terrain's height at the edge (the volume's height
  texture), the storm's floor under full shroud (smoothstep 0.8 .. 0.98 of the darkness, as the volume's ground) - no
  hidden relief shapes a puff. The quad faces the eye, but its texture axes are a world-horizontal direction turned by the
  puff's own spin and projected onto that plane: a puff turns with the world, never with the camera.
- **Look** (`haze3dpuff_fs`, half resolution into two targets - 1 / f of it on big views, f = sqrt(half-size px /
  0.35 M) in 1 .. 2, set by the render size only): the blob's shape from the volume's tiling 3D noise (two scales) read on the sphere the impostor stands for, in the puff's own frame (turned by its spin): a lumpy
  outline, billows inside, loose wisps round it - turning or tilting the view shows another side of the same blob, never
  a picture turning with the screen (a first version painted a 2D shape on the camera-facing quad: its detail slid over
  the blob as the camera tilted). Soft-particle fade against the half-size scene depth (0.5 x radius + 6 px), the depth
  replaced by the storm's floor where the surface is under full shroud (exactly as the march did - nothing hidden shapes
  the result); a puff whose centre stands at an own unit's clear disc is mostly clear (decided in the vertex stage, by its
  place in the world - not by what lies behind it on the screen, which changes as the camera turns); right in front of
  the eye a puff fades instead of being cut. Light like smoke: the impostor's sphere normal bent by the noise's slope
  across the quad (from the screen derivatives through q's own - no extra look-ups; lumps lit on their sun side), wrapped towards the time of day's sun
  (`sun_`: a low dusk sun lights the billows from the side), dark undersides, low puffs darker, thin dust (rims, the gaps
  where only rims overlap) a light mid tone - never dark lines; v5's three dust tones by that light with a brightness range
  of its own (the dusk / night tones lie close together).
- **Lightning** (owner: keep it exactly as it is): the schedule, spots and limits are storm_lightning.hpp's, unchanged
  (every 1 .. 2.7 s, never near explored ground). In 3D the flash lights the smoke from inside - the puffs round the
  strike glow, the thin dust most - and the bolt shows through it: each puff pixel adds the bolt's channel where its view
  ray meets the storm's floor (where the base draws it, with the same wobble), soft and diffused (core width 6 px, a halo),
  so it is never hidden behind the puffs. The flash's colour, strength and window are the lightning's own.
- **Blending**: weighted blended order-independent transparency (two half-size targets: premultiplied colour x weight +
  weight, RGBA16F; the revealage, R16F), weight = alpha x e^((surface depth - puff depth) / 16 px) clamped to e^6 - the
  nearest puffs dominate as if sorted, yet nothing is sorted and nothing pops when the camera turns. `haze3dpuffc_fs`
  resolves them over the scene (premultiplied, the target's alpha kept), before the tone map like v5.
- **Aircraft**: flyers are in the half-size depth, so puffs in front of a craft cover it and puffs behind it do not -
  a craft flying into the storm sinks into the billows; edgefix's fade by the storm's density at its ground point
  (`SoftShroud::flyerFadeBeyond`) and the render-only ghosts finish it as before; flyshadow's rule (no shadow from a
  hidden craft) unchanged.
- **Leak checks** (review scripts `smoke-review/tools/`): (1) hidden content - the same map, camera and explored ground,
  once as it is and once with the ground two cells or more inside the shroud raised 60 px (`D2K_LEAK_HIDDEN_BUMP=1`,
  checks only; `D2K_CAMERA_GROUND=0` fixes the camera's look-at height so the bump cannot move the camera): **0 pixels
  differ** in the black region (H5V1 top down and tilted 50 degrees, 2PLAY1 skirmish start); the black-shroud frames differ
  only by the raised relief's sun shadows on lit ground (the renderer's, not the storm's). (2) v5's 2PLAY1 / 2PLAY2 method
  (same camera, `D2K_CAMERA_GROUND=0`): day 46295 px differ at erode 0 (max 47 levels), night 40970 (max 15); shrunk by
  48 px ~2100 .. 2500 px (max 4 .. 8), by 64 px ~500 .. 600 (max 2 .. 4), **0 from 96 px**; the differing pixels lie within
  89 .. 91 px of either map's explored ground (median 20 .. 21). The volume had 0 from 48 px: big billows reach further -
  a puff standing on one map's explored edge, or one the other map has where the first is explored, covers the hidden
  ground behind it, so the two maps' storms differ by about a billow's size next to their *explored* areas. None of it
  follows hidden content: check 1 (hidden relief changed, explored ground the same) differs in 0 pixels inside the black
  region (also with a lightning flash held at its peak) except one rim pixel (1 px from lit ground, 4 levels) in the
  tilted dusk view; 0 from 1 px in.
- `D2K_STORM_PUFF_AB=1` (with `D2K_GPU_TIMING=1`): the puffs on / off in alternate 30-frame blocks - their own cost.
- **Cost** (M4 Pro, H5V1, owner's settings: 3D Reimagined, MSAA 4x, Auto 3D resolution; `D2K_GPU_TIMING=1`, in-run A/B
  `D2K_STORM_PUFF_AB=1`, 840 + 840 frames each, Debug build, other jobs on the machine). 1920x1200 px window: the puffs
  +0.51 ms (mission start view), +0.72 ms (tilted cliff view `--at 9 22 --zoom 2 --camera-tilt 60`; puffs at 1/1.17 of
  the half-size view). 5120x1924 px window (the largest the LG ultrawide gives without fullscreen; 1/1.5): +0.55 /
  +1.10 ms. The whole storm (base + puffs, `D2K_SANDSTORM_AB`) cost about what the raymarched volume did (an earlier
  build: 0.93 vs 0.92 ms at 1920x1200, 1.58 vs 2.00 ms at 5120x1924). Most of it is the overdraw of the soft quads; the
  3D-noise blobs first cost twice that (five 3D look-ups a pixel, +2.4 ms tilted at 5K) - two look-ups, the derivative
  normals, the clear discs moved to the vertex stage and the size factor f brought it back.

**smoke2 (2026-11-28; owner, recording 0158: "the fog goes through a far hill when rotating", "it shows some pixels",
"when a unit discovers an area it looks a bit flickery").**
- **A full-size depth** (`ShroudHaze3D::ensureDepthFull`, the same depth-only draws at full size: `viewDepthPass(target,
  1.0)`), made only for the sand smoke. The puffs' soft-particle test reads it (before: the half-size depth, up to a
  texel off at silhouettes), and so does the base: each pixel's surface from four taps half a texel off (a 2 x 2 box, a
  one-pixel soft edge next to the multisampled geometry) instead of the half-size depth's 2 px stairs.
- **Joint upsampling** of the puffs (`haze3dpuffc_fs`): the 3 x 3 low-res texels round each pixel, a soft spatial falloff
  times how well the depth at each texel's centre matches this pixel's own (e^(-|dz| / (1.5 % z + 1))). At a hill's
  silhouette the hill's pixels take the hill's texels (no smoke) and the storm beside it the storm's: crisp, no halo,
  no stairs (with only the four nearest texels a pixel next to a hill could find none on its own side).
- **No hidden depth weighs anything**: that depth is replaced by the storm's floor where the surface lies under full
  shroud (`pfDepthAt`, once per low-res texel by `haze3dpfz_fs`, plus once per pixel). A first version weighted the
  upsample by the raw depth: the hidden-relief leak check caught it (2000 .. 19000 px differed); now 0.
- **The impostor's front** is 0.4 x its radius before its centre (was 0.7): a puff whose centre lies behind a crest
  does not reach over it.
- **Reveal smoothing** (`haze3dsm_fs`): the puffs read the shroud mask eased per texel over time - a reveal thins them
  over about a second (exp. ease-out, tau 0.33 s, plus a small linear step so it ends), a darkening that is not a full
  re-shroud comes back only slowly (tau 4 s: no flicker when a unit's light moves on), a fully shrouded texel at once.
  Time only, per world texel, nothing about the camera; only the puffs read it - the opaque base keeps the real mask
  (with the soft shroud's own reveal dissolve), so what is hidden stays hidden. `D2K_STORM_SMOOTH_OFF=1`: off (A/B).
  Measured on a tank exploring along the edge (lightning off, the tank's own path excluded): 20 % fewer rough pixel
  events (second difference > 8 levels) than without it; frame strips showed no flicker either way in that test.
- `D2K_START_ORDERS="k:tx:ty;..."` (recordings): move orders for the player's k-th unit at the game's start.
- **Cost** (whole storm, base + puffs, `D2K_SANDSTORM_AB`, M4 Pro, 540 + 540 frames): 1920x1200 0.49 / 0.79 ms (start /
  tilted cliff view), 5120x1924 1.46 / 1.59 ms - before smoke2 1.16 / 1.94 ms at the same sizes.

**smoke3 (2026-11-28; owner screenshots 10.36.59 / 10.37.06 / 10.37.21, A9V1 tilted: smoke over a nearer cliff face, the
storm overlapping a cliff and ending in a hard line over explored ground; a carryall popping in and out with its shadow).**
- **Diagnosis** (`D2K_STORM_PUFFS_OFF=1`, checks only: the base alone): on A9V1 at the owner's angle the smoke over the
  cliff face was already in the base - the flat storm painted its edge stages (billows, veils, sand) on every surface by
  the shroud at that surface's ground point, so a cliff face standing over band cells got veils painted up its rock. Now
  the edge's dust thins with the surface's height over the storm's floor (`Haze3U::xtra.x` = 26 px, e^(-h / 26); only
  for the sand smoke's base - v5 / 3D Classic unchanged), faded out towards full darkness (none from 0.98: no hidden
  surface's height shapes the opaque storm - an ungated first version moved 394 px in the hidden-relief check); the
  floor of the band (the black shroud's own darkness) stays.
- **Puffs only on the storm's side of the band**: none where the (eased) mask's darkness is below 0.7 (was 0.45), fading in
  up to 0.97; at the edge they rise 0.45 R (was 0.9) and grow 45 % (was 70 %) - tilted, the edge puffs no longer spread
  over the band's visible ground. Their soft front reaches 0.25 R forward (was 0.4) with a shorter fade. (Narrowing the
  depth's replacement by the floor to darkness 0.95+ was tried: no visible change at the cliffs, and the hidden-relief
  check moved - kept at 0.8 .. 0.98.)
- Checks: hidden relief 0 .. 2 px in the black region (rim pixels 1 px from lit ground) in H5V1 top / 50 / 60 degrees,
  A9V1 at the owner's angle, 2PLAY1; 2PLAY1 vs 2PLAY2 0 from 96 px. Cost (whole storm): 1920x1200 0.97 / 1.17 ms,
  5120x1924 1.49 / 1.40 ms (start / tilted).
- **The eased puff mask snaps with the shroud field** (`ShroudField::snapped`: the first ticks, loads, big reveals) -
  before, the start's initial reveal faded for a second under the puffs.
- **Flyers** (models.cpp `drawFlyer`): with the soft mask its continuous fade decides (it is 0 over every fully shrouded
  cell; the cell test flipped at cell borders); each world flyer's fade is eased over time (in ~0.35 s, out ~0.25 s)
  and its shadow switches with hysteresis (on above 0.75, off below 0.45) instead of at 0.6 every frame.
  `D2K_FLYER_FADE_LOG=file` (checks): per frame and flyer the cell test, the raw and eased fade, the shadow. On A9V1's
  start (frames 0 .. 1700, static camera) the player's carryall faded in and out once with either rule - the owner's
  pop did not reproduce here; the easing and the hysteresis make one impossible whatever drives the raw fade.

**smoke4 (2026-11-28; owner screenshots 11.55.17 .. 11.56.12: a puff over a cliff on explored ground and a blob at its
foot; revealing too fast with a circular boundary; flat dust patches left on revealed ground; earlier: the hard edge line
at shallow tilts).**
- **The base follows the eased mask too** (`ShroudHaze3D::easeMask`, before the base and the puffs): the storm's darkness
  there is max(mask, eased) - a reveal dissolves over 2 .. 3 s (tau 0.75 s x 0.45 .. 1.55 by a fixed noise per mask texel,
  so the clearing breaks up in ragged lobes instead of following the sight radius's circle), a darkening shows at once,
  and the coverage is never below the mask's; the lit shaders' floor (`hazeFloor`) stays the real mask's. The edge's
  look-ups take the same max. Slot 4 of `haze3d_fs` (the mask itself for v5 / 3D Classic).
- **No flat patches on revealed ground**: the small gusts (render/storm_gusts.hpp: puffs drifting a few cells into the
  open) are off for the sand smoke's base, and its veils / loose sand end inside the shroud's band (x smoothstep(0.02,
  0.3) of the darkness at the bent look-up point) - those were the crisp flat blobs left beside the units.
- **The own units' clear zones** get a ragged rim (fixed world noise) instead of a circle.
- **Puffs** stand only where the eased darkness is >= 0.85 (was 0.7), fading in to 0.99: none at a cliff on explored ground.
- **Shallow views**: the edge's dense ramp is stretched by the view's pitch alone (`hazeFront(..., widen)`: 1.4 at
  |fwd.y| <= 0.45 .. 1 from 0.85) - world-anchored, it changes only with the tilt.
- Checks: hidden relief 0 .. 1 rim px (H5V1 three angles, A9V1 two, 2PLAY1); 2PLAY1 vs 2PLAY2 0 from 96 px. Cost (whole
  storm): 1920x1200 1.11 / 1.54 ms, 5120x1924 1.90 / 1.90 ms (start / tilted; smoke3 0.97 / 1.17 and 1.49 / 1.40) - the
  eased mask's look-ups in the base; over the 1.5 ms aim at 5K.

**stormedge (2026-12-19; owner recording 2026-12-19 00.03.18: "flickering sandstorm on the edge in 3D", the storm's
border along a raised plateau's lip crawling while the camera moves).**
- **Cause**: the base read the full-size depth as a 2 x 2 box whose centre was half a pixel up-left of the pixel
  (`h = px - 1`, taps at px - 0.5 and px + 0.5 of the previous texel). The depth is single-sample, the scene 4x MSAA: a
  silhouette pixel on the lip holds part lit plateau, part black hidden ground (the lit shaders' full shroud), while its
  depth says explored plateau. Where the hidden ground lay below / right of the lip the storm stopped half a pixel short,
  so a one-pixel dark seam with stairs ran along the lip and jumped from pixel to pixel as the camera moved (seen with
  `D2K_STORM_PUFFS_OFF=1` too: the base, not the puffs).
- **Fix** (`haze3d_fs`, MSL + HLSL): the full-size depth is read as a cross centred on the pixel (itself x 4 + its four
  edge neighbours), and a hidden neighbour's opaque storm reaches over the pixel (`seam` = 0.85 x smoothstep(0.8, 0.98)
  of the darkest edge neighbour; colour and alpha mixed towards the storm's pattern by it). The half-size depth path
  (v5 / 3D Classic) is unchanged. Presentation only, more storm never less: nothing hidden can show.
- Check: H5V1 `--zoom 1.6 --camera-tilt 45`, a slow pan `D2K_CAMERA_MOVE="secs=2,wait=0.2,at=9:22:9.5:22.4"`,
  `D2K_STORM_FREEZE=1`: the seam is gone in every frame (review shots `stormedge-shots/`, private).

### Volumetric sandstorm (3D Reimagined, volstorm 2026-11-27; since smoke only with `D2K_STORM_RAYMARCH=1`)

Owner (screenshots 2026-11-27, tilted camera at cliffs next to the storm): the v5 storm in 3D was a flat layer draped
over the terrain and projected from above - streaks on cliff walls, tall cliffs poking through as pale ghosts, nothing
depending on the viewing angle. A first volume (a layer with a top at ~100 px) still read as "a paper layer hovering at a
specific height"; the owner wants "something like SMOKE, but sand". So with **3D (Reimagined)** the whole 3D storm (top
down and tilted) is now ground-hugging sand smoke; **3D Classic, Enhanced 2D and Original are unchanged** (3D Classic
checked pixel-identical). Top down it looks like v5 (same colours, pattern, motion); tilting shows its depth. The look -
v5's colours, pattern, motion speeds, local winds, edge stages, clear discs, lightning - is the same code; the volume
decides where along each view ray the dust is seen and how much. `ShroudHaze3D::drawVolume` (render3d/shroud_haze3d.*),
shaders `haze3dmap_fs` / `haze3dvol_fs` / `haze3dcomp_fs` (render3d/haze_msl.hpp `kHaze3dVol` + the HLSL twin at the end
of shaders.hlsl, SPIR-V regenerated). `D2K_STORM_FLAT=1`: v5's flat pass (A/B; also the fallback if anything fails).

Inputs: a 64^3 tiling 3D value noise (R8, three octaves, baked once), the terrain's height over the map + 256 px (R16,
512^2 texels, re-read at most every 2 s after a terrain change: `Renderer3D::hazeGroundGen_`).

Three passes after the scene (where v5's one pass was):
- **dust map** (world space, always 1024^2 RGBA8 at 4+ px per texel - one grid for every map size; the part over the map
  and its margin computed every frame, the rest cleared to full storm): per texel v5's column there - its coverage
  (hazeFront's stages + hazeOver incl. the shroud's floor, the world beyond the map's veil; 1 where the mask is black),
  the pattern's share in its colour, where the dust rises in plumes (slow drifting noise), and **the ground** the dust
  lies on: the terrain's height - but the camera's flat ground (planeY) where the shroud is full (smoothstep 0.8 .. 0.98
  of the darkness), so no hidden cliff or hollow ever shapes the dust. Low ground (below the mean of the ground 64 px
  round it: hollows, the foot of a cliff) holds more dust (coverage^(1 + 0.8 low));
- **march** (half resolution = the half-size scene depth's texels; RGBA16F), in coordinates relative to the camera's
  ground height (the same bits whatever the terrain under the camera; `Camera3D::eyeAboveGround`): each ray through the
  slab planeY - 96 .. planeY + 200 px, 12 steps (8 when the half-size view exceeds 1.3 M px; `D2K_STORM_STEPS=n`) crowded
  towards the ray's end where it meets the ground, jittered by a static interleaved gradient noise (no temporal noise;
  `D2K_STORM_NO_JITTER=1`). Density = the column's optical depth -ln(1 - coverage) x exp(-h / H) / H x shape, h the
  height over the local ground, H = 34 px (~1 cell; x 2.2 in plumes): **densest at the ground**, clinging to the terrain
  and the cliff walls, no top surface. shape = smoothstep(0.30, 0.78, smoke + 0.42 exp(-h/H)), smoke = two octaves of
  the 3D noise warped by a third, drifting with v5's local wind (8 px/s per unit of its drift) and rising 3 px/s: solid
  near the ground, only thick pockets and wisps higher up - a ragged, billowing fade. Light like smoke: the density
  22 px towards the sun shades each sample (lit edges, dark undersides), 0.78 .. 1.12, plus slightly darker low down.
  The ray stops at the surface it shows, **except where that surface is under full shroud**: then it goes on to the
  camera's flat ground (exactly - a `mix` with 1.0 would let the hidden depth in through rounding);
- **composite** (full resolution, premultiplied like v5): the march upsampled (bilinear, weighted by depth likeness to
  the nearest texel; plain bilinear towards full darkness), v5's pattern half way between v5's plane point and where
  the dust is seen (no contour bands from the steps), times the smoke light, then v5's rules: coverage at least the
  shroud's own darkness at the surface (hazeFloor), opaque towards full darkness, the own units' clear discs.
  **Hard rule**: a fully shrouded surface is opaque storm whose colour depends only on the camera, the clock, the light
  and the explored map.

**volstorm2 (2026-11-27; owner: "I see a lot of pixels, and the sand JUMPS when moving the screen", and a harvester on
revealed ground half swallowed by dust).**
- **No screen-space pattern, nothing crawls**: the march's jitter (interleaved gradient noise) gets a new offset every
  frame and a **temporal resolve** pass (`haze3dres_fs`, half resolution, two RGBA16F history textures) blends each frame
  into the history found where its dust was last frame - the seen point reprojected with last frame's camera
  (`ShroudHaze3D` keeps it, in this frame's camera-ground-relative coordinates) -, clamped to this frame's 3x3
  neighbourhood (no ghosting), new frame weight 0.12; a camera cut (a jump of more than max(64 px, half the eye's height)
  or a turn of more than ~14 degrees) or a new view size restarts it. The 3D noise's drift is one offset for the whole
  world (the storm's wind at v5's mean 5/12 speed), no longer taken from each ray's own ground point (that made the
  structure swim with the camera). Static camera: frame-to-frame change 0.115 levels mean (v5's flat storm 0.066, the
  wind alone), 99th percentile 1 level as v5. Steps: 8 (6 above 1.3 M half-res px) - the resolve accumulates them.
- **Units on revealed ground stay readable**: a ray to revealed ground keeps 0.6 of its dust (smoothstep 0.3 .. 0.9 of the
  surface's darkness), a ray to an own unit / building with a clear disc (render/storm_clear.hpp) loses 90 % of the dust in
  front of it - the disc as a clear cylinder along the view -, and near revealed ground the dust stays low (its height
  scale x (0.4 + 0.6 d^2), plumes only where d^4 is near 1). None of this can show shrouded ground: a ray to a fully
  shrouded surface is opaque storm whatever its dust, and all of it depends on the explored map and own units only.
- **Softer when tilted**: the pattern's fine grain is read with a footprint up to 2.2 x as wide (mix by |view y|; top down
  as v5).
- Leak check (same method): day 4072 px (max 35, the rim) / night 2720 / dusk 3273 at erode 0, all within 39 px of
  explored ground; 0 from 48 px in. Cost: start view +0.91 ms over v5 with 12 steps on a quiet Mac; with 8 steps measured
  only while another job loaded the GPU (frame times ~1.7 x normal): +1.9 / +1.7 ms there (to re-measure on a quiet Mac).

Aircraft: the smoke covers what it is in front of (flyers are in the half-size depth); the flyer fade itself is
edgefix's (`SoftShroud::flyerFadeBeyond`, `render3d/flyer_ghosts.hpp`), unchanged here.

**Leak check** (v5's: 2PLAY1 / 2PLAY2, same camera, black vs sandstorm; review tools `volstorm-review/tools/leak.sh`,
`leakcheck.py`, `leakdist.py`). Day 4271 px differ (max 21 levels) at erode 0, Night 2949 (max 5), Dusk 3473 (max 12), a
held flash as day; v5 at this checkout 78 (max 9). All lie next to explored ground (median 6 .. 8 px, max 39): the smoke
standing over one map's explored edge is in front of the hidden ground just beyond it, so it differs by the *explored*
area of that map - nothing hidden. Shrunk by 32 px: 95 / 39 / 55 px (max 1 .. 2); from 48 px 0 everywhere (v5: 0 from 48).
(Two map-dependent leaks were found and fixed on the way: the dust map's size followed the map's - its look-ups
rounded differently -, and absolute heights rounded differently with the camera's ground height.)

**Cost** (M4 Pro, H5V1, 1920x1200, `D2K_GPU_TIMING=1 D2K_SANDSTORM_AB=1`, storm on / off in alternate 30-frame blocks,
540 + 540 frames): mission start view v5 0.73 ms -> 1.81 ms (+1.08); tilted cliff view (`--at 9 22 --zoom 2
--camera-tilt 60`) 0.63 -> 1.74 ms (+1.11); 16 steps cost ~0.3 ms more and looked the same. Run-to-run noise ~0.15 ms.

### Sand drift (Reimagined, 2026-11-21)

Not original, render only, Reimagined terrain only (the faithful designed terrain, `terrain3_fs`). Owner: "some kind of
dust storms, they should look soft, not big storms, just to show that something is happening with the sand" - then
"it will be just wind, not storm - yes, sand-drift". Round 2 (owner on round 1: "looks cool, I think just shouldn't be
so often"; and "I imagined the sand from the textures will fly a bit"): gusts much rarer, and a second look - the
ground's own sand flowing - with a switch to compare them. Setting **Sand drift** (on by default with Reimagined, not part
of a preset; Options -> Graphics -> Effects next to Dust haze (one switch for 3D and Enhanced 2D: docs/enhanced-graphics.md
"Dust haze and sand drift"), and in game; settings.ini `sandDrift` on|off,
`--sand-drift on|off`, env `D2K_SAND_DRIFT_OFF=1`).

Two looks inside a gust (`D2K_SAND_DRIFT_MODE=ribbons|ground|both`; default `both`, `kDriftMode` in renderer3d.cpp;
`PointLightsU::drift2` x / y = their weights):
- **ribbons** (round 1): thin, soft, pale ribbons of sand skim low along the ground;
- **ground**: the ground's own sand lifts into a thin broken veil and streams - in sheets and patches (not lines),
  the photo terrain's own sand scan (layer 0 sand, 1 rippled sand on dune cells; without the photo terrain a fine grain
  noise) re-sampled where the flow comes from (`driftFlowAt`: 2 px above the ground with parallax, carried downwind at
  62 px/s; two taps 3 px apart along the wind for a little motion smear, its grain x 2.6 as the ground's own), laid over
  the static ground at the veil's opacity (at most 90 %, 40 % of it in the shade) and 10 % lighter: the texture itself
  appears to slide downwind and settle. Veil = gust x two elongated noises (85 x 24 px sheets at 46 px/s, broken by a
  40 x 52 px one at 30 px/s), x (0.85 .. 1.45) on faces into the wind / crests, x (1 .. 0.35) in the lee. A sprinkle of
  bright hopping grains was tried and left out (1.5 px hash cells twinkled like noise and lined up along the wind). In
  a still it is nearly invisible by design (it is the same sand); in motion the patches of flowing grain read as the
  surface blowing;
- **both**: the two together (the default for now - the owner compares).

What the ribbons show: every so often a gust passes and thin, soft, pale ribbons of sand skim low along the ground in the wind
direction (the one wind of `CinematicFx::kWindX/kWindZ`, as the dust haze, smoke and dust use), snaking, breaking into
long wisps, flowing downwind and fading in and out with the gust. Only over open sand (dunes, the bare edges of spice
fields): never on rock, cliffs, concrete or thick spice; nothing over the shroud (the terrain's own shroud term darkens
it with the ground); never over units or buildings (it is part of the ground, drawn before them).
- **One shader function** (`sandDrift` / `driftLayer`: MSL in `terrain_v3_msl.hpp`, HLSL twin before `terrain3_fs` in
  `shaders.hlsl`), called near the end of `terrain3_fs` after the light, before the dust haze and the fog. Parameters in
  the point light block (`PointLightsU::drift` = wind direction xy, the effect clock, strength; `driftColor` = the
  airborne sand's albedo, the gusts' overall activity; `drift2` = the looks' weights; the block grew 176 -> 224 bytes;
  all 0 = off: one uniform branch, nothing computed).
- **Gusts**: one value-noise field in wind-aligned coordinates (~560 px along the wind, ~330 across) travelling with
  the wind at 38 px/s (the dust haze veils drift at 15) - patches that sweep across the map, a few seconds over any
  spot; round 2: rare - smoothstep(0.84 - 0.14 act, 0.97 - 0.08 act) of the noise, ~8 % of the sand under a gust in a
  lull, ~11 % at a middling activity, ~16 % at the busiest (round 1: 16 / 30 / 45 %), so a given spot sees a gust
  roughly every 30-60 s. The overall activity `driftColor.a` = incommensurate slow sine waves of the clock
  (0.42 + ..., clamped 0 .. 1: long calm lulls and busier spells, never periodic; `D2K_SAND_DRIFT_ACT=<0..1>` fixes
  it for tuning). Off a gust nothing more is computed.
- **Streamers** (two layers in a gust): streamlines across the wind (`n = b / gap + bend`), bent by a noise that changes
  far more along the wind than across it, so the ribbons snake but never fold, loop or cross (contour lines of a plain
  noise did - hooks and rings - and short noise blobs read as rain scratches); each ribbon its own width and strength
  (a hash of its index), a soft profile (no hard core; never under ~1 screen px, so no shimmer), broken into long
  wisps that flow downwind. Low layer 1.5 px above the ground, 12 px apart, ~2.8 px half width, 74 px/s; high layer
  4 px up, 26 px apart, ~8 px wide and softer, 52 px/s, both seen with parallax from the camera (the sample point moves
  with the view: the layers sit above the ground when the view tilts or pans). Faces into the wind feed the low layer
  (x 0.75 .. 1.35), lee faces (behind a dune crest) the high one (x 0.6 .. 1.5: sand spilling over the crest).
  Faded out when zoomed far out (2 .. 4.5 world px per screen px), cover at most 65 %.
- **Look**: the airborne sand's albedo = the map's sand in the Reimagined palette (vivid or graded), paler (0.72 x sand
  + 0.3) and x 1.3 (x 1.16 with the Realistic grade, whose filmic grade raises contrast), lit as grains in the air -
  the sun from above (not by the slope), the sky, the ground's shadow - and in the shade at 30 % of its cover (shaded
  ground shows hardly any). At night 55 %. No shadow of its own (a shadow layer was tried: invisible at 1.5 px, a third
  more cost).
- **Clock**: real time (the frame dt; a fixed step in `--record-fps` recordings), wrapped hourly - smooth at any game
  speed and when paused. Not part of the simulation (`src/game` untouched; the simtest hash is unchanged).
- **Not done**: the small dust devils of the first brief (optional, "if they look like storms or smoke, leave them
  out") - a twisting translucent column is particles, and soft particle columns read as smoke; left out.
- **Cost** (M4 Pro, Debug build, 1920 x 1080, MSAA 4x + HDR, A9V1 open sand at the default zoom; `D2K_GPU_TIMING=1
  D2K_SAND_DRIFT_AB=1` switches it on / off in alternate 30-frame blocks of one run and logs the 3D GPU pass per state):
  round 2 (rare gusts) +0.16 ms with the natural gusts, both looks; at the busiest (`D2K_SAND_DRIFT_ACT=1`) both
  +0.24 ms, ribbons +0.25 ms, ground +0.17 ms (A/B noise ~0.03 ms; most of it is the per-pixel gust test). Round 1
  (frequent gusts, ribbons): +0.14 / +0.26 ms. Nothing when off. The very first version (three noise octaves per
  layer, a shadow layer: 17 noise taps in a gust) cost 0.5-0.7 ms.
- Check: `./build/d2k --map A9V1.MAP --graphics 3d --reimagined on --terrain3d faithful --lighting modern --hdr on
  --effects modern --natural-grade off --reveal --at 30 24 --record-fps 30 --frames 300 --screenshot on.bmp` and the
  same with `D2K_SAND_DRIFT_OFF=1` (add `D2K_SAND_DRIFT_ACT=1` for busy gusts, `D2K_SAND_DRIFT_MODE=ground` etc. for one
  look).

### Dynamic lights

The effects' light list (`Effects::lights()`: explosions and their flashes, muzzle flashes,
projectiles, fires, burning wrecks; docs/enhanced-graphics.md "Light list") and the lamps of the time of
day (`render::SceneLights`: headlight cones as spot lights, work lamps, beacons' pools, building lamps,
`fx_light*` anchors of models) become real lights. Effect lights sit 8 px + 6 % of their reach above their
point (so the ground right under it is lit from above), radius = 0.55 x reach, colour x intensity x 1.35
(matches the 2D glow on flat ground); a headlight cone is a spot light from the lamp tilted to reach the
ground half way along its beam (radius 1.1 x its length, the beam fading over the outer 45 % of its cone),
a pool a point light above its point. Each light adds `colour * (1 - d²/r²)² * wrapped N·L` to the sun term
(terrain wrap 0.3, models / rocks 0.25, billboards 0.8 with an up normal, so units, buildings and smoke are
lit too) before fog and shroud.

**Clustered forward lighting** (2026-11-14; the owner, 5K ultrawide: "not all units use lights when there are
a lot in one frame, and when I move the view the lights switch off on the sides of the screen"). The lights
used to be a uniform block of 48 that every lit fragment looped over, so the lamps were capped at 20 at ~1 Mpx
and 10 at 4 Mpx and picked nearest the view centre - the rest of a big army, and every lamp towards the sides
of a wide view, went dark and popped on / off while panning. Now (`render3d/lights.hpp`):
- `Renderer3D::buildPointLights` takes every light whose reach touches the view and is not under the shroud.
  Within the budget (`kMaxGridLights` = 768 desktop, 192 phones / tablets; `D2K_MAX_LIGHTS` overrides for
  tests) all of them are drawn. Past it the ones covering most of the view win - score = priority x intensity
  x sqrt(screen coverage of the light's sphere, clipped to the view) x reach, effects x 4 - so the choice
  spans the whole view, not the distance from its centre; lamps the budget takes or drops **fade in / out
  over 0.3 s** (`Lamp::id` = object kind / side / index + the lamp's number; a lamp first seen starts at its
  target, so nothing fades where nothing popped). Headlight beams of units driving together are merged into
  one beam per cluster only far past the budget (more than twice it).
- `LightGrid::build` bins them into a grid of square cells on the ground (world x / z, 32 px = one map cell,
  larger on huge views: at most 128 x 128 cells) over the lights' footprints - a point light's sphere, a
  beam's cone (a circle around its middle that holds the cone, about half the sphere) - in score order, at
  most `kMaxLightsPerCell` = 40 per cell (20 on phones; the first, most important ones stay).
- One storage buffer (uint4: the lights, 3 x uint4 each; one uint per cell = first index << 8 | count; the
  index lists) is uploaded every frame in its own copy pass (`render3d/light_buffer.hpp`, cycled) and bound
  as **fragment storage buffer 0** of `terrain_fs`, `terrain2_fs`, `terrain3_fs`, `rock_fs`, `model_fs` and
  `sprite_fs` (MSL `[[buffer(<uniform count>)]]` = 2, terrain3 3; HLSL `t<sampler count>, space2` = t3 / t4 /
  t7 / t8, one `StructuredBuffer<uint4>` per count with the lookup instantiated per buffer by a macro; SPIR-V
  set 2, binding = sampler count). The 2D terrain bake and model passes without a grid bind a 64-byte
  stand-in (`count` 0: nothing is read).
- The uniform block (`PointLightsU`, fragment uniform buffer 1, 96 bytes) keeps the frame's light (sun
  colour, sky colour, billboard tint, specular factor, saturation; `sunAmb`, `satur`) and the grid's
  placement; a fragment finds its cell from its world position and loops over that cell's lights only.
  `D2K_LIGHT_LOG=1` logs candidates / drawn / grid size / the fullest cell every 60 frames.

Cost (M4 Pro, LG 5120 x 1924, 3D resolution 100 %, a H5V1 army of ~330 tanks at night: 237 lights in view):
16.5 ms without lights, 17.9 ms with all 237 (+1.4 ms); the old block with its 10 lamps was 19.0 ms. Numbers for
the owner's saves: "Performance (lights)" below.

**Time of day / Modern lighting** (docs/enhanced-graphics.md "Lighting"): the renderer turns its sun per frame
from the style's base sun (`baseSun_`), so the shadow map follows the time of day. The lamps' flares are
additive billboards. Bloom over the composite (`render::Bloom`). The lamps' list (`SceneLights::update`) is
built for the camera's whole ground footprint (the 3D view rectangle grown to the footprint's corners and
edge middles, last frame's camera), so the lamps of a wide or tilted view's sides are there too.

### Ground vehicle lenses

The 3D camera can see past the back of a vehicle. Pulling a headlight billboard toward
the camera used to make it shine through the roof. On ground models, `LampBatch` passes
the current hull axis to each headlight flare and its reverse to each tail flare.
`Renderer3D::addLampFlares` fades that spot at grazing angles. The beam still lights
the road ahead. Beacons, flyers, sprites and 2D composition keep their existing behaviour.
Check a parked vehicle by orbiting at night and compare both ends at a low camera angle.

### Headlight beams (soft beams, 2026-11-27)

Owner 2026-11-27 ("the flashlights here come more natural", the OpenZ 1.5 night raid): the hard-edged warm oval
each vehicle threw ahead of itself read as a flat decal. With the Reimagined look and Modern effects
(`SceneLights::setSoftBeams`, set by the session: Modern effects and, in 3D, Reimagined; 3D Classic keeps the old
cones) the headlight cones are soft beams (`Lamp::soft`):
- **Ground light** (`buildPointLights`, `pointLights` in lights_msl.hpp / shaders.hlsl, `GridLight::color[3]` = 1):
  a spot from the lamps, nearly level (aimed at the ground at 0.9 of its reach), radius 1.25 x reach, cone
  1.35 x the lamp's spread. Over the angle a bell, `exp(-3.2 t)` with t = (1 - cos) / (1 - cos edge), shifted to 0
  at the edge (no rim); over the distance `1 / (1 + 6 d²/r²)` times the usual `(1 - d²/r²)²` window - brightest at
  the vehicle, no ellipse edge. The ordinary N·L (terrain wrap 0.3) does the rest: the far ground is lit at a
  grazing angle (dim), bumps and rocks facing the lamps catch the light, slopes facing away get less; models and
  billboards in the beam are lit by the same function. Colour a cool white `0xC6D8FF` (lamps `0xF2F6FF` with a
  small white-hot core flare for the bloom), intensity x 1.4 (`D2K_BEAM_GAIN` overrides for tuning).
- **Light shaft in the air** (`Renderer3D::addHeadlightBeams`): per soft cone an additive ribbon (5 segments,
  denser at the lamps) from the lamps to 0.95 x reach, sinking to 0.3 x lamp height above the ground at its far
  end, turned about its axis to face the eye (side = axis x direction to the eye at its middle: world-anchored,
  stable while panning; checked with a recorded pan, the frames' 98th-percentile brightness changes smoothly).
  Width = the lamps' spacing growing with the spread; across it the texture's bell, along it per-corner alpha
  `(1 - f)^1.5 / (1 + 2 f)`; dust streaks in the texture (`SceneLights::beamTexture`, periodic every half of its
  width) drift outwards at 0.07 periods per effect second (per-lamp phase). Faded out when seen along its axis,
  shown with the lamps' strength (0 by day, ~0.5 at dusk, 1 at night). At most 96 nearest the look-at point, the
  farthest quarter of those fading out by distance (`D2K_MAX_BEAMS`, `D2K_SHAFT_GAIN`, `D2K_BEAMS_OFF=1` for tests).
- Cost (M4 Pro, 1280 x 800 Debug, `D2K_VFX_DEMO=bigfight` at night, 64 tanks, 87 lamps): GPU 6.69 ms with the
  shafts, 6.56 ms without (+0.13 ms); the old cones 6.4 - 7.0 ms (noise).
- Check: `D2K_VFX_DEMO=column ./build/d2k --map H5V1.MAP --vfx-demo --graphics 3d --reimagined on --lighting modern
  --effects modern --headlights natural --reveal --record-fps 30 --at 26 30 --zoom 2.4 --time-of-day night --frames 140 --screenshot out.bmp`.
- **HIDDEN in 0.0.4** (owner 2026-11-27: Natural looks buggy; to be fixed and re-enabled in 0.0.5, docs/ROADMAP.md):
  the option row is gone from the Options pages and the in-game options, and Warm is always used. A saved
  `headlights=natural` in settings.ini is kept (not erased) but ignored; only the development command-line option
  `--headlights natural` still turns Natural on (for this run only).
- **Setting "Headlights"** (owner 2026-11-27: he prefers the warm look; settings.ini `headlights` warm|natural,
  `--headlights`; Options -> Graphics -> Lighting, the in-game options; not part of a preset): **Warm** (default) = the
  warm cones of before (`setSoftBeams(false)`: `kHead`, the hard cone, no shafts, the old lamp flares), **Natural** =
  the soft beams above. Natural applies with Modern effects in Enhanced 2D and Reimagined 3D; 3D Classic and
  Original keep the warm cones either way.

**From the lamps** (owner 2026-11-27, "they should come from the real lamp holes"; both styles): a vehicle model's
lamps are its `fx_light_head_N` / `fx_light_tail_N` anchors (docs/3d-models.md "Anchors"). The Reimagined pack's
vehicles got their own (before, an overlay glb without a models.ini section of its own took the base pack's section,
whose lamp points were measured on the older models - the Atreides tank's lamps hung in front of its tracks):
`tools/models/lamp_anchors.py artpacks/models-reimagined --write --base artpacks/opend2k-redesign` casts each lamp of
its LAMPS table onto the real mesh (a ray along the hull at the lamp's lateral offset / height, the turret and
barrel skipped; the first surface = the lens / housing face), the offsets taken from the generators' lamp parts
where the design has them (combat tank: `reimagined_combat_tank.py` headlamp lenses on the glacis; siege tank: the
cyan lamps on the pod tips; sonic tank: the pale lamps at both ends of the pods; missile tank: the teal rear lamps =
tail) and otherwise chosen on the hull front (`--preview DIR`: front / rear elevations with the lamps marked).
A new overlay section copies the base section's other lines (muzzles, `anchor2d_dy`), since it replaces it.
- The anchors go through the hull's matrix of the frame (`ModelHook::unitAnchors`: facing, terrain tilt, the vehicle
  motion's bounce / pitch / roll / recoil; turret anchors with the turret), and so does the lamps' forward axis
  (`AnchorWorld::fwd` = the matrix's -z, `EffectAnchor::fx/fy/fz`): the beam leaves along it (`Lamp::dirX/Y`), its rise
  `Lamp::dirZ` tips the 3D spot and the shaft's far end with the hull's pitch (on top of the usual downward aim).
- Enhanced 2D: the pack frames are rendered from the main pack's models and `PackAnchors` projects that pack's own
  anchors per (eased) facing, so the 2D cones already start at those models' lamps; unchanged.
- PS1 models (`artpacks/ps1-models`) have no lamp anchors (and no lamp geometry): their vehicles show no head lamps
  in 3D, as before.
- Check: `D2K_VFX_DEMO=lamps [D2K_VFX_DEMO_ONLY="SIEGE TANK"] [D2K_VFX_DEMO_FACING=12] [D2K_VFX_DEMO_COLS=5]` (every
  ground vehicle parked, all facing one way) with the command above (`--at 40 40 --zoom 9` for a close-up).

### Drop-in build-up (Building placement: Drop-in, 2026-11-15)

Not original, render only, Graphics: 3D with building models (ROADMAP §4R second reference: buildings that
drop in and unfold with a dust cloud). Settings "Building placement" (Options -> Graphics -> 3D; settings.ini
`buildingPlacement` rise|dropin, `--building-placement`): **Rise from rock** = the cut plane rising through the
model (docs/enhanced-graphics.md "Build-up"), **Drop-in** = the default of the Enhanced / 3D presets (Original:
Rise; not part of the preset match; struct default Rise, so one-frame runs stay as before). Since 2026-11-16 the
presets use Assemble instead (next section); Drop-in stays selectable.

Driven by the original's build-up counter exactly like Rise (`render::buildupProgress`, smoothed between ticks):
the same duration, a pose that is a pure function of the counter (selling plays it backwards: the lamps go
out, it folds and lifts off). Timeline over the progress p (`render/building_dropin.hpp`):

| p | what |
|---|------|
| 0 .. 0.24 | falls folded, accelerating, from 110 px + its height; a soft shadow grows under it (Effects ground mark) |
| 0.24 | lands: a short squash of the folded box; dust ring rolling out of the footprint, billows at the edges, pebbles (each kicks a puff where it lands), a ring of pushed sand, a darker patch that fades over 3.2 s; the thud = S_BUILDCONC (the original's concrete placement sound), positional, one per frame, only landings in view |
| 0.31 .. 0.92 | unfolds: `model_vs` cuts the model into four height bands, folded to 28 % each, extending in turn from the lowest (ease-out-back overshoot) - a telescoping unfold; the footprint spreads from 90 % to full size in the second half |
| 0.84 .. 1 | the lamps (`fx_light` anchors, scene lights) and the emissive surfaces fade in |

- The construction yard (an MCV deploying where it stands) does not fall: it unfolds from the ground with a
  lighter puff. Walls and concrete slabs keep the Rise path; buildings without a model keep their billboard build-up.
- The models have no articulated parts (the glTF nodes are `base`, `main`, `glow` and `fx_*` anchors), so the
  unfold is generic (height bands in the vertex shader), not per-node. Per-node animation (towers, cranes) needs
  named sub-nodes in the packs first.
- Code: `render/building_dropin.*` (the pose, `DropInSource`), `ModelRenderer::buildingPlacement` (lift, squash,
  spread - so anchors follow), `ModelRenderer::collect` (unfold uniform = `skin.y/z` of the model vertex block;
  MSL `unfoldY` / HLSL `UnfoldY`), `render/effects_dropin.cpp` (dust, marks, `Effects::dropInImpacts()`),
  `SceneLights::setDropIn` (lamp fade), `Session::playDropInSounds`.
- Hook for the Reimagined cinematic particles: `Effects::setDropInDust(false)` drops the built-in burst; the
  landings are listed every update in `Effects::dropInImpacts()` (footprint, cell, sand colour).
- Checking it: `D2K_BUILDUP=0g D2K_BUILDUP_AT=27,12 D2K_BUILDUP_ROW="REFINERY,HEAVY FACTORY" D2K_BUILDUP_HOUSES=1
  ./build/d2k --map H5V1.MAP --graphics 3d --models3d new --effects modern --reveal --zoom 3.2 --camera-tilt 50
  --at 30 14 --building-placement dropin --record DIR --frames 120` (the gallery of the `D2K_BUILDUP` check, placed
  at a cell, with its own row of buildings), `D2K_BUILDUP=<p>` for one pose.
- The 3D picture with Rise is not bit-identical to before: the changed model vertex shader compiles a little
  differently (a few hundred shadow-edge pixels differ); Original / Enhanced screenshots are byte-identical.

### Rise from rock (Building placement: Rise from rock, 2026-12-10)

Graphics: 3D with building models, Settings "Building placement" Rise from rock (`buildingPlacement=rise`, the Original
preset's choice). TAK02 (Discord): "pls make 'rise from rock' actually rise from rock like in D2k" - before, the 3D Rise
was a cut plane rising through a standing model (cyan scan lines above it, a warm band below), which read as a hologram,
not as a building coming out of the ground. Now the model itself rises, like the 1998 build-up frames.

Driven by the original's build-up counter like Drop-in / Assemble (`render::buildupProgress`, smoothed between ticks):
the duration is exact, the pose a pure function of the counter, selling plays it backwards (it sinks back into the rock).
Timeline over the progress p (`render/building_rise.hpp`):

| p | what |
|---|------|
| 0 .. 0.10 | the ground heaves: a dark patch of broken rock over the footprint, cracks running out of it, grit and puffs kicked up |
| 0.10 .. 0.92 | the model rises from fully buried (its height + 1.5 px below its foundation) to standing, eased at both ends, with a small rumble (sub-pixel horizontal shake); dust rolls out round the base, small rocks fall off the walls coming up (each kicks a puff where it lands), earth heaps round the edge |
| 0.92 | seated: a last soft ring of dust |
| 0.86 .. 1 | the lamps (scene lights, emissive surfaces) fade in; the rock dust on the walls and the ground marks clear |

- The clip: `ModelRenderer::buildingPlacement` lowers the body (so anchors and effects follow it); `model_fs` /
  `model_pbr_fs` (MSL and HLSL) discard what is below the building's ground (`walkMode.z < 0` = Rise: y = the clip
  height, -z = the rock dust band's height, w = its share). The walls just above the ground carry rock dust with a broken
  top edge; the inside of the model seen through the cut is drawn as rock.
- Shadows: the projected shadow and the sun shadow map undo the lowering and squash the model to the share out of the
  ground (`Draw::riseSink`, `buildK`); the projected shadow fades in with it.
- Effects: `render/effects_rise.cpp` (`Effects::setRise`, `RiseSource` = the model renderer); scene lights fade the
  lamps in through `buildingDropIn` (the same curve as Drop-in).
- Walls rise too; concrete slabs keep the cut plane; buildings without a model keep their billboard build-up.
- Checking it: `D2K_BUILDUP=<p> ./build/d2k --map H5V1.MAP --graphics 3d --models3d new --effects modern --reveal
  --zoom 3 --camera-tilt 50 --at 59 15 --building-placement rise --screenshot out.bmp` (the Ordos base); the particles
  need a few frames (`--record DIR --frames 40`).

### Assemble build-up (Building placement: Assemble, 2026-11-16)

Not original, render only, Graphics: 3D with building models (the art pack's and, with Reimagined, the
`models-reimagined` ones). Owner: Drop-in "doesn't look good" - buildings should be built up from the ground
part by part like in *Defcon Zero* (reference analysis: d2k-compare/building-assemble/README.md (private review notes)).
Settings "Building placement" Rise from rock / Drop-in / **Assemble** / On site (settings.ini `buildingPlacement`
rise|dropin|assemble|site, `--building-placement`); Assemble is the Enhanced / 3D presets' default (Original: Rise;
not part of the preset match). A settings.ini from before that names the Enhanced / 3D preset and still has the
old preset default `dropin` (no `buildingPlacementRev=2` marker, written since) moves to Assemble.

Driven by the original's build-up counter like Rise / Drop-in (`render::buildupProgress`, smoothed between
ticks): the duration is exact, the pose a pure function of the counter; selling plays it backwards.

- **Parts** (`render3d/model_assembly.*`, once per building model at upload): the packs' models are one mesh,
  but made of 100-300 separate pieces (triangle islands sharing no corner). Corners are welded (1/64 px,
  union-find), pieces smaller than 7 % of the model (or < 8 triangles) go into the piece that holds them, then
  the smallest groups merge into their nearest neighbour until sqrt(triangles) / 7 (6..22) parts remain
  (~16 per model in opend2k-redesign). A model of one piece falls back to 3-6 height layers that extrude in turn
  (a rising cut with a glowing edge). Each part gets a motion: on the ground and big / central -> **Extrude**
  (grows out of its foot behind a glowing cut), small outer ground pieces -> **Slide** out of the core, thin tall
  ones -> **Hinge** (swing up from lying outward), raised wide / flat ones -> **Lower** (lowered in with a small
  bounce), raised towers -> **Telescope** (rise out of the roof, a hot ring where they come out). Order:
  bottom-up (foot height + a quarter of the height), side pieces later; windows overlap (2.6 / n of the span),
  a part never starts before what it stands on has nearly arrived; all fitted into progress 0.05 .. 0.90.
- **Vertex data**: the model vertex grew by 20 bytes (attribute 8 = the part's foot xyz + parameter, attribute 9
  = UBYTE4_NORM t0, duration, motion, direction; 0 = no part, units). Other meshes of the model (house, turret,
  pose variants, the Reimagined `_lod1`) take the part whose box holds each triangle.
- **Shaders**: `model_vs` / `model_shadow_vs` (MSL `assemble`, HLSL `Assemble`; skin.w = 1 + progress, 0 = off -
  the plain path is unchanged): a part before its window collapses onto its foot (not drawn), moves during it,
  stands after it; the varyings pbr.z / pbr.w carry the cut-edge distance and the seat weld glow, which
  `model_fs` / `model_pbr_fs` add to the build-up band glow (orange, 55 % on the cut caps). The sun shadow map
  and the projected shadows move with the parts.
- **Effects** (`render/effects_assemble.cpp`, Modern effects; `render::AssemblySource` = the model renderer,
  `Effects::setAssembly`): a glowing amber survey outline with bright corners on the footprint (fades by 0.24),
  dust rising along the footprint when the work starts and drifting round the base while it goes on, a darker
  worked-ground patch; sparks along the rising cuts / telescope rings; where each part seats a weld flash
  (light), a spark burst and (ground pieces) dust. Barracks (any house: building group name contains `BARRACKS`)
  are not welded (owner, 2026-12-03): no cut sparks, no seat sparks, no weld flash, only the dust. The lamps (`fx_light`, emission) fade in from 0.84 (the
  scene lights read it through `DropInSource::buildingDropIn`).
- **No animation for buildings that already stand**: the model renderer settles every building in build-up when
  it first sees a world and after `ModelRenderer::settle()` (Session: a new world, a loaded save), so a mission's
  start and a save load show them finished (Rise / Drop-in unchanged); `D2K_BUILDUP` checks are exempt.
- Walls and concrete keep the Rise cut; buildings without a model keep their billboard build-up; Enhanced 2D is
  unchanged.
- Checking it: `D2K_BUILDUP=0g D2K_BUILDUP_AT=27,12 D2K_BUILDUP_ROW="REFINERY,HEAVY FACTORY,WIND TRAP"
  D2K_BUILDUP_HOUSES=3 ./build/d2k --map H5V1.MAP --graphics 3d --models3d new --effects modern --reveal
  --zoom 2.4 --camera-tilt 50 --at 31 18 --building-placement assemble --record DIR --frames 150`
  (+ `--reimagined on` for the Reimagined models); `D2K_BUILDUP=<p>g` for one pose.

### On-site construction

Choose **Building animation → On site** under Graphics → 3D, or pass
`--building-placement site`. With Enhanced 2D the option is in Graphics → Effects
and needs [redesigned building art](enhanced-graphics.md#build-up).

Two tracked carriers roll in along the edges of the site and deploy four
temporary steel panels. The panels withdraw as the foundation takes shape.
Two half beams meet above the site. The trolley lowers its lifting bar,
then the bridge splits before the masts descend. The crane follows the highest
accessible roof section that descends within its travel window. If the
model has no suitable section, the lifting head runs over the roof instead.
Sales unwind the same pose in reverse. The animation uses the existing
build counter. Power, construction time, placement, concrete, collision,
fog and the network rules are unchanged. The crane cannot be targeted.

The crane kit is built locally from `src/render/site_crane.cpp` once the option
is enabled. Its parts share the building's visibility, shadows and lighting.
Models still use the Assemble animation. Walls, slabs and buildings with
no model keep their normal behaviour. Run `site_crane_test` to check the
counter, retraction, roof travel, 2D sections and mesh limits.

### Smooth driving in 3D (2026-11-15)

With Smooth driving on (Options → Graphics → Effects row, on in the Enhanced / 3D presets; docs/STATUS.md
"Smooth driving", `render/smooth_drive.*`) the unit models get the same drawn path and facings as the 2D
sprites (`ModelRenderer::drawnFacing` prefers `SmoothDrive::out`, also with Classic effects; the Effects'
`UnitVisual` facings are replaced too, so muzzles / headlights / cinematic effects follow). 3D-only extras:
- **Wheels**: glTF nodes named `wheel_*`, `sprocket_*`, `idler_*` (the built-in `new` models: combat tanks,
  trike, harvester) turn about their local x axis (the axle) by the distance driven / their radius
  (`ModelRenderer::wheelPalette`: the farthest vertex bound to the node from the axle; the radius and the
  node's rest matrix are found once per model). The unit gets its own skinning palette (identity for every
  other node; no cache, appended to the frame palette, no allocation once it has grown). An animated pose
  (a docking harvester) keeps its own palette. Tracks are geometry without a texture: nothing to scroll.
- **Rock bob**: Vehicle animation: Modern adds a low suspension bob (≤ 0.35 px lift, ≤ 0.7° pitch, two
  waves of the distance driven) while driving over rock - 3D only (`VehicleMotion::update(..., bumps)`);
  2D would draw it as whole-pixel hops.
- **Slopes** were already followed (`unitPlacement`: the terrain normal from ±8 px samples).

### Hook for real models

`render3d::ModelHook` (renderer3d.hpp): `active()`, `hasUnitModel(type)`,
`hasBuildingModel(type)`. `Renderer3D::setModelHook` installs it; objects whose type has a model
are skipped by the sprite path (billboard, shadow, base) and left to the model pass, and
`yawUnlocked()` = `active()`.

## Camera and input

**Tilt with zoom** (Settings::tiltWithZoom, Options -> Graphics -> 3D, settings.ini `tiltWithZoom`, `--tilt-with-zoom on|off`
in screenshot runs; on in 3D (Reimagined) / 3D Classic, off in Original / Enhanced; TAK02, Discord, as in Emperor: Battle for
Dune): zoomed out the camera looks down steeply, zooming in lowers it towards the horizon. `Camera3D::tiltForZoom(zoom)`
(zoom in points) is a smoothstep over log(zoom) from 0.5x (0.52 rad, 30 degrees from vertical) to 6x (1.08 rad, 62 degrees);
1x gives 0.63 rad, about the old default 0.61. The session shows `camTilt_ + (curve - kDefaultTilt)`: the manual tilt (Ctrl +
wheel, middle drag, Page Up / Down) is an offset on top, Home resets the offset, the manual clamps leave room so the shown
tilt stays within kMinTilt..kMaxTilt (0..66 degrees) and the Camera3D tilt easing smooths the changes. Everything (picking,
minimap footprint, scroll clamp) uses the camera's shown pose, so they match. An explicit `--camera-tilt`, `previewCamera` and
camera-move scripts (`tilt=`) are absolute (no curve), so demo screenshots and clips stay reproducible. Render only.

**Zoom-out limit** (Settings::zoomLimit, Options -> Graphics, settings.ini `zoomLimit`, `--zoom-limit free|wider|original`;
Nixon / Polf-h7t / TAK02; the 2D side and the areas: docs/enhanced-graphics.md "Zoom-out limit"; `render/zoom_limit.hpp`):
in 3D the capped area is the camera's ground FOOTPRINT. The camera's right vector is level, so the footprint is a
trapezoid: with tilt t from vertical, half field of view a (15 degrees) and distance d (= viewH / zoom / (2 tan a)), the
near / far edges are 2 aspect tan(a) d cos(t) cos(a) / cos(t -/+ a) wide and lie d cos(t) (tan(t + a) - tan(t - a))
apart (`groundFootprintFactor`, in units of (viewH / zoom)^2; straight down it is the 2D view's area; the yaw only turns
it). `Session::zoomLimitMin()` finds the zoom whose footprint fits at the tilt the camera would show there (Tilt with
zoom lowers the camera as it zooms in, so it steps up from the zoom-out end until it settles; the manual tilt and
`constrainPose` included). Tilting towards the horizon therefore brings the camera closer. With a limit on the shown
tilt is also capped (Nixon's "tighten the viewing angle"): Wider 55 degrees, Original 45 degrees from vertical
(`zoomLimitMaxTilt`; Free keeps kMaxTilt, 66; the default tilt is 35, Tilt with zoom's zoomed-in end 62), applied to the
manual tilt clamp and to the pose. The 3D Classic preset sets Wider (the original look in 3D), Enhanced / 3D Free.
The minimap footprint is the camera's, so it matches. Render only.

The session keeps its 2D camera (`cam_`: top-left + zoom) as the source of truth for the look-at
point (the view centre) and zoom, so the minimap, `--at`, mission "change viewport" events, saves,
scroll clamping and centring on the base work unchanged. Yaw and tilt are session state too
(`camYaw_`, `camTilt_`). The minimap's view frame is the camera's ground footprint
(`Session::viewFootprint3D`: the visible battlefield's edges through `Camera3D::groundPoint`, on the
flat plane through the look-at point, rays past the horizon stopped at the far plane, clipped to the
map), a trapezoid turned with the yaw; a minimap click puts the clicked point under the visible
centre (`Session::centreViewOn`, yaw / tilt kept). The scroll clamp turns the view's half extents
with the yaw, so every map edge stays reachable at any yaw (yaw 0 = the 2D clamp; with Reimagined's World beyond the map on, 5 cells past each edge -
"World beyond the map"). `Camera3D` eases towards that pose (~60–90 ms time constants; snapped on
the first frame, loads, restarts and graphics switches). Distance = the 2D zoom's visible height at
a 30° FOV, so zoom levels match the 2D mode at the look-at point.

| Input | 3D action |
|---|---|
| arrows / edge scroll / right drag | pan along the screen axes (turned by the yaw) |
| wheel | zoom towards the terrain point under the cursor (0.3–4) |
| Ctrl+wheel, Page Up / Page Down | tilt (sprites: 20°..50° from vertical; models: 0..66°) |
| Q / E (Modern controls) or , / . (any controls) held, middle drag (x) | rotate — only with 3D models; sprites lock the yaw to north-up |
| middle drag (y) | tilt |
| Home | back to north-up, default tilt (35°) |

**Sprite mode camera limits** (`Renderer3D::constrainPose`, applied to the session's yaw / tilt
every frame): the sprites are pre-rendered from one direction, so turning the camera only
rotated the terrain under cards that kept facing the viewer ("the textures stay in place").
Without models the yaw is fixed at 0 and the tilt kept at 20..50° from vertical (default 35°),
where upright cards still read as the 2D art. A `ModelHook` reporting `active()` unlocks yaw
and the full tilt range.

Every screen → world conversion of the session goes through `Session::screenToWorld`: 2D = the old
`cam_.x + x / zoom`; 3D = `Renderer3D::pick` (ray from the eye through the pixel, marched over the
heightfield + bisection). **Picking**: the object drawn under the cursor wins, nearest first along the
ray; the ground point only when nothing is hit (or a ridge is nearer). Building models: ray against
their triangles (rest pose, through this frame's body / turret placement; `ModelHook::rayBuilding`,
per-model boxes of 32-triangle runs keep it cheap) - a hit returns the centre of the building's
footprint cell nearest the hit (cells without a unit on them first), so a click on any visible part
of the model - a tower or chimney rising over the ground behind it, an overhang - targets the
building exactly as a click on its cells in 2D (attack, dock, repair, select, sell, cursor). Units:
their model's box (`ModelHook::rayUnit`), else a screen radius around their ground point; returns the
unit's exact position. Before this a tall model's upper part picked the ground behind it: Ctrl-click
gave an attack-ground order on an empty cell (the red ring; the units do fire there, as the original's
AttackTile 0x496ff0 - `testForceAttackGround`), a plain click a move. `D2K_PICK_LOG=1` logs every pick
and the order a battlefield click gave. Selection boxes test the units' projected positions against the screen rectangle. So
selection, orders, Ctrl-attack, repair/sell/target modes, building placement, cheat spawning,
rally clicks and the cursor choice all work as in 2D.

Command line (reproducible shots): `--graphics 3d --camera-tilt DEG --camera-yaw DEG` (clamped as
above) with the usual `--map/--at/--zoom/--ticks/--reveal/--screenshot/--frames`.

## Performance (lights)

Clustered lights (2026-11-14, "Dynamic lights" above), M4 Pro, VSync off, windowed, the owner's 3D settings,
p50 frame time (fps); before = the 48-light block with 10 lamp slots at 5K / ~11 on the built-in display:

| scene (3D resolution) | lights in view after | before | after |
|---|---|---|---|
| LG 5120x1924, SAVE4 night (100 %) | ~58 | 13.37 ms (75) | 13.39 ms (75) |
| LG 5120x1924, SAVE4 dusk (100 %) | | 13.39 ms (75) | 13.44 ms (74) |
| LG 5120x1924, SAVE5 night (100 %) | | 10.40 ms (96) | 10.09 ms (99) |
| LG 5120x1924, SAVE5 dusk (100 %) | | 10.45 ms (96) | 10.07 ms (99) |
| built-in 3456x2100, SAVE4 night (Auto) | | 9.02 ms (111) | 9.23 ms (108) |
| built-in 3456x2100, SAVE5 night (Auto) | | 6.07 ms (165) | 5.94 ms (168) |
| LG 5120x1924, H5V1 + ~330 tanks night (100 %) | 237 | 19.05 ms (52) | 17.86 ms (56); no lights 16.45 |

Every lamp in view is lit now at the same or lower cost (the grid visits ~0-13 lights per pixel where the old
block looped over all of them). The rest of the army scene's frame is its 330 tank models. Scripts, logs and
pictures: d2k-compare/many-lights/README.md. (private review notes)

## Performance (2026-11-14: 5K ultrawide, the owner's saves)

Owner: "in 3D on this Mac it works slowly" (M4 Pro; LG UltraWide 100 Hz, 5120x1924 px at Render resolution
Full; built-in 120 Hz XDR; the 3D preset, Quality High). Measured with `D2K_FRAME_LOG` (+ `D2K_DISPLAY`,
`D2K_QUIT_AFTER`), VSync off, windowed, Xcode's Metal System Trace (`xctrace record --template 'Metal System
Trace' --attach PID`) for the GPU split; numbers and the scripts' description: d2k-compare/3d-perf/ (private review notes)
README.md. The GPU was the whole cost (CPU 1-2 ms a frame). What it was and what changed:

- **Rocks drawn without culling** (the faithful terrain's ~1000 loose stones, ~1.4k triangles each, twice a
  frame: shadow map + scene, ~6 ms of vertex work). `DesignedTerrain::cullRocks`: per frame the instances in
  the camera's frustum and in the sun's (the shadow map's) are copied into two small instance buffers
  (`viewRocks()` / `shadowRocks()`); the full set only until the first upload. -8 ms on the 5K view.
- **terrain3_fs** (the faithful terrain's fragment shader, by far the biggest per-pixel cost): skips work whose
  result is known to be zero - the spice field (9 taps + 15 noises + the mound spots) where no spice lies
  within reach, the slope / rim guide taps (6 bicubic reads = 30 taps) where no relief lies within reach (both
  as flags per cell in the spice texture's B / A channels, `DesignedTerrain::buildSpiceTex`, dilated by the
  taps' reach), and (MSL) whole SIMD groups under full shroud / off the map (`simd_all`). Picture identical
  (screenshot diffs: only moving units differ). -7 ms on the 5K view.
- **Model textures had no mipmaps** (1-2k textures on units a few dozen pixels big: cache misses, shimmer).
  Now a full mip chain + trilinear sampling; opaque models also draw through a pipeline without blending
  (`meshOpaquePipe_`: blended fragments are never hidden-surface-removed on Apple GPUs). A busy base with a
  few dozen tanks: 21.0 -> 13.9 ms at 100 %.
- Indexed model meshes (equal corners shared at upload: 3.9 M -> 1.2 M vertices for the redesign pack).
- **3D resolution** (Options -> Graphics -> Quality, `resolution3d` auto|100|75|50, `--resolution3d`; not part
  of Quality): the 3D pass at a share of the view's pixels per axis, scaled up into the view (the UI and the
  overlays stay sharp). The targets are allocated at the largest share and a smaller one renders into their
  top-left part (viewport), so the share can change every frame without a hitch. **Auto**
  (`platform/resolution3d.hpp`): 100 % up to 3.5 MP (MSAA 4x; 4.5 at 2x, 5.5 without; 6 / 7.5 / 9 until
  2026-11-27, see "Performance (2026-11-27)" below), so a 5120x2160 ultrawide's 4480x2160 view starts at 60 %;
  then while the frames are GPU-bound and slower than the display rate it steps down 5 % at a time (to 50 %;
  never while the window is unfocused / minimized and throttled on purpose), and after steady frames probes
  a step back up (waiting longer after each failed probe).
  One-frame runs keep the cap (reproducible). Render resolution (the whole window: Full / Half) is untouched.
  Since GitHub #7 (JacksonAllan, Vulkan + fullscreen 50 % stepping down to a blurry quarter of the screen): Auto's floor
  is half of the window's REAL pixels (`floorFor(outputShare)`, outputShare = `renderScaleFactor()`, the fullscreen
  scale / Render: Half on Windows), so an already halved drawing keeps the 3D pass at 100 %; and a run of three steps
  down without a 3 % gain in frame time (frames limited by the present / vsync, not by the pixels) is taken back and
  held 20 s (doubling to 2 min). **3D upscale** (`upscale3d` smooth|sharp, `render3d/upscale_mode.hpp`): Sharp samples
  the scene picture with nearest filtering when the view is a whole multiple of it on both axes (50 %, 25 %).
- Quality High stays the 3D preset's default: MSAA 2x saves ~15 % at the same resolution, but Auto's lower
  share costs less in sharpness than the jaggies of 2x on the models.

Motion (owner: "tank movements not smooth"): the unit models now turn by the eased facing of the Modern
effects (`Effects::unitVisual`, as the 2D sprites, headlights and muzzles do; `ModelHook::setEffects`) instead
of the 32 simulation steps; positions were already interpolated between ticks (render/motion.*). Vehicle
animation: no idling tremble and no random bumps (see docs/enhanced-graphics.md "Vehicle animation").

## Performance (2026-11-27: Mac, 3D Reimagined at 5K)

Owner: 3D "a disaster" on the Mac - hot, fans loud, fps dropping (M4 Pro MacBook + LG ULTRAWIDE 100 Hz,
fullscreen 5120x2160, 3D Reimagined preset: MSAA 4x, HDR, photo terrain, ambient occlusion, sandstorm shroud,
VSync on, frame limit 120). Measured in a RelWithDebInfo build with the owner's settings.ini (D2K_PREF_DIR),
`D2K_FRAME_LOG` + `D2K_QUIT_AFTER`, `D2K_GPU_TIMING=1` (the 3D command buffer's GPU time, submit -> fence),
the in-run A/B switches (`D2K_SANDSTORM_AB` / `D2K_SSAO_AB` / `D2K_PHOTO_AB` / `D2K_CLUTTER_AB` /
`D2K_SAND_DRIFT_AB`) and `xcrun xctrace record --template 'Metal System Trace' --attach PID` for the GPU time
per render pass. Other agents' builds and recordings shared the machine during parts of it: +-1-2 ms noise,
so the decisions rest on in-run A/B pairs and on before / after runs back to back.

Where it went (5120x2160, the 3D view 4480x2160):

- **The GPU, not the CPU.** CPU 0.8-1.5 ms a frame (update + render), 13-26 % of one core for the process;
  the rest of every frame was the wait for the GPU.
- **The 3D pass costs ~2 ms per MP at MSAA 4x** on top of ~4 ms that does not scale with it (vertex work of
  the shadow / depth / scene passes, the UI and the tone-map compose at the output size). At Auto's old start
  (75 %, 5.4 MP) the 3D command buffer took ~14.5 ms; the dynamic part walked down to its 60 % floor and still
  missed 100 Hz (H5V1 64 fps, 2PLAY1 battle 55 fps).
- Per feature at 60 % (in-run A/B, GPU ms): sandstorm shroud 2.6 (at 75 %: 3.9 - the full-resolution composite
  and the half-resolution march both scale with the scene), ground clutter 0.66, ambient occlusion 0.14, photo
  terrain ~0, sand drift ~0.
- **Frames rendered for nothing:** with VSync on, presents ran at ~119 per second against 100 vsyncs (the
  compositor keeps the newest frame per refresh and hands the drawables back early); the frame limit 120 was
  above the display's rate, so nothing capped the loop.
- The whole-window half-float canvas (an SDR display with display adjustments) is cheap on Apple GPUs: a 10-bit
  canvas instead changed nothing measurable (tried, not kept). The model LODs and the rest of the passes were
  not the cost either.

Changes: the frame cap under VSync is always the display rate x1.02 (`platform/frame_pacing.hpp`; also with a
higher frame limit; the safety cap and throttles sleep instead of spinning); Auto's budget 3.5 MP at 4x (floor
50 %, no stepping down while throttled).

| 5120x2160 fullscreen (Auto) | before: fps, avg / p99 ms, 3D share | after |
|---|---|---|
| H5V1, sandstorm | 63.6, 15.7 / 22.1, 60 % | 102, 9.8 / 10.7, 60 % |
| H5V1, storm off | 70.5, 14.2 / 17.9, 60 % | 102, 9.8 / 10.6, 60 % |
| H5V1, tilt 62 yaw 35 | 87.4, 11.4 / 13.6, 60 % | 102, 9.8 / 10.4, 60 % |
| 2PLAY1 battle (bases, units) | 54.7, 18.3 / 29.9, 60 % | 68.2, 14.7 / 15.7, 50 % |
| **1920x1200 window, 120 Hz built-in** | | |
| H5V1, sandstorm | 115, 8.7 / 12.1, 85 % | 120, 8.3 / 11.0, 100 % |
| 2PLAY1 battle | 120, 8.3 / 9.9, 100 % | 120, 8.3 / 9.8, 100 % |

Volumetric sandstorm v2 (volstorm2: temporal resolve, 8 steps / 6 above 1.3 MP half-size), measured after
the rebase with `D2K_GPU_TIMING=1 D2K_SANDSTORM_AB=1` against the flat storm: 1920x1200 window (100 %) +0.57 ms,
5120x2160 fullscreen (Auto 60 %, 3.5 MP) +1.88 ms. The step count hardly matters there (6 steps: 1.80 ms,
8: 1.91 ms) - the full-resolution composite / resolve is most of it, and it already shrinks with the 3D
resolution, so the steps stay as they are. With it, H5V1 at 5K holds the display rate (99.3 fps, p99 11.1 ms;
Auto settles at 55-60 %).

("102 fps" is the x1.02 cap on the 100 Hz display: every refresh gets a new frame, none is wasted.) The
battle scene stays GPU-bound at 5K: its scene pass alone takes ~9.5 ms at 50 % (many building models, units,
effects). A stronger GPU can take a fixed 75 % / 100 % (Options -> Graphics -> 3D resolution); Frame rate
limit 60 halves the heat on a 120 Hz display for those who prefer quiet.

## Performance (M4 Pro, 120 Hz, 1728x1080 window)

After the depth / shroud / effects pass: 4PLAY1 skirmish, `--battle --ticks 8000`, AI base
close-up at zoom 1.5, Modern effects, 600 frames: 3D CPU update+render avg 0.86 / p95 2.10 ms
(Enhanced 2D 0.54 / 1.31 ms), frames locked to vsync (avg 8.33 ms) in both.

Stage 1 numbers:

`--frames 600` on 4PLAY10 (128x128, 4-player skirmish, `--battle`, revealed):

| Mode / view | CPU update+render avg / p95 | Frame avg / p50 |
|---|---|---|
| Enhanced 2D, zoom 1 | 0.55 / 1.28 ms | 8.41 / 8.33 ms |
| 3D, zoom 1, tilt 40° | 0.44 / 1.44 ms | 8.38 / 8.32 ms |
| 3D, zoom 0.45, tilt 60°, yaw 30° (most of the map) | 0.46 / 1.60 ms | 8.40 / 8.33 ms |
| 3D, after 6000 ticks (AI bases built), zoom 0.4, tilt 55° | 0.86 / 1.32 ms | 8.54 / 8.33 ms |

All locked to the 120 Hz vsync; the only long frame is the first one (texture warm-up + the forced
renderer submit).

## Limitations (stage 1)

- Sprites are the 2D art: billboards do not foreshorten with the tilt (a building's image is a
  little taller than its foreshortened footprint at 50°), and buildings show their one 2D view.
- Overlapping billboards sort per object (no per-pixel depth between sprites); a unit right behind
  a building is hidden by it (as in 2D). Particles are not depth-softened (no depth read-back
  with MSAA); they are depth tested like sprites.
- A few effect trails store their 2D drawn point (y - height) as ground position, so rocket smoke
  sits a few pixels north of the rocket's ground track at high tilts.
- Original shroud edges are not used (always the soft mask).
- Heights are a heuristic from the flags (map makers' impassable decoration on rock becomes
  outcrops; bridges become raised causeways).
- Metal only (MSL); camera yaw/tilt is not saved in save games.

## Next: real 3D models

- **Format**: glTF 2.0 (`.glb`) loaded with **cgltf** (MIT, single header) — meshes, PBR materials,
  skins and animations; Blender exports it, AI image-to-3D tools produce it.
- **Pack layout**: like art packs, `<pack>/models/<unit|building>/<template name>.glb` (+ a
  `models.ini` with scale / pivot / turret node / muzzle points), anything missing falls back to
  the billboard sprite — so models can arrive one by one.
- **House colours**: a mask texture (or a material named `house`) whose luminance is tinted with
  the house's COLOURS.BIN ramp in the shader (the same rule as art packs' `.house.png`).
- **Animation**: rigid node animation is enough for most: body yaw = facing (32 steps → smooth),
  turret node yaw = facingTurret, recoil on `kFired`, harvester unload / refinery / building
  animations as glTF clips driven by the existing counters (`animFrame`, `buildupCounter`,
  `animCounter`); infantry as skinned clips (walk / fire / die by `animType`).
- **Rendering**: instanced draws per model, a real shadow map (directional, PCF) for models and
  terrain (replacing the baked terrain shadows and the sprite shadow decals), depth-written opaque
  passes, then the billboards / effects; selection outlines from the model silhouettes.
- **Done (first models): docs/3d-models.md** — "3D models: New (art pack) / PS1 (disc)" (Sprites removed 2026-11-13):
  the PS1 disc's models decoded at runtime, glTF packs via cgltf, the AI image-to-3D experiment.

### Smoothed flight height (panfly, 2026-11-27)
Carryalls / ornithopters / frigates (Reimagined and Classic, render only) no longer take the stateless flight ground
at face value: `FlightSmoother` (render3d/flight.hpp, one per drawn flyer, stepped once per frame from
`Renderer3D::collect`) targets the highest terrain over a footprint ring slid up to 112 px ahead along the drawn
heading (and the map-wide cruise level), and eases to it through a critically damped spring (omega 3.4 up / 1.3
down, rate limited 70 / 32 px/s, floored at the footprint's current maximum). It climbs before a cliff and settles
gently after. Cargo takes its carrier's value; ghost flyers inherit their craft's. Landing / pickup / drop-off still
blend to the exact ground from 50 px of sim altitude down, unchanged. `D2K_FLIGHT_LOG=1` logs plain / stateless /
smoothed ground per frame (A1V1 carryall run up the rock spine: stateless 66 px/s peak change, smoothed 9 px/s).

## Input check (enter orders through the real input path)

`D2K_INPUT_CHECK=1 ./build/d2k --map H5V1.MAP --graphics 3d|enhanced --frames 9000 --screenshot x.bmp` (`src/platform/input_check.cpp`):
places a repair pad, a refinery, a damaged tank and a harvester, then for 9 camera poses (tilt 66/38/22/0, yaw 0/40/180; Original left
click and Modern right click) sends synthetic SDL mouse events through `Session::handleEvent` over a grid of screen points on each
building (its 3D model included) and checks the order is queued and the cursor is Enter; finally real docking is run. Exit code 0 =
pass. A unit drawn in front of a cell takes the click (as in the original), so it is not counted as a failure.

Run with `D2K_INPUT_CHECK=mcv` to check only deployment on H5V1.MAP. The test tries both control schemes,
sites with and without room, the edges and centre of the MCV, a quick second click and a small pointer slip.
It also checks that selection, a drag and clicks with Shift or Ctrl never issue a deploy order. In 3D only
points where the cursor actually picks the vehicle count towards this check.

## Stereo (side by side / top-bottom)

Requested by PKgamer425 (GitHub #31, discussion #26), rodion-dolin (discussion #26: plays on a Quest 3) and JinXter
(Discord "VR mode (diorama view of Arrakis)"). This architecture is **rodion-dolin's** (OpenD2K/opend2k PR #75, the
per-view depth reuse and the once-per-frame model sort from #76), ported onto dev on 2026-12-10 in place of dev's first
stereo step (2026-12-06: a Graphics -> 3D option, one UI layer over two session-level eye renders). The port kept the
first step's settings key and values, folded its World scale into Eye separation, and took in the review points of
2026-12-08 / 12-10 (eye-relative mouse and touch, per-eye model visibility, mouse confinement).

An optional stereo output: two pictures in one output frame, side by side or top-bottom, for a VR headset's theatre /
desktop view or a video player with a stereo mode, a 3D TV or projector, or free viewing. Off by default, not part of
a graphics preset, independent of the graphics mode; safe mode turns it off. Only the 3D view has depth: it is rendered
from two eye cameras - geometric stereo, every eye a real render of the scene, not a depth-buffer reprojection. The UI,
the menus, the movies, the Original / Enhanced 2D views and the 3D view's Classic view (Tab) are flat: the same
picture in both eyes, at screen depth.

### Settings

Options -> Graphics, the **Display** group (every tab), and the pause menu's Graphics tab: **Stereo** Off (default) /
Side by side (full) / Side by side (half) / Side by side (true aspect) / Top-bottom (full) / Top-bottom (half); while
it is on **Eye separation**, **Convergence** (outside 3D noted "3D only", still editable) and **Swap eyes**. Eye
separation and Convergence are also on the "Adjust on the battlefield" bar (3D, stereo on), applied live.

| Control | Default | Range | settings.ini | Command line |
|---|---:|---:|---|---|
| Format | off | 6 formats | `stereo3d` off / sbs-full / sbs / sbs-aspect / tb-full / tb | `--stereo` (the same names) |
| Eye separation | 50 % | 0..400 % | `stereoSeparation` | `--stereo-separation N` |
| Convergence | 100 % | 50..200 % | `stereoConvergence` | `--stereo-convergence N` |
| Swap eyes | off | on / off | `stereoSwap` | `--stereo-swap` (bare = on), `--stereo-swap on\|off` |

`sbs` / `tb` are the half (squeezed) formats - the names of the first stereo step (0.0.6-test1: `sbs`, `sbs-aspect`,
`tb`) keep their meaning; the preview builds' `sbs-half` / `tb-half` (and their `stereo=` key) are read too. The first
step's **World scale** divided the same eye distance as Eye separation, so it was folded in: a settings.ini with
`stereoWorldScale` loads as `stereoSeparation * 100 / stereoWorldScale` (clamped to 0..400; the key is not written
again), and `--stereo-scale` is gone. `--stereo-swap` alone no longer swallows the next flag.

### Formats

The game lays out every screen in one **logical frame** (`platform/pointer.hpp` `logicalFrameOverride`) and the output
of W x H pixels holds two pictures of it (`platform/stereo_layout.hpp`):

| Format | Logical frame | Each eye in the output | For |
|---|---|---|---|
| Side by side (full), `sbs-full` | W/2 x H | a half of the width, at its own pixels | viewers that take a full-width side-by-side frame |
| Side by side (half), `sbs` | W x H | the whole frame squeezed into a half of the width | 3D TVs / projectors and VR theatre screens in SBS mode: they stretch each half back |
| Side by side (true aspect), `sbs-aspect` | W x H | the whole frame at W/2 x H/2, its true aspect, centred in a half, black above / below | free viewing on a monitor (Swap eyes: cross-eye) |
| Top-bottom (full), `tb-full` | W x H/2 | a half of the height, at its own pixels; left eye on top | viewers that take a full-height top-bottom frame |
| Top-bottom (half), `tb` | W x H | the whole frame squeezed into a half of the height; left eye on top | 3D TVs / projectors in TB mode |

In the full formats the logical frame is half the output, so the UI is laid out for that smaller screen (a 1920 x
1080 output: 960 x 1080 per eye side by side). **Swap eyes** puts the right eye's picture in the first place (left /
top).

### Eye cameras

`render3d/camera3d.hpp` `Camera3D::stereoEye(side, separation, convergence)` makes each eye from the
centre camera: parallel view axes (no toe-in, so no vertical parallax), the eye moved `-B/2` (left) / `+B/2` (right)
along the camera's right vector, and an off-axis frustum.

- **B = 0.06 x D x Eye separation**, D = the camera distance derived from the zoom (`viewH / zoom / 2 /
  tan(fov / 2)`). Default 50 % = 3 % of D. B follows the zoom (the depth feels the same at every zoom) and does not
  depend on the frame's aspect (the full, half and true-aspect formats give the same eyes in world units). Linear: 100 %
  is twice the default depth. **0 % = a flat picture in the stereo format** (both eyes the centre camera, bit for bit).
- **Convergence** puts the zero-parallax (screen-depth) plane at **C = Convergence x D** (100 % = the ground at the
  view's centre; nearer things - the bottom of a tilted view, aircraft - come out, the far ground goes behind) by the
  projections' shift alone: the eyes stay where they are and the parallax between any two points (their relative depth)
  stays; every point's parallax moves by the same amount. Independent of Eye separation.
- The matrices (`Camera3D::eyeCamera(offset, C)`, offset = +-B/2): the view matrix changes only its x translation
  (`view(0,3) -= offset`: exact, no look-at rebuilt from rounded vectors); the projection gets
  `proj(0,2) = -proj(0,0) x offset / C` (C not nearer than 5 % of D), so a point on the centre axis at depth C lands on
  NDC x = 0 in both eyes. `ray()` adds the same shift, `ndcShiftX()` exposes it to the screen-space passes. Each eye's
  parallax at infinity is `proj(0,0) x B / 2 / C` in NDC x (`farParallax`).

### Frame: shared preparation, per-view rendering

`Renderer3D::render` is split in two (`render3d/renderer3d.hpp`); mono is `prepareFrame` + one `drawView` with the
centre camera.

- **`prepareFrame`, once per drawn frame:** everything that steps with the frame time or is the frame's own state - the
  terrain, the camera's easing (the centre camera), the collected objects and their sorted vertices, the particles,
  wrecks, flyers, the shroud's fade, the models' clocks, the lights (picked and faded with the centre camera), the
  storm's clock, lightning, gusts and its eased mask - the frame's uploads and the sun shadow map (the same shadows in
  every view). The culls to the centre camera (rocks, clutter, models, billboards, decals, tracks, lights, the shadow
  fit) keep both eyes' parallax margin: an eye sees a point at view depth d shifted by `p x viewW / 2 x |1 - C / d|`
  view px (p = the parallax at infinity), at most `p x max(1, 2 x Convergence - 1)` in NDC x for everything at least
  half the camera distance away, so neither eye loses anything at its edges. The result is kept in `FrameState` for the
  views.
- **`drawView(world, options, camera, slot)`, once per view:** the passes seen from that camera - its depth pre-passes
  (ambient occlusion, the storm), the scene, the particles' half-size pass, the storm, the submit and the picture into
  (0, 0, viewW, viewH) of the current render target with its tone map / bloom / grade / refraction / sun glare. `slot`
  is the scene target (0 or 1): the SDL_Renderer reads it only when it submits, so the two eyes of a frame take one slot
  each (a slot drawn again in the same frame first waits for the renderer: correct, but a stall). The first view
  records into `prepareFrame`'s command buffer.
- **The session's stereo frame** (`Session`, the 3D branch): `prepareFrame` once with the eyes' separation and
  convergence; the eye cameras from `camera().stereoEye`; then per eye, into that eye's layer: `drawView` (slot =
  the eye), the overlays under a `Renderer3D::ViewScope` with the eye's camera (health bars, group badges: they have
  parallax) and the effects' screen post. The world-anchored markers (order markers, co-op partner markers and pings,
  the placement footprint, the allies' footprints and pings, the 3D rally point, "Show last enemies") are drawn per eye
  the same way.
- **Models: one shared list, skipped per view.** `ModelRenderer::prepare` collects, poses and sorts the model draws once
  per frame with the centre camera; its screen culls are widened horizontally by the eyes' parallax margin
  (`ModelFrame::cullMarginX` = `cullMarginPx_`), so the list holds every model either eye may see, however large the
  separation. Each eye's `ModelRenderer::draw` (`ModelFrame::viewCull`, camera = that eye) skips the draws whose origin
  lies beyond its own view by more than the margin their collect cull used (`Draw::cullReach`). The sun shadow map
  (shared by the views) draws the whole list. Mono: margin 0, nothing skipped. Picking, `screenToGround` and the minimap's
  view footprint use the centre camera.
- **Off-axis shift in the screen-space passes:** the passes that rebuild view rays from the screen take the view's
  `ndcShiftX` - the ambient occlusion, the sandstorm (its rays and puffs; its temporal history is kept per slot, so each
  eye reprojects its own previous picture) and the sun glare's lens axis. HLSL (SPIR-V, DXIL) and MSL alike; with no
  shift (mono) they add exactly nothing.

### Compositing

`platform/stereo.{hpp,cpp}` `StereoOutput`. Each frame `App::beginStereo` sets the layout for the output's drawing size:
the logical frame's size, and the **flat layer** at that size (half float when the frame goes through the EDR / display
adjustment canvas, else 8-bit) as the frame's screen target. With Off, or if a layer cannot be made, the frame is mono.

- Everything flat (menus, movies, the 2D views, the 3D Classic view) is drawn into the flat layer.
- The 3D view (`Session`) draws the world per eye into the **eye layers** (`eye(0)`, `eye(1)`) and the rest of the frame
  (sidebar, top bar, minimap, menus, tooltips, messages, touch buttons, the game-drawn cursor) once into the **UI
  layer**, cleared transparent (8-bit when the layers are half float: SDL's GPU renderer samples only 8-bit RGBA with
  its alpha, and the UI never goes above SDR white). If the eye layers cannot be made, the 3D view is drawn flat.
- `App::composeStereo` -> `StereoOutput::compose`, once per frame, into the frame's real target (the canvas or the
  window): cleared black (the bars of true aspect, an odd size), then at each eye's rect the eye layer with the UI layer
  over it (premultiplied alpha: SDL's BLEND onto a transparent target leaves premultiplied colour, so the UI looks as
  if drawn straight over the world), or the flat layer in both places. Then `App::resolveFrame` applies the display
  adjustments / the EDR decode to the composed frame; an EDR screenshot composes before it reads the canvas.

### Input

**Eye-relative** (`platform/pointer.hpp` `eventToFrame`, `windowPointToFrame`): a position maps from the eye picture it
lies in - the left / right half for the side-by-side formats (true aspect: the letterboxed picture in that half), the
top / bottom half for top-bottom - onto the one logical frame both eyes show. The game draws its cursor into the flat /
UI layer (`App::drawCursor`), so it appears exactly under the real pointer in either eye, and a click or a **tap** on
a button lands on what that eye shows (touch: `TouchControls::handleEvent` maps the finger the same way). Motion deltas
and wheel / scroll units scale by the eye's factor (`windowToFrame`: as mono for the full formats, twice along the
squeezed axis for the half ones); warps (`framePointToWindow`) go into the eye the pointer is in. The safe area is the
whole logical frame while stereo is on. Crossing the middle, the pointer jumps from one picture's edge to the other's
(rodion-dolin compared a continuous whole-window mapping: no jump, but half the horizontal sensitivity in Full SBS).
The system cursor is hidden. The gamepad's virtual cursor lives in frame pixels like everything else and picks with
the centre camera. Cursor depth (the cursor sits at screen depth, so it can look doubled while the eyes fuse a unit
behind the screen plane) is not addressed yet.

**Confine mouse** (Options -> Controls, off by default, settings.ini `mouseConfine`; `App::updateMouseConfine`): a
general feature - while the game has the focus `SDL_SetWindowMouseRect` holds the pointer in the window, with stereo in
the eye picture it is in; edge scrolling then works at that picture's edges (`screenEdges`). Released when the window
loses the focus; never on touch devices or in one-frame runs.

### Use

- *3D TV / projector:* Side by side (half) or Top-bottom (half), the display switched to its SBS / TB 3D mode.
- *VR headset:* tested in practice with **SteamVR Theater** and **Desktop+** (the game's window shown in
  side-by-side stereo). In general, a theatre / desktop view or a player with a side-by-side mode (Side by side (half)
  for viewers that stretch each half, Side by side (full) for full-width ones). The Android build does not request Horizon OS stereo
  surface composition, so on a Meta Quest the stereo picture needs such a viewer (rodion-dolin has native Horizon OS
  stereo output working in his branch; a PR is announced).
  - *Meta Quest 3 (Horizon OS):* a normal Android app shows its window mono. Horizon OS "stereo surface composition"
    (developers.meta.com/horizon/documentation/android-apps/stereo-surface-composition) shows one surface as
    side-by-side / top-bottom stereo, but the app must ask for it: the manifest declares `uses-metavr-sdk` and the app
    calls `SurfaceViewExt.setStereoComposition` on its SurfaceView (SDL's `SDLSurface`), which needs Meta's SDK jar. Not
    wired up yet (it cannot be built or tested here; the manifest is unchanged): the next step on the Legion, guarded to
    Quest devices. Meta's guide is inconsistent about the expected buffer width for side by side (W x H per eye in a
    2W buffer vs a W buffer) - check on the device. Until then: the Quest browser / a PC-VR stream with an SBS player.
- *Monitor, free viewing:* Side by side (true aspect); with Swap eyes for cross-eye viewing.
- *Depth:* Eye separation sets how strong the depth is (0 % = flat), Convergence where the screen plane lies; both live
  on the "Adjust on the battlefield" bar (Eye separation up to 400 % for a strong miniature / diorama look).

Checks: `game_test` (`testStereoCamera`, `testStereoDepthControls`, `testStereoLayouts`): a reference model of the eyes (the formulas above,
projected by hand) against `Camera3D::stereoEye`, B independent of the aspect and proportional to the camera distance,
separation linear and 0 = the centre camera, convergence leaves the eyes bit for bit and shifts every parallax
uniformly; the layouts, the setting names (old and new) and the World scale migration. `D2K_STEREO_VIEWS="separation,convergence,prefix"`: every frame is
prepared for a stereo pair and also drawn into offscreen targets saved as `<prefix>L.bmp`, `R.bmp` and `C.bmp` (left
eye, right eye, centre camera; separation 0: all three equal, bit for bit).
