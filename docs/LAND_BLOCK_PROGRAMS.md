# Reuse the land shader for dry terrain blocks

The land specialization originally required every vertex in the mesh to be at
least one metre above sea level. A few low vertices could therefore send an
otherwise dry mesh through the larger shoreline shader. Record that same
height condition per existing mesh block and select the existing land program
for qualifying draw ranges. Preserve the indices, triangle order, geometry,
textures, precision, sampling and anti-aliasing settings.

Meshes containing water retain their original grouping and shoreline shader.
The shadow pass also retains its original grouping. Adjacent ranges merge only
when their material programs agree; switching programs does not reorder draws.
No additional shader or render target is allocated.

## Eligibility and measurements

On the current world at route time 16200, the mesh has no water but does not
qualify for whole-mesh land specialization. 3158 of 3200 blocks qualify, covering
99.87% of the indices. At the heavy forest benchmark's route time 162000 the
entire mesh already qualifies, so this change does not accelerate that scene.
The coast at route time 5600.390625 contains water and keeps its previous path.

Intel UHD CML GT2, Mesa 26.3.1, 1920x1080, sky time 510, weather time
1790900000, route time 16200, fragment clouds, unchanged resource envelope:

- Fixed-step profiler, before/blocks/before: terrain 11.588 / 10.664 /
  11.657 ms, approximately 0.9 ms saved in this pass.
- Ordinary application, 150 frames with the first 30 discarded, alternating
  before/blocks/blocks/before runs:

| Median milliseconds | Before 1 | Blocks 1 | Blocks 2 | Before 2 |
|---|---:|---:|---:|---:|
| Complete render | 33.854 | 33.234 | 31.313 | 33.954 |
| GPU timer | 32.515 | 31.825 | 29.971 | 32.034 |

These runs correspond to roughly 29.5 fps before and 30.1–31.9 fps with blocks
on this route. Variation between runs remains material; this is not evidence
of a guaranteed 30 fps minimum. Sampled GPU frequencies had a median of
1200 MHz in all four runs, the configured maximum. An earlier triplet was
inconclusive. The heavy forest/weather scene remains around 20.6 fps, so the
overall performance objective is still unmet.

## Quality checks

CPU tests verify that every indexed vertex in an eligible block satisfies the
height condition, workspace reuse preserves the flag, merging preserves index
order, shadow grouping remains unchanged, and coasts retain their original
path. A land-shader-only negative control confirms the rendered comparisons
exercise the specialization on a mesh that fails whole-mesh eligibility.

`surface-land-block-tests` compares 18 moving frames over dry terrain and a
coast, clear/fair/storm/fog, day/night and odd/even dimensions. All are
byte-identical on Intel. The portable gate allows at most one display code per
channel and a mean error below 0.001 for compiler roundoff. The full local
native build and all 78 CTest cases pass. Full native graphics, software,
browser, memory and Nix integration checks run in CI.
Standalone 1920x1080 captures of both the dry route and coast are also
byte-identical to the frozen application binary from before this change.

Local captures and benchmarks use surfaceless EGL with inherited desktop
display variables removed. No visible desktop windows are opened.
