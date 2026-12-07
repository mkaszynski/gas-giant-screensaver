# Native paired cloud density reads

For the two Gaussian positions, issue the independent primary and regional
noise reads before resolving either density. Both positions then use the same
scalar density field, including the conditional fine-erosion lookup. Sample
positions, values, midpoint blending, centroids and optical integration are
unchanged. Browser and compute paths keep their original call sequence.

No larger render targets, history buffers, lower resolution or removed effects.
The existing ray-coordinate regression can disable prepared rays independently:
the paired path requires both native feature defines.

## Intel CML GT2 measurement

Sequential headless EGL, Mesa 26.3.1, unchanged repository resource caps. Same
executable loading parent and paired shader fixtures. 1920x1080, sky 510, route
162000, weather 1790900000, step 1/30 second, 30 warm-up frames, 90 measured frames.
Existing sky reuse is enabled; native fragment backend.

| Variant | Complete median ms | Clouds median ms | Terrain median ms |
|---|---:|---:|---:|
| Parent | 54.009 | 26.695 | 16.467 |
| Paired reads | 51.422 | 22.099 | 16.051 |
| Parent repeat | 53.260 | 26.271 | 16.251 |

An earlier 60-frame check measured clouds 26.739 -> 23.038 -> 26.662 ms. Background
activity varied; cloud savings are about 3.7-4.4 ms. Complete-frame timing remains
around 50 ms, approximately 20 fps, **not the 30 fps target**.

## Validation

The 1080p cold image and 18 moving differential frames were byte-identical on
Intel. Cases include automatic/fair/storm weather, day/night, multiple routes,
and odd/even viewports. The regression permits at most one display code and mean
<0.001 for cross-driver rounding, and includes a shifted-position negative
control. Native Gaussian, prepared-ray and fragment/compute LOD differential
regressions pass too. Full native build and all 78 CTest checks pass.

A further experiment preloaded fine erosion unconditionally. It was rejected:
clouds slowed 23.067 -> 32.228 -> 22.947 ms. Keep fine erosion conditional.
