# Volume formats test data

The same volume written in each format that Fluvel Set reads, to test the loaders and to check
that they all give the same volume.

- **Origin**: the "MRHead" sample data (`resources/data/MRHead.nrrd`): an MR image of a head,
  130 x 256 x 256 voxels of 1.3 x 1 x 1 mm, in the RAS space.
- **License**: the voxels come from the sample data of 3D Slicer (see
  `resources/data/MRHead.README.md`): donated to the 3D Slicer project to be used without any
  restriction, under the terms of the 3D Slicer license for sample data. Please cite
  3D Slicer (https://www.slicer.org) when using it. These files are not covered by the license
  of Fluvel Set.

| File | Format | What it tests |
|---|---|---|
| `MRHead.mhd` + `MRHead.raw` | MetaImage header, raw data in a separate file | data file next to the header, int16 (the `.raw` file is shared with `MRHead_detached.nhdr`) |
| `MRHead_detached.nhdr` + `MRHead.raw` | NRRD header, raw data in a separate file | detached NRRD (`data file:`), int16 |
| `MRHead.mha` | MetaImage, header and data in one file | uncompressed, int16 |
| `MRHead_compressed.mha` | MetaImage, zlib compression | compressed data (needs zlib) |
| `MRHead_uint8.nrrd` | NRRD, gzip, 8 bits | unsigned 8 bits (needs zlib) |
| `MRHead_float.nrrd` | NRRD, gzip, 32-bit floats | float voxels (needs zlib) |

`MRHead.raw` has no header: it must stay next to `MRHead.mhd` and `MRHead_detached.nhdr` (the
headers name it). All the files give the same geometry (sizes, spacing, origin), so the loaded
volumes can be compared voxel by voxel, apart from the conversions of the 8-bit and float files.
The MetaImage files give the origin in the LPS space of ITK (`Offset = 86.64 121.07 -138.21`),
the NRRD files in RAS (`space origin: (-86.64,-121.07,-138.21)`): it is the same point.
