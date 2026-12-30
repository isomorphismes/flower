# Mostow → Flower: surface rendering

Origin: [Flexible Pipes #87](https://github.com/isomorphisms/flexible-pipes/issues/87).
Reference: `isomorphismes/mostow@a33da13baac446c7b6a22862f41aed444129b3ca`,
`android/mostow_renderer.c` and `native/mostow_view.c`.

This consumer keeps Flower's Net → Skin → Mesh and raylib 5.5 shell. It uses
world-space normal lighting and two-sided front/back colors adapted from Mostow,
plus an optional intrinsic ring overlay. Flower's smooth area-weighted vertex
normals are retained. No hyperbolic distance, runtime geometry optimization,
Mostow's animation modes, or Mostow Android shell was copied.

The ring coordinate is a fraction of the original radial chart. In a mesh
with 16 bands, the three interior lines pass through rings 4, 8 and 12.
Each midpoint receives the average coordinate of its two material endpoints.
Updating the position and normal buffers on growth leaves the texture
coordinates unchanged. Switching density rebuilds all three buffers.

**RINGS** at the top right toggles the lines. The desktop shortcut is `R`.
The display uses pink for the front, blue-green for the reverse and a light
fixed in world coordinates. Moving the camera or toggling the lines leaves
the material position, selection, preferred lengths and solver untouched.
The shader requires the raylib position, normal and UV inputs, both matrix
uniforms and the ring switch. Startup rejects missing bindings.

## How to check it

- The core test `surface_material_radius` checks every corner and midpoint,
  including both sides of the periodic seam. It grows the surface for 60
  steps and checks that the coordinates stayed fixed while normals and
  positions changed.
- Enable `FLOWER_HOST_GLES_TEST` with `FLOWER_CORE_ONLY` on a Linux host
  with Mesa EGL, GLES and zlib. CTest runs the app's GLSL ES 1.00 shader on
  an offscreen surface. It reads pixels at both densities from above and
  below before and after 420 growth steps at ring 13, sector 0. The picker
  predicts where lines belong. The same rays must detect deliberately
  displaced bands. The PNGs in `surface-frames` omit the raylib UI.
- The Android test compares the on/off pixel differences on the grown
  flower while retaining the same selected node and metric readout. This
  exercises the actual app's mesh buffers and touch control.

A host rendering or translated emulator run cannot establish physical
A1 or C67 touch response, frame time or driver behavior.
