This fork adds opencl double precision to mandelbulberv2 (v2.34) (https://github.com/buddhi1980/mandelbulber2) and probably some new bugs.
As a bonus many fractals render faster [1].

Appimage can be found here: https://www.rele.be/var/Mandelbulber_v2-x86_64_dbl.AppImage
(sha256sum:2343a81c367b4d9e9efabec2341d56ed8ec6785b79a2a4cec15b0ca386e903fb)

This is a proof of concept. No warranty.
Many thanks and credits to contributers of mandelbulberv2.
#
[1]
overview render time of 27 scenes: https://www.rele.be/var/status261207.html

summary:
 27 scenes at 1920×1080 on an Intel Core i3-12100 + NVIDIA GeForce RTX 3070 Ti.
Compare renders on cpu and single-precision opencl, at the moment original mandelbulberv2 has no enabled opencl double-precision render option yet.

**Builds:** original Mandelbulber 2.34 vs. the **OpenCL double-precision POC**.

| Path | Metric | 2.34 | OpenCL fp64 POC | Change |
|---|---|---:|---:|---:|
| GPU | Ray-march | 173.5 s | 84.2 s | **−51.5%** (2.06× faster) |
| GPU | Full job | 217.0 s | 265.8 s | **+22.5%** (+48.8 s) |
| CPU | Ray-march | 7,346.1 s | 4,548.0 s | **−38.1%** (1.62× faster) |
| CPU | Full job | 7,366.1 s | 4,571.7 s | **−37.9%** (−2,794.4 s) |
