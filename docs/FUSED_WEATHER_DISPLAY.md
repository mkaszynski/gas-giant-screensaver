# Native weather/display fusion

The native fragment backend can compose scene, resolved terrain and weather into the final display target in its weather draw. This removes a full-screen pass and the writes/reads of intermediate weather images for eligible frames. Cloud integration, anti-aliasing, resolution, materials and effects retain their existing settings.

The standalone native application and lock-screen widget opt in through `SurfaceOptions::weatherComposite`. Reference renderers retain the separate post pass. Compute, browser rendering, reduced-resolution cloud buffers and frames with visible meteors retain the original route. Intermediate targets remain allocated so entering the meteor fallback does not allocate them during a frame.

## Preserve the storage boundary

Simply composing the integrator's float values changes the result: the original path first converts weather coefficients to RGBA16F. A two-pixel initialization probe identifies nearest-even or positive truncation, including normal values, subnormals and both midpoint parities. The fused shader reproduces that conversion with half packing; unrecognized conversion behavior retains the original pass. The probe saves/restores its framebuffer, viewport, texture, pixel-pack buffer and pack offsets.

Tone mapping, display gamma, dithering and the solar halo share their GLSL source with the original post pass. `OBSERVATORY_DISABLE_FUSED_WEATHER=1` provides an ordinary-application reference for measurement. The optional weather profiler uses `OBSERVATORY_FUSED_WEATHER=1` to opt in explicitly.

## Validation

`weather-fusion-tests` compares 30 moving frames across six weather presets, day/night, different routes, odd/even dimensions, cached/uncached columns and manual meteors. It checks an unknown-storage fallback and a negative control that perturbs only the fused shader. A nearest-even target simulation additionally exercises that policy and its own negative control on drivers whose actual target conversion truncates. The meteor case must visibly differ from a capture without meteors. The nearest-mode fixture explicitly rejects a truncation specialization; its final image uses the same one-display-code bound as the ordinary comparisons to allow software-compiler roundoff.

All local graphics run sequentially on surfaceless EGL after removing desktop display variables, inside the unchanged resource envelope. Full native graphics, browser, memory and Nix integration gates run in CI. The optimization does not establish achievement of the ongoing 30 fps goal; controlled timing results are recorded below after measurement.

## Controlled application timing

Intel UHD CML GT2, Mesa 26.3.1, 1920x1080, full-resolution cloud buffer, RGBA8 noise and 640x540 sky cache. Each run uses the same native executable and scene inputs (sky 510, route 162000, weather 1790900000), 150 synchronized frames with the first 30 discarded. Separate/combined/separate runs are sequential inside the unchanged resource envelope.

| Median milliseconds | Separate | Combined | Separate repeat |
|---|---:|---:|---:|
| Complete GPU + CPU render | 50.066 | 48.574 | 50.053 |
| GPU timer | 48.717 | 47.230 | 48.671 |
| CPU submission | 0.809 | 0.766 | 0.812 |

The combined route removes about 1.5 ms per complete frame on this platform: approximately 20.0 → 20.6 fps. This remains below 30 fps. The final local native build, all 78 CTest cases, the extended fusion comparisons and all 15 WebGPU shader tests pass. The moving comparisons are byte-identical on Intel; the gate permits at most one display code on other compilers, with mean channel error below 0.001.

The final standalone 1920x1080 before/after capture is also byte-identical, with the application selecting the portable storage policy automatically.
