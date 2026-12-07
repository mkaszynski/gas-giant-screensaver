# Intel UHD performance work

The Comet Lake GT2 integrated GPU does **not** currently meet the 30 fps goal
with the full native 1080p scene. Do not infer support for this GPU from the
earlier AMD measurements.

## Duplicate monitor rendering

Matching Hyprlock outputs previously owned independent renderers and traced the
same scene twice. Matching outputs now share a renderer and a complete display
image in the same EGL context. Each output still draws its own controls and
authentication widgets. Opening debug controls detaches that output before
changing its timeline, weather or graphics settings.

This preserves the original scene resolution, assets, terrain mesh, cloud
quadrature, lighting, effects and display colors. Single-output rendering uses
the original direct path. Different dimensions, settings or EGL contexts do
not share images. Fades and unlock deceleration use direct rendering. Nonlinear
sRGB, higher-precision and multiple-attachment destinations also retain the
direct path rather than converting through an incompatible image format.

One 1920×1080 RGBA8 shared image requests 7.91 MiB of GPU texture storage.
This is not a measurement of driver residency or aggregate process memory.
The duplicated renderer assets and terrain buffers are no longer allocated per
matching output.

## Measurements

Headless native GLES on Mesa Intel UHD Graphics (CML GT2), two 1920×1080 output
targets, sky time 510, route time 162000, weather time 1790900000. The resource
envelope capped aggregate CPU work at 90% of one core and memory at 1100 MiB.
No visible windows or lock screens were opened for testing.

The comparison rendered the unchanged full renderer twice per output pair,
then once with two shared-image copies. After five warmup pairs, the median of
40 pairs was:

| Rendering | Time per output pair | Unique frames per second on both outputs |
| --- | ---: | ---: |
| Two complete scene renders | 129.535 ms | 7.72 |
| One scene render and two copies | 68.313 ms | 14.64 |

This removes approximately 47% of pair rendering time. It is a substantial
improvement, but **is not a 30 fps result**. These are headless throughput
measurements, not measurements of an installed lock-screen session.

The shared-output test requires both monitor captures to be bit-identical to
direct rendering. It also checks framebuffer/clipping restoration, exception
recovery, the default EGL framebuffer, and incompatible destination formats.
Pure cadence tests cover slow frames, extra callbacks and output resume.

Run the tests without attaching to the desktop:

```sh
env -u DISPLAY -u WAYLAND_DISPLAY -u NIXOS_OZONE_WL ./build/shared-frame-tests
env -u DISPLAY -u WAYLAND_DISPLAY -u NIXOS_OZONE_WL ./build/shared-frame-tests --benchmark 1920 1080
```

Local builds and rendering checks must use the resource wrapper documented in
`AGENTS.md`. Full GPU suites run in CI. Further cloud and terrain optimization
is needed before claiming 30 fps on this hardware.
