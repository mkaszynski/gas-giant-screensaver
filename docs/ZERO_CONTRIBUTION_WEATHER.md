# Skip zero-contribution weather lighting

Cirrus with exactly zero opacity and foreground haze with exactly unit transmission are identity operations. Their illumination, ice optics and precipitation optics cannot affect the result. Evaluate those terms only for nonzero opacity, and evaluate the directional sky only where the volume or foreground actually uses it.

The weather pass explicitly samples atmospheric LUT mip zero. These render targets have one mip level and linear minification/magnification filters; explicit sampling preserves filtering inside divergent branches. Other scene shaders retain their existing sampling path. No cloud samples, effects, resolution, precision, weather inputs or assets change.

## Validation

`weather-identity-tests` renders the candidate against the old eager calculation, across 24 moving clear, fair, automatic, overcast, fog and storm frames at odd/even resolutions, day and night and different routes. A perturbed foreground optical depth is a negative control. The Intel run was byte-identical for every frame. CI also runs the existing compute/fragment, browser and memory gates.

The full native build and all 78 CTest cases passed. Local graphics use surfaceless EGL, remove inherited desktop display variables and run sequentially inside the unchanged 1100 MiB / 90% one-CPU envelope.

## Controlled 1080p timings

Intel UHD CML GT2, Mesa 26.3.1. Native fragment backend, full-resolution clouds, 60 moving measured frames after warmup, identical executable and inputs. Baseline is the paired-density optimization, with shader data directories selecting the version under test.

| Median milliseconds | Before | Optimized | Before repeat |
|---|---:|---:|---:|
| Full rendering | 49.622 | 48.427 | 49.581 |
| Cloud pass | 22.609 | 21.446 | 22.599 |
| Sky cache | 0.904 | 0.916 | 0.913 |
| Terrain | 16.269 | 16.241 | 16.225 |

The cold 1920x1080 capture also compares against the previous shaders. The improvement is about 1.2 ms per frame, not a claim of reaching 30 fps. The separately synchronized application benchmark is recorded in the pull request.

Ordinary application, synchronized GPU/CPU, 150 frames per run, first 30 discarded: median **50.899 → 50.030 → 51.237 ms**; GPU **49.547 → 48.686 → 49.933 ms**. This is approximately **20 fps**, still short of the 30 fps goal. Scene quality remains at the same full-resolution settings.
