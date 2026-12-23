# Linux SDL resource exhaustion

## Problem

Starting a mission with the redesign art pack can report
`vkCreateFence VK_ERROR_OUT_OF_HOST_MEMORY`, PNG `Too many open files`, and sprite
upload failures. Reproduced on Linux x86-64 with SDL 3.4.20, NVIDIA GeForce GT 1030
and driver 580.196.07.

SDL's Vulkan backend submits an initialization command buffer and acquires a
fence for every new texture. With a claimed window, it normally recycles completed
submissions only when submitting swapchain work. Mission startup creates many
sprite mip/layer textures before presenting, accumulating completed fences.
On this NVIDIA driver, each fence consumes a file descriptor. An isolated probe
with its own descriptor limit lowered to 256 reproduced both the fence allocation
error and the subsequent PNG open failure.

`SDL_LoadPNG` closes its stream on success and failure; it does not leak file
descriptors. Art-pack layers load sequentially, and their surfaces are destroyed
after pixel conversion. Sprite prefetch uses at most three CPU workers per cache;
only the main thread creates/uploads textures. Prepared jobs retain pixel vectors,
not open files. Cache changes wait for running jobs, and destruction joins workers
and releases textures. PNG buffering or reducing worker concurrency would not
address the fence accumulation.

## Fix

[The SDL patch](../cmake/patches/sdl-vulkan-recycle-submissions.patch) recycles
completed submissions every 64 successful submissions, as well as at the normal
presentation cleanup points. Fence polling is amortized and does not wait for the
GPU. Caller-owned fence references and existing defragmentation/destruction timing
are preserved. This bounds recycling latency, not genuinely outstanding GPU work.
No Linux limits are raised.

[FetchSDL.cmake](../cmake/FetchSDL.cmake) applies the patch alongside the existing
fullscreen patch. Use `-DD2K_FETCH_SDL=ON`: installed SDL packages are not patched.
A `FETCHCONTENT_SOURCE_DIR_SDL3` override skips the patch step; apply both patches
with [ApplySdlPatch.cmake](../cmake/ApplySdlPatch.cmake) from the SDL source directory.

## Validation

[The regression test](../tests/sdl_resources_test.cpp) requires no game data.
Its default mode checks concurrent valid, invalid and missing PNG loads for
unchanged descriptor counts. The optional Vulkan test requires a display/GPU and
checks 4,096 texture uploads without presenting, descriptor growth, pixel readback
and caller-owned fence lifetime.

```sh
cmake -S . -B build -DD2K_FETCH_SDL=ON -DD2K_TEST_VULKAN_RESOURCES=ON
cmake --build build --target sdl_resources_test -j 4
ctest --test-dir build -R '^sdl_.*resources_test$' --output-on-failure
```

- Original SDL: PNG checks pass; Vulkan regression fails after 320 textures
  (45 → 365 descriptors).
- Patched SDL: both tests pass, including all 4,096 uploads
  (44 → 117 descriptors in the final run).
- Pinned SDL and regression target built with GCC 13; patch application checked
  against a fresh archive, alongside the fullscreen patch, and for idempotence.
- Full Linux CMake build, `game_test` and `formats_test` pass. Checks requiring
  original game data or a CD image were skipped because those fixtures were not configured.
- Reporter confirmed the fix works after building the game with CMake on Linux.

Other GPU/OS backends and mission performance were not verified. The descriptor
check may pass without the patch on drivers that do not allocate an FD per fence.
Later upload failures and the original final crash were not diagnosed separately.
