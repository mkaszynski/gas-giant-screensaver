# Mip-zero cloud LOD shortcut

The cloud marcher computes a noise LOD from each sample's footprint. Below a
footprint lambda of 1/8, every affected lookup selects mip zero: the largest
combined offset is the far solar probe's +1 followed by the detail lookup's +2.
Returning -3 in that range avoids log2 while retaining the selected mip levels,
texture samples, integration intervals, buffers, and display resolution.

The headless differential test compares against the original unconditional
log2 expression. It checks three moving frames in each of automatic
weather, fair-weather grazing columns, and storms, with odd and even
viewport sizes. Fragment and compute results were pixel-identical on Intel CML
GT2. A reference perturbed only in the mip-zero range must change the image, so the test
cannot pass simply because the fixtures contain no visible clouds. CI runs the
same test using software rendering.

## Local timing evidence

1920x1080, sky time 510, route 162000, weather epoch 1790900000, 1/30-second
simulation steps, normal cache enabled, fragment backend. Each run has 30 warmup
frames and 90 measured frames. The same executable loads original versus
optimized shader fixtures, in before/after/before order. Checks ran sequentially
with surfaceless EGL inside the repository's unchanged resource envelope.

| Median (ms) | Before | Optimized | Before repeat |
| --- | ---: | ---: | ---: |
| Cloud pass | 35.418 | 33.724 | 35.425 |
| Coarse sky cache | 1.014 | 1.018 | 1.015 |
| Terrain | 16.420 | 16.580 | 16.461 |
| Complete render | 63.775 | 62.400 | 62.799 |

The cloud-stage gain is approximately 1.7 ms (4.8%) in this scene. Other desktop
activity affects the complete-frame timing, so this is not a claim of a 4.8%
end-to-end improvement. A separate 1080p cold-image comparison changed zero
pixels. No additional texture storage or runtime assets are required.

**The 30 fps goal remains unmet.** This small shader optimization does not by
itself bring the complete render below the 33.3 ms frame budget.
