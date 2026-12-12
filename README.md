This fork adds opencl double precision to mandelbulberv2 (https://github.com/buddhi1980/mandelbulber2) and probably some new bugs.
As a bonus many fractals render faster.

Appimage can be found here: https://www.rele.be/var/Mandelbulber_v2-x86_64_dbl.AppImage
(sha256sum:52126679db0e1d49ae66f9aa0542ae4a8062d583beae1e9d3eb74e95f462fc3d)

This is a proof of concept. No warranty.
Many thanks and all credits to contributers of mandelbulberv2.
#
How does it perform? I took 27 scenes from the Graeme McLaren collection and rendered at 1920x1080.
Using a RTX 3070ti instead of the i3-12100 cpu for full precision renders speeds up by about 5 times so it would take a 20-core cpu or 5 i3-12100's to render at same speed as the 3070ti. Measurements were done with a version compiled at 20261206.
#
**update 20261212**:
Tested POC against v2.35 release on different GPU (default) opencl FP32 (1920x1200, cpu:i5-13500):

| Run | GPU | Render total | Speedup | Δ render | Δ wall | Identical | Median RMSE |
|---|---|---:|---:|---:|---:|---:|---|
| POC single (default tile 24) | 0, Tesla V100-SXM2-16GB | 245.40 → 82.75 s | 2.97× | -66.28% | -61.75% | 0/28 | 11.791 |
| POC single (tile 2, fork workgroup) | 0, Tesla V100-SXM2-16GB | 245.40 → 169.05 s | 1.45× | -31.11% | -28.75% | 0/28 | 11.791 |

Setting a larger tile size than default 2 can also help original Mandelbulberv2 to speed up significantly.
Image output is not identical: median RMSE 11.79, median 38.8% of pixels changed.
Some examples (v2.35,POC,diff):
<img width="664" height="138" alt="image" src="https://github.com/user-attachments/assets/170432c1-13ec-4109-a0b7-95e2a9f348a2" />
<img width="664" height="138" alt="image" src="https://github.com/user-attachments/assets/2fec79ed-5196-4f8c-bb26-f30d08953bc6" />
<img width="664" height="138" alt="image" src="https://github.com/user-attachments/assets/c0baaf20-8ba2-4c5f-ab65-79a770d447c7" />
<img width="664" height="138" alt="image" src="https://github.com/user-attachments/assets/63c2a041-5237-47a8-9398-61347d42a281" />
<img width="664" height="138" alt="image" src="https://github.com/user-attachments/assets/06697c69-2fce-4a6d-b15e-53fd95955e47" />




#
**Setup:** Intel Core i3-12100 · NVIDIA GeForce RTX 3070 Ti.  
**Baseline:** original Mandelbulber v2.34. Times are aggregate seconds across 27 scenes; lower is better.

### 1. CPU and OpenCL double precision

At 1920×1080 on the i3-12100 and RTX 3070 Ti, the new CPU path records 4,548.0 s render / 4,571.7 s total, the new OpenCL fp64 path records 779.5 s / 884.7 s, and the original v2.34 CPU baseline records 7,346.1 s / 7,366.1 s. That is a 1.61× end-to-end speedup for the new CPU path and 8.33× for OpenCL fp64; fp64 is also **5.17×** faster than the new CPU path in this setup.

This section showcases the **CPU-to-GPU speedup**: the headline result is the new OpenCL fp64 path against the new CPU path. The original v2.34 CPU times are included as a generic baseline, to show the overall speedup over the old CPU build.

| New CPU | New OpenCL fp64 | Original v2.34 CPU |
|:---:|:---:|:---:|
| **Render** 4,548.0 s<br>**Total** 4,571.7 s | **Render** 779.5 s<br>**Total** 884.7 s | **Render** 7,346.1 s<br>**Total** 7,366.1 s |
| **Render win** 38.1%<br>**Total win** 37.9%<br>**Total speedup** 1.61× | **Render win** 89.4%<br>**Total win** 88.0%<br>**Total speedup** 8.33× | Baseline |

*Win % is against the original v2.34 CPU baseline.*

### Per-scene render detail — CPU and fp64

| Scene | Original v2.34 CPU render (s) | New CPU render (s) | New CPU Δ render | New OpenCL fp64 render (s) | fp64 Δ render vs orig. CPU | fp64 Δ render vs new CPU (CPU→GPU) |
|---|---:|---:|---:|---:|---:|---:|
| DIFS Cylinder tree | 8.1 | 6.0 | −25.9% | 1.2 | −85.2% | −80.0% |
| DIFS_AmazIfs_Cyl | 703.5 | 390.5 | −44.5% | 105.0 | −85.1% | −73.1% |
| Jos Leys Kleinian v3 SphereGrid | 2002.6 | 863.8 | −56.9% | 182.3 | −90.9% | −78.9% |
| Koch_Ifs aaa4 | 35.2 | 23.1 | −34.4% | 4.4 | −87.5% | −81.0% |
| MengerV5 | 31.2 | 25.2 | −19.2% | 4.4 | −85.9% | −82.5% |
| Mix Pinski 4D - DE linear cube | 161.0 | 104.7 | −35.0% | 13.3 | −91.7% | −87.3% |
| SphereInvBoxMenger | 2440.3 | 1653.5 | −32.2% | 238.5 | −90.2% | −85.6% |
| T-DifsHelixMenger_002 | 10.1 | 8.1 | −19.8% | 0.7 | −93.1% | −91.4% |
| T_DIFS Tri_Grid asurf | 936.9 | 731.6 | −21.9% | 55.1 | −94.1% | −92.5% |
| T_PolyfoldAtan2Iter_sierp | 5.0 | 4.0 | −20.0% | 1.2 | −76.0% | −70.0% |
| aBox4D_addCpixel4D | 18.1 | 9.1 | −49.7% | 1.2 | −93.4% | −86.8% |
| aboxMod11_hybrid | 4.0 | 3.0 | −25.0% | 1.0 | −75.0% | −66.7% |
| aboxMod15_meng3 | 149.9 | 103.6 | −30.9% | 23.9 | −84.1% | −76.9% |
| abox_mod11_rotVary | 200.3 | 116.7 | −41.7% | 29.0 | −85.5% | −75.1% |
| abox_mod11_rotVaryV1 | 50.3 | 34.2 | −32.0% | 6.6 | −86.9% | −80.7% |
| amazingIFS hexprsm2 | 105.7 | 81.5 | −22.9% | 33.5 | −68.3% | −58.9% |
| amazing_surf_mod2_mandelbulb | 101.6 | 82.5 | −18.8% | 15.7 | −84.5% | −81.0% |
| asurf julia varylimits | 37.2 | 18.1 | −51.3% | 9.6 | −74.2% | −47.0% |
| boolean_boxFoldBulb_quat | 19.1 | 14.1 | −26.2% | 5.0 | −73.8% | −64.5% |
| fakeLights_JuliaBulb | 83.6 | 75.5 | −9.7% | 19.6 | −76.6% | −74.0% |
| mandelbox_rot 001 | 87.5 | 62.4 | −28.7% | 3.4 | −96.1% | −94.6% |
| mandelbulb_bermarte boxwrap | 97.6 | 94.6 | −3.1% | 17.6 | −82.0% | −81.4% |
| mbulbPow2_v1-001 | 8.1 | 7.0 | −13.6% | 0.9 | −88.9% | −87.1% |
| menger - poly fold | 17.1 | 11.1 | −35.1% | 1.9 | −88.9% | −82.9% |
| transfMengerFoldV2 difsDonut | 22.1 | 18.1 | −18.1% | 3.3 | −85.1% | −81.8% |
| transf_sincos_v2 Menger | 6.0 | 4.0 | −33.3% | 0.6 | −90.0% | −85.0% |
| vicsek_001 | 4.0 | 2.0 | −50.0% | 0.6 | −85.0% | −70.0% |

*Δ = (new − baseline) ÷ baseline × 100%; negative = faster. The last column is the CPU-to-GPU comparison. Median per-scene render Δ: new CPU −28.7%; fp64 vs original CPU −85.5%; fp64 vs new CPU −81.0%.*


**Notes:** Render is the image pass; total is the full job. OpenCL total includes kernel compilation, setup and buffer teardown. Win % = 1 − (new time ÷ baseline time); positive means faster, negative means slower. Speedup = baseline time ÷ new time; below 1.00× is slower. One run per scene per build; sums are rounded from the 0.1 s log timers. fp64 = double precision; fp32 = single precision.






### 2. OpenCL single precision

For OpenCL fp32 on the RTX 3070 Ti, the new path records **84.2 s render / 265.8 s wall**, versus **173.5 s render / 217.0 s wall** for the original v2.34 OpenCL path. The render pass is **2.06×** faster (51.5% less render time), but wall time is **22.5% slower** (+48.8 s) because it includes OpenCL compilation and setup.

| Original v2.34 OpenCL fp32 | New OpenCL fp32 | Change |
|:---:|:---:|:---:|
| **Render** 173.5 s<br>**Wall** 217.0 s | **Render** 84.2 s<br>**Wall** 265.8 s | **Render** −51.5%<br>**Wall** +22.5% |

*Wall = full job; it includes OpenCL compilation, setup, post-processing and buffer teardown. Change = (new − original) ÷ original × 100%; negative = faster.*

### Per-scene render / wall detail — OpenCL fp32

| Scene | Original render / wall (s) | New render / wall (s) | Δ render | Δ wall |
|---|---:|---:|---:|---:|
| DIFS Cylinder tree | 0.5 / 1.9 | 0.4 / 7.1 | −20.0% | +273.7% |
| DIFS_AmazIfs_Cyl | 13.5 / 15.4 | 7.1 / 17.7 | −47.4% | +14.9% |
| Jos Leys Kleinian v3 SphereGrid | 49.3 / 51.8 | 15.0 / 29.2 | −69.6% | −43.6% |
| Koch_Ifs aaa4 | 0.9 / 2.5 | 0.4 / 1.8 | −55.6% | −28.0% |
| MengerV5 | 0.5 / 1.7 | 0.4 / 1.4 | −20.0% | −17.6% |
| Mix Pinski 4D - DE linear cube | 2.3 / 3.1 | 1.0 / 4.9 | −56.5% | +58.1% |
| SphereInvBoxMenger | 59.8 / 61.8 | 36.2 / 50.6 | −39.5% | −18.1% |
| T-DifsHelixMenger_002 | 0.2 / 1.3 | 0.3 / 1.3 | +50.0% | 0.0% |
| T_DIFS Tri_Grid asurf | 6.9 / 7.9 | 6.2 / 11.7 | −10.1% | +48.1% |
| T_PolyfoldAtan2Iter_sierp | 0.3 / 1.8 | 0.3 / 8.3 | 0.0% | +361.1% |
| aBox4D_addCpixel4D | 0.3 / 1.6 | 0.3 / 5.5 | 0.0% | +243.8% |
| aboxMod11_hybrid | 0.3 / 2.3 | 0.3 / 11.4 | 0.0% | +395.7% |
| aboxMod15_meng3 | 19.3 / 21.3 | 4.9 / 17.3 | −74.6% | −18.8% |
| abox_mod11_rotVary | 3.2 / 4.5 | 1.4 / 7.0 | −56.2% | +55.6% |
| abox_mod11_rotVaryV1 | 1.0 / 2.3 | 0.4 / 5.9 | −60.0% | +156.5% |
| amazingIFS hexprsm2 | 4.3 / 6.4 | 3.1 / 14.7 | −27.9% | +129.7% |
| amazing_surf_mod2_mandelbulb | 2.5 / 4.9 | 1.7 / 10.3 | −32.0% | +110.2% |
| asurf julia varylimits | 2.1 / 3.9 | 1.0 / 11.1 | −52.4% | +184.6% |
| boolean_boxFoldBulb_quat | 0.6 / 4.8 | 0.4 / 4.5 | −33.3% | −6.2% |
| fakeLights_JuliaBulb | 1.5 / 3.5 | 0.8 / 4.8 | −46.7% | +37.1% |
| mandelbox_rot 001 | 1.2 / 2.4 | 0.3 / 0.4 | −75.0% | −83.3% |
| mandelbulb_bermarte boxwrap | 1.5 / 3.1 | 0.8 / 14.3 | −46.7% | +361.3% |
| mbulbPow2_v1-001 | 0.3 / 1.2 | 0.3 / 4.9 | 0.0% | +308.3% |
| menger - poly fold | 0.2 / 1.4 | 0.3 / 6.0 | +50.0% | +328.6% |
| transfMengerFoldV2 difsDonut | 0.4 / 1.4 | 0.3 / 4.6 | −25.0% | +228.6% |
| transf_sincos_v2 Menger | 0.3 / 1.3 | 0.3 / 4.2 | 0.0% | +223.1% |
| vicsek_001 | 0.3 / 1.5 | 0.3 / 4.9 | 0.0% | +226.7% |

*Values are render seconds / wall seconds. Δ = (new − baseline) ÷ baseline × 100%; negative = faster. Median per-scene render Δ vs original fp32: −32.0%.*

---

**Scene wins:** new CPU 27/27 render and 27/27 total; OpenCL fp64 27/27 render and 26/27 total; OpenCL fp32 19/27 render and 7/27 wall.

**Notes:** Render is the image pass; total/wall is the full job. OpenCL wall time includes kernel compilation, setup, post-processing and buffer teardown. Win % = 1 − (new time ÷ baseline time); positive means faster, negative means slower. Speedup = baseline time ÷ new time; below 1.00× is slower. One run per scene per build; sums are rounded from the 0.1 s log timers. fp64 = double precision; fp32 = single precision.

The POC's GPU ray-marcher roughly halves render time (with default settings!); its CPU path is uniformly faster. Full GPU jobs still pay a multi-second OpenCL setup cost that the CPU path does not. 



#

<img width="720" height="480" alt="image" src="https://github.com/user-attachments/assets/a9e6018d-decd-4571-8d05-02806ea1b56e" />
