# Native cloud quadrature specialization

The native fragment shader evaluates the two Gaussian density samples directly
instead of selecting and storing them in a dynamic inner loop. The midpoint
blend remains for intervals between 0.06 and 0.12 km. Sample locations, density,
centroid, outer integration, lighting and output formats are unchanged.

The browser keeps the compact loop: duplicating the density expression in the
offline WGSL translator can increase its generated program size. Native compute
already has explicit taps and is unchanged.

## Intel CML GT2 measurement

Headless EGL on Mesa 26.3.1, two 1080p desktop outputs, no lock screen running.
Tests ran sequentially in the repository's unchanged resource envelope. The same
executable loaded the original and specialized shader fixtures. Each profile
used 30 warm-up frames and 90 measured frames, at 1920x1080, simulation 510,
route 162000, weather 1790900000, moving at 1/30 second per frame. Existing sky
reuse was enabled; native compute was disabled for this fragment-path comparison.
The parent LOD shortcut was enabled in both variants.

| Variant | Complete-frame median ms | Cloud median ms | Terrain median ms |
|---|---:|---:|---:|
| Original loop | 61.292 | 33.769 | 16.443 |
| Explicit Gaussian taps | 56.355 | 28.977 | 16.490 |
| Original loop, repeated | 61.275 | 33.853 | 16.498 |

The cloud-stage saving is about 4.8 ms, or 14%. This does **not** achieve 30 fps:
the complete frame is about 17.7 fps on this GPU. No installation change is made.

## Image checks

The canonical cold 1080p image was byte-identical to the original loop. The
headless differential test also requires exact equality across nine moving
frames, automatic weather, fair grazing columns, storms and odd/even viewport
sizes. A negative control shifts a Gaussian position and must change visible
sampling, preventing a vacuous comparison of cloud-free scenes. The existing
dense-quadrature convergence test remains part of the CI renderer suite.
