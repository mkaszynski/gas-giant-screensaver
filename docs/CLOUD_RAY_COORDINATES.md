# Prepared native cloud-ray coordinates

The geographic transform is linear. Compute its ray, observer-origin and height
coefficients once per optical column, then combine them at each density tap.
The density function, noise textures, filtering, sample positions, quadrature,
lighting and output resolution are preserved. Both paths call the same density
field; no precomputed low-resolution field or previous-frame cloud image is used.

Native fragment shaders select the prepared path. Browser and compute shaders
retain world-space coordinate evaluation. Factoring changes single-precision
rounding, so this change is not described as byte-identical.

## Controlled Intel CML GT2 measurement

Same executable, parent shader fixture versus prepared coordinates, sequential
headless EGL, unchanged resource caps. Mesa 26.3.1, 1920x1080, sky 510, route
162000, weather 1790900000, moving at 1/30 second per frame. Thirty warm-up frames,
90 measured frames. Fragment backend and existing sky reuse enabled.

| Variant | Complete median ms | Clouds median ms | Terrain median ms |
|---|---:|---:|---:|
| Parent | 56.322 | 28.976 | 16.458 |
| Prepared coordinates | 53.722 | 26.255 | 16.225 |
| Parent repeat | 56.680 | 29.080 | 16.460 |

Cloud time falls about 2.8 ms (9.5%). The slight terrain-time difference is
background variation, not a terrain optimization. The complete frame remains
about 18.6 fps; the 30 fps goal is not achieved.

## Accuracy

The cold 1080p comparison changes only 147 channels, each by one 8-bit display
step (mean absolute difference 0.00001773 codes over RGBA). Eighteen moving
comparisons across day/night, fair/automatic/storm weather, multiple routes and
odd/even viewport sizes have peak difference at most one display code. The
largest per-frame mean difference was 0.0000738 codes. The regression enforces
peak <=1 and mean <0.001, and includes a deliberately shifted coordinate field
as a negative control. It does not establish a mathematical error bound for
all possible future scenes.

The quadrature differential and both fragment/compute LOD differential tests
also pass unchanged. No texture allocation or installed configuration changes.
