# DICOM test data

Synthetic DICOM series and files to test the DICOM reading of Fluvel Set. They hold no patient
data (`PatientName` is `ANONYMOUS^TEST`) and they are small (about 12 MB in all).

- **Origin**: made by `generate.py` from the `MRHead` demo volume (`resources/data/MRHead.nrrd`),
  reduced by a factor 2 in each direction (128 x 128 pixels, 65 sagittal slices), and for the
  axial CT-like series re-sliced. The values are those of the MRHead MR data, so the "CT" series
  are not real CT data, only a test of the CT conventions (unsigned 12 bits, rescale intercept).
- **License**: the voxels come from the "MRHead" sample data of 3D Slicer (see
  `resources/data/MRHead.README.md`): donated to the 3D Slicer project to be used without
  any restriction, under the terms of the 3D Slicer license for sample data. Please cite
  3D Slicer (https://www.slicer.org) when using it. These files are not covered by the license
  of Fluvel Set.
- **Regenerate**: `python3 generate.py resources/data/MRHead.nrrd <output folder>`
  (needs numpy, pydicom >= 3, pylibjpeg-openjpeg and the `gdcmconv` tool). The output is
  deterministic (fixed UIDs and dates).

| Folder | Content | What it tests |
|---|---|---|
| `mr_sagittal_explicit_int16` | 65 slices, 128 x 128, int16, uncompressed | the base case, no window in the header (the default window is computed) |
| `mr_sagittal_jpeg2000_lossless` | the same pixels, JPEG 2000 lossless | JPEG 2000 (same voxels as above) |
| `mr_sagittal_jpeg_lossless` | the same pixels, lossless JPEG | lossless JPEG (same voxels as above) |
| `ct_axial_uint12_hu_shuffled` | 128 axial slices of 65 x 128, uint16 with 12 bits stored | unsigned 12 bits, rescale intercept -1024, window 400 / 1500, anisotropic pixels (2.6 x 2.0 mm), and file names and instance numbers in a random order: only the position gives the slice order |
| `mr_rescale_slope_uint16` | 20 slices, uint16 | rescale slope 0.25 and intercept -500 |
| `sc_uint8` | 20 slices, 8 bits | 8 bits per pixel |
| `mr_no_position` | 10 slices | no position tags: the order comes from the instance numbers, the spacing from the slice thickness |
| `two_series_folder` | 30 + 3 slices in one folder | two series of one study (the choice of the series) |
| `mr_multiframe_enhanced` | one file with 65 frames, uncompressed and JPEG 2000 | multi-frame volume, positions in the per-frame functional groups (minimal, not conformance data) |
| `single_images_2d` | one slice, uncompressed and JPEG 2000 | the 2D opening: rescale, window 400 / 1500 |
| `rgb_series_unsupported` | 3 RGB images | must be refused with a clear message |
| `invalid` | a truncated file and a text file | the error messages (GDCM reads the truncated file with only a warning, so the size of the pixel data must be checked) |

The three `mr_sagittal_*` series, and the two multi-frame files, hold exactly the same voxels.
The loaded volumes can therefore be compared with each other, and with `MRHead.nrrd` reduced by
a factor 2.
