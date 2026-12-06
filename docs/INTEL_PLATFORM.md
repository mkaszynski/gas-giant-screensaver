# Comet Lake native rendering

The measured Intel UHD (CML GT2) path now selects the existing fragment cloud
solver. Other GPU architectures keep their previous selection. The shader
sources, 96-step limit, three-tap transition quadrature, render dimensions,
cloud-cache dimensions, HDR formats, MSAA, terrain, shadows and effects are
unchanged. This policy changes execution and allocation rather than quality.

At 1920×1080, fragment execution avoids **36.914 MiB of requested GPU coordinate
storage**: the 1920×1080 and 640×540 RGBA32F coordinate textures required to
preserve raster interpolation during compute execution. This is an allocation
calculation, not a measurement of driver-resident memory or total process RAM.

`--weather-compute` explicitly requests the original compute path when supported;
`--no-weather-compute` explicitly requests fragment execution. The last flag
wins. The automatic preference is restricted to Mesa Intel CML GT2; it is not
extrapolated to newer Intel, AMD, NVIDIA, software renderers or browser backends.
The shared renderer caches uniform locations per renderer lifetime, including
inactive uniforms. Camera, weather, lighting and other values still update every
frame. There is no global program-ID cache to survive a context replacement.

## Measurements

Intel i7-10875H / UHD Graphics, Mesa 26.3.1, i915, 1920×1080. All local checks
ran sequentially in the unchanged 1100 MiB / 90%-of-one-CPU envelope with a
768 MiB system reserve. Rendering used a surfaceless EGL pbuffer, with inherited
X11/Wayland display variables removed. The project dev shell has an older glibc
than this machine's graphics driver; these diagnostics used the matching system
loader for the test process. No driver or system configuration was modified.

Fixed-clock GPU-profiler diagnostics use 30 warm-up frames followed by 45
measured frames, identical scene inputs and all effects:

| Scene | Compute median | Fragment median | Reduction |
|---|---:|---:|---:|
| Forest daylight | 67.826 ms | 63.024 ms | 7.1% |
| Coast | 76.111 ms | 73.074 ms | 4.0% |
| Storm | 42.545 ms | 40.066 ms | 5.8% |
| Night | 56.175 ms | 55.460 ms | 1.3% |

Two alternating pairs of ordinary synchronized app runs, each 120 frames with
its first 30 excluded, measured **64.758 → 63.966 ms** complete-frame medians
and **0.834 → 0.780 ms** CPU submission medians. That small timing difference
is diagnostic, not a statistically established sustained speedup. It does not
establish 30 fps: full-quality 1080p remains around 16 fps on this GPU in this
scene. GPU execution remains the limiting cost. The bounded CPU envelope and
headless output also mean these are not physical desktop-presentation results.

[Raw profiles and app frames](intel-platform-results/summary.json) retain all
measured frames, including startup and stalls. Compute-stage timer attribution
on this Intel driver spans query boundaries; compare total render times rather
than treating each compute stage as an independent serialized duration.

Smaller workgroups, a shared compute sampling loop, and restructuring the two
MSAA column calls did not establish useful gains. Those experiments are not
included. Sampling resolution, density evaluation and lighting were not reduced
to reach a frame-rate target.

## Verification and headless use

The original and candidate native applications produced identical RGB pixels
for the targeted odd-size daylight, storm and night/meteor captures, and for
a separate 1920×1080 daylight comparison. Native CPU
checks cover backend selection, explicit CLI options, uniform-cache ownership,
program/name separation and inactive uniforms. CI runs the existing full native
image suites, browser parity and memory checks, and Nix/Hyprlock builds.

`tests/test_headless.py` exercises real capture, recording and benchmark output.
CI additionally compares EGL output against GLFW on its own Xvfb display. EGL
initialization failure never falls back to the desktop. `--headless` accepts only
capture, recording or benchmark operation and rejects fullscreen/debug use.

The optional weather profiler accepts `--headless` before its existing
positional arguments. Its final backend argument is `0` for fragment, `1` for
compute, or `2` for automatic selection (default). It retains fixed-clock and
advancing-clock modes for reproducible comparisons.

The resource wrapper retains its CPU, memory, task and time caps on systemd 262.
It starts an exec service, forwards a private service log, monitors the actual
service until completion, and derives success from its recorded exit status.
Logs live inside an owned non-sticky directory: privileged CI permits child
traversal while keeping the parent root-owned and the log mode 0600. This avoids
Linux rejecting a runner-owned log directly in root-owned sticky `/tmp`.
Launcher success alone cannot certify the command; missing service evidence,
OOM, signals and monitoring deadlines fail closed.
