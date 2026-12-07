# Certified empty lower-cloud columns

Opaque terrain previously traced its lower-cloud column at every display
pixel, even in regions containing no cloud density. The sky interpolation
cache deliberately rejects terrain. Add a separate native R8 mask whose set
bits certify that the entire lower-cloud column is empty for every direction
in that mask texel. A terrain pixel may then use exactly zero cloud emission
and unit transmission. Every uncertified pixel retains the original solver.

This does not interpolate cloud radiance, remove samples from a potentially
nonempty column, reuse a previous frame, or change resolution, materials,
anti-aliasing, fog, cirrus, precipitation, lighting or celestial effects.
Mixed MSAA pixels retain both original optical columns. The existing sky cache
and its acceptance policy are unchanged.

## Certificate construction

`weatherNoiseGradients` scans the actual uploaded 64-cubed byte volume once at
construction. For each periodic axis it bounds the adjacent difference in the
primary weighted shape, using weights 55/27/12/6, and the regional red channel.
A trilinear field's derivative is a convex combination of those adjacent
differences. The regional mip-one bound includes downsampling/conversion
allowance. Rounding the bounds upward to multiples of 1/1024 makes their
float-uniform upload exact. No additional noise volume is generated.

The GPU constructs a mask at `ceil(width/6) × ceil(height/4)`. Each mask point
covers the nearest-texel cell's angular half diagonal, with float-coordinate
guards. Shell intersections depend only on the vertical ray component. Their
endpoint extrema bound the union of the cell's original integration intervals;
cells crossing an ambiguous tangent retain fresh tracing. Intervals are padded
by two metres for intersection rounding.

For a calm cloud field, primary shape at or below its regional threshold
implies zero density: erosion can only remove density. Storm anvils have a
different rule, so storm frames clear the mask instead. Positive primary LOD
also retains fresh tracing; a certificate is valid only for the base mip.

Let `G` and `R` denote the primary and regional derivative bounds, `delta` the
directional cone radius, and `t` distance in kilometres. The primary-coordinate
perturbation is bounded by

```
delta * t * (3 + (2 + delta) * t / 6371) / 14.
```

The coordinate transform includes twice the curved height. For normalized
directions, `delta <= 2.00001` and `t <= 100`; replacing the parenthesized factor
by 3.1 is conservative. Regional coordinates vary by at most `delta*t/384`.
The coverage-to-threshold slope is bounded by `0.53*0.6 = 0.318`.

At each certificate probe, subtract this cone uncertainty and a 0.008
filtering/storage value guard from the threshold-minus-shape margin. The
along-ray derivative follows the prepared geographic ray and the height
quadratic; its maximum is bounded by the interval endpoints. Include the
regional threshold derivative and cone expansion, then advance by 98% of
`margin / derivativeBound`. This proves a continuous interval empty rather
than checking isolated march positions. Nonpositive margins, tiny advances,
unsupported mip ranges, and exhausting 96 probes all produce an unset bit.

Only covering the entire interval produces a set bit. The display pixel reads
its nearest mask texel without filtering. A set bit replaces the lower-cloud
integral with `(0,0,0,1)`; foreground fog/cirrus/rain continue through their
original code. The mask is rebuilt before use every frame, including resize,
time changes and weather transitions.

## Integration and validation

Native application and lock-screen hosts opt in with
`SurfaceOptions::weatherEmptyCache`. Reference renderers default off. Compute,
browser, disabled caching and reduced cloud buffers retain the previous path.
Shader compilation failure retains the original fragment renderer.
`OBSERVATORY_DISABLE_EMPTY_WEATHER=1` selects an ordinary-application reference;
the development profiler opts in with `OBSERVATORY_EMPTY_WEATHER=1`.

The requested mask storage at 1920x1080 is 86,400 bytes (84.4 KiB). That excludes
driver alignment/metadata, other GPU targets and CPU/process memory. Resizing
and destruction retire the mask with the other viewport-dependent targets.

CPU tests cover malformed input, exact float upload, periodic wrap edges and
2,000 continuous interpolation pairs for both primary and quantized regional
fields. `weather-empty-tests` compares 57 moving frames with the option off/on:
full HD, odd/even/portrait sizes, day/night, all weather presets, multiple routes
and weather clocks, resize/time/weather transitions, compute/reduced-buffer/
uncached fallback and visible manual meteors. Separate controls perturb only
certified columns, force an unsafe always-empty predicate, and reject shader
compilation. Those checks must exercise the optimization and detect errors.

The full native build and all 78 CTest cases pass. All 57 moving comparisons and
the three unsupported-shader fallback frames are byte-identical on Intel; both
negative controls and the visible-meteor check pass. The portable image gate
permits at most one display code per channel with mean error below 0.001.
Full native rendering, browser, Nix and memory matrices run in CI.
Local tests are sequential, surfaceless and run inside the unchanged resource
envelope, with inherited desktop display variables removed.

## Timing

Development trials on Intel UHD CML GT2, Mesa 26.3.1, full-resolution 1920x1080
fragment clouds, 60 moving measured frames after warmup, sky 510, route 162000,
weather 1790900000:

| Median ms | Before | 6x4 certificate mask | Before repeat |
|---|---:|---:|---:|
| Complete rendering | 49.119 | 46.654 | 49.497 |
| Main clouds | 23.936 | 20.500 | 23.999 |
| Sky cache and certificate | 0.934 | 1.443 | 0.931 |

The combined cloud/cache work fell by about 2.9 ms. These prototype timings
motivated integration. The final synchronized application uses the same native
executable with the disable override selecting the reference, 150 frames per
run with the first 30 discarded, in before/after/after/before order:

| Median ms | Before 1 | After 1 | After 2 | Before 2 |
|---|---:|---:|---:|---:|
| Complete rendering | 47.947 | 45.120 | 45.029 | 47.913 |
| GPU timer | 46.693 | 43.827 | 43.711 | 46.535 |
| CPU submission | 0.771 | 0.801 | 0.785 | 0.793 |

Median GPU frequency is the configured maximum of 1200 MHz in all four runs.
Elapsed steady-frame rates, including work outside the render timer, are
20.79 / 22.05 / 22.07 / 20.66 fps. Thus the gain is repeatable, but neither
these results nor this change establishes the ongoing 30 fps goal across
demanding scenes. These are single-view headless measurements, not a minimum
presentation-rate guarantee.
