# MRHead demo volume

`MRHead.nrrd` is the demo volume loaded when the volume window starts.

- **Content**: a T1-weighted head MRI, 256 x 256 x 130 voxels, 16-bit signed.
- **Origin**: the "MRHead" sample data set of 3D Slicer
  (https://github.com/Slicer/SlicerTestingData, file `MRHead.nrrd`).
- **Original SHA-256**: `cc211f0dfd9a05ca3841ce1141b292898b2dd2d3f08286affadf823a7e58df93`
- **License**: the data was donated to the 3D Slicer project by the person shown in the images,
  to be used without any restriction, and is distributed under the terms of the 3D Slicer
  license for sample data. Please cite 3D Slicer (https://www.slicer.org) when using it.
- **Modification**: the voxels are unchanged. The file was only re-encoded from `gzip` to `raw`
  (header line `encoding`), so that it can be read without zlib. The Qt resource compiler
  compresses it again inside the application.

This file is not covered by the license of Fluvel Set.
