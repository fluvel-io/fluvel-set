#!/usr/bin/env python3
# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy
"""Generates the synthetic DICOM test data of Fluvel Set from the MRHead demo volume.

Usage: generate.py <MRHead.nrrd> <output folder>

Requires: numpy, pydicom >= 3, pylibjpeg-openjpeg, and the `gdcmconv` tool (GDCM) for the lossless
JPEG files. The output is deterministic (fixed UIDs and dates), and holds no patient data.
"""

import subprocess
import sys
from pathlib import Path

import numpy as np
from pydicom.dataset import Dataset, FileDataset, FileMetaDataset
from pydicom.sequence import Sequence
from pydicom.uid import (
    ExplicitVRLittleEndian,
    JPEG2000Lossless,
    generate_uid,
)

MR_STORAGE = "1.2.840.10008.5.1.4.1.1.4"
ENHANCED_MR_STORAGE = "1.2.840.10008.5.1.4.1.1.4.1"
CT_STORAGE = "1.2.840.10008.5.1.4.1.1.2"
SECONDARY_CAPTURE = "1.2.840.10008.5.1.4.1.1.7"
JPEG_LOSSLESS_SV1 = "1.2.840.10008.1.2.4.70"

STUDY_DATE = "20260101"
STUDY_UID = generate_uid(entropy_srcs=["fluvel-test-study"])


def uid(*parts):
    return generate_uid(entropy_srcs=["fluvel-test", *map(str, parts)])


# --------------------------------------------------------------------------------------------
# Source volume
# --------------------------------------------------------------------------------------------
def read_mrhead(path):
    """Returns (volume[k, j, i] as int16, origin, spacing) of the raw 16-bit NRRD MRHead."""
    raw = Path(path).read_bytes()
    end = raw.index(b"\n\n")
    header = raw[:end].decode("ascii").splitlines()
    fields = {l.split(":", 1)[0]: l.split(":", 1)[1].strip() for l in header if ": " in l}
    sizes = [int(v) for v in fields["sizes"].split()]
    assert fields["encoding"] == "raw" and fields["type"] == "short"
    data = np.frombuffer(raw[end + 2 :], dtype="<i2").reshape(sizes[::-1])
    origin = [float(v) for v in fields["space origin"].strip("()").split(",")]
    return data, origin


def downsample2(volume):
    """Averages 2 x 2 x 2 blocks (the sizes are cropped to even numbers)."""
    k, j, i = (s - s % 2 for s in volume.shape)
    v = volume[:k, :j, :i].astype(np.float32)
    v = v.reshape(k // 2, 2, j // 2, 2, i // 2, 2).mean(axis=(1, 3, 5))
    return np.rint(v).astype(np.int16)


# --------------------------------------------------------------------------------------------
# DICOM helpers
# --------------------------------------------------------------------------------------------
def new_dataset(path, sop_class, transfer_syntax, series_uid, sop_uid, modality):
    meta = FileMetaDataset()
    meta.MediaStorageSOPClassUID = sop_class
    meta.MediaStorageSOPInstanceUID = sop_uid
    meta.TransferSyntaxUID = transfer_syntax
    meta.ImplementationClassUID = "1.2.826.0.1.3680043.8.498.1"

    ds = FileDataset(str(path), {}, file_meta=meta, preamble=b"\0" * 128)
    ds.SOPClassUID = sop_class
    ds.SOPInstanceUID = sop_uid
    ds.PatientName = "ANONYMOUS^TEST"
    ds.PatientID = "TEST0001"
    ds.PatientBirthDate = ""
    ds.PatientSex = ""
    ds.StudyDate = STUDY_DATE
    ds.StudyTime = "120000"
    ds.StudyInstanceUID = STUDY_UID
    ds.StudyID = "1"
    ds.AccessionNumber = ""
    ds.ReferringPhysicianName = ""
    ds.SeriesInstanceUID = series_uid
    ds.Modality = modality
    ds.Manufacturer = "Fluvel Set test data"
    return ds


def set_pixels(ds, array, bits_stored, signed, photometric="MONOCHROME2"):
    """Sets the image pixel module for a 2D (rows, cols) or multi-frame (n, rows, cols) array."""
    a = np.ascontiguousarray(array)
    frames = a.shape[0] if a.ndim == 3 else 1
    ds.SamplesPerPixel = 1
    ds.PhotometricInterpretation = photometric
    ds.Rows, ds.Columns = a.shape[-2], a.shape[-1]
    ds.BitsAllocated = 8 if a.dtype.itemsize == 1 else 16
    ds.BitsStored = bits_stored
    ds.HighBit = bits_stored - 1
    ds.PixelRepresentation = 1 if signed else 0
    if frames > 1:
        ds.NumberOfFrames = frames
    ds.PixelData = a.tobytes()
    ds["PixelData"].VR = "OB" if ds.BitsAllocated == 8 else "OW"


def set_geometry(ds, position, orientation, pixel_spacing, slice_thickness, instance_number):
    ds.ImagePositionPatient = [f"{v:.6f}" for v in position]
    ds.ImageOrientationPatient = [f"{v:.6f}" for v in orientation]
    ds.PixelSpacing = [f"{v:.6f}" for v in pixel_spacing]
    ds.SliceThickness = f"{slice_thickness:.6f}"
    ds.InstanceNumber = instance_number
    ds.FrameOfReferenceUID = uid("frame-of-reference")


def save(ds, compress_j2k=False):
    ds.save_as(ds.filename, enforce_file_format=True)
    if compress_j2k:
        reread = __import__("pydicom").dcmread(ds.filename)
        reread.compress(JPEG2000Lossless)
        reread.save_as(ds.filename)


def write_series(
    folder,
    name,
    slices,
    positions,
    orientation,
    pixel_spacing,
    spacing,
    *,
    sop_class,
    modality,
    bits_stored,
    signed,
    transfer_syntax=ExplicitVRLittleEndian,
    j2k=False,
    extra=None,
    shuffled=False,
    with_geometry=True,
    series_number=1,
    series_description=None,
):
    out = Path(folder) / name
    out.mkdir(parents=True, exist_ok=True)
    series_uid = uid(name)
    count = len(slices)

    # In a shuffled series the file names and the instance numbers are two unrelated (but fixed)
    # permutations, so that only the position gives the real order of the slices.
    rng = np.random.default_rng(12345)
    name_order = rng.permutation(count) + 1 if shuffled else np.arange(count) + 1
    number_order = rng.permutation(count) + 1 if shuffled else np.arange(count) + 1

    for n in range(count):
        number = int(number_order[n])
        file_index = int(name_order[n])
        path = out / f"IM{file_index:04d}.dcm"
        ds = new_dataset(
            path,
            sop_class,
            ExplicitVRLittleEndian,
            series_uid,
            uid(name, n),
            modality,
        )
        ds.SeriesNumber = series_number
        ds.SeriesDescription = series_description or name
        set_pixels(ds, slices[n], bits_stored, signed)
        if with_geometry:
            set_geometry(ds, positions[n], orientation, pixel_spacing, spacing, number)
        else:
            ds.InstanceNumber = number
            ds.PixelSpacing = [f"{v:.6f}" for v in pixel_spacing]
            ds.SliceThickness = f"{spacing:.6f}"
        if extra:
            extra(ds, n)
        save(ds, compress_j2k=j2k)
    return out


# --------------------------------------------------------------------------------------------
# Datasets
# --------------------------------------------------------------------------------------------
def main(nrrd_path, out_root):
    out_root = Path(out_root)
    volume, origin = read_mrhead(nrrd_path)
    small = downsample2(volume)  # [k = 65 along -x, j = 128 along -z, i = 128 along y]
    K, J, I = small.shape
    ox, oy, oz = origin

    # Sagittal series: one slice per k, rows along -z, columns along +y, slices along -x.
    sag = [small[k] for k in range(K)]
    sag_pos = [(ox - 2.6 * k, oy, oz) for k in range(K)]
    sag_ori = (0, 1, 0, 0, 0, -1)
    sag_ps = (2.0, 2.0)

    # 1. Uncompressed, signed 16 bits, no window in the header (the default window is computed).
    write_series(out_root, "mr_sagittal_explicit_int16", sag, sag_pos, sag_ori, sag_ps, 2.6,
                 sop_class=MR_STORAGE, modality="MR", bits_stored=16, signed=True)

    # 2. The same pixels, JPEG 2000 lossless (OpenJPEG).
    write_series(out_root, "mr_sagittal_jpeg2000_lossless", sag, sag_pos, sag_ori, sag_ps, 2.6,
                 sop_class=MR_STORAGE, modality="MR", bits_stored=16, signed=True, j2k=True)

    # 3. The same pixels, lossless JPEG (process 14, selection value 1), by GDCM.
    jpeg_dir = write_series(out_root, "mr_sagittal_jpeg_lossless", sag, sag_pos, sag_ori, sag_ps,
                            2.6, sop_class=MR_STORAGE, modality="MR", bits_stored=16, signed=True)
    for f in sorted(jpeg_dir.glob("*.dcm")):
        tmp = f.with_suffix(".tmp")
        subprocess.run(["gdcmconv", "--jpeg", str(f), str(tmp)], check=True,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        tmp.replace(f)

    # 4. Axial CT-like series: unsigned 12 bits stored, intercept -1024, a window in the header,
    #    anisotropic pixels, and the files and the instance numbers in the reverse order.
    ct_vals = np.clip(small.astype(np.int32), 0, 3000) + 0
    axial = []
    axial_pos = []
    for j in range(J):
        axial.append(np.ascontiguousarray(ct_vals[:, j, :]).astype(np.uint16))  # (K, I)
        axial_pos.append((ox, oy, oz - 2.0 * j))
    axial_ori = (0, 1, 0, -1, 0, 0)
    axial_ps = (2.6, 2.0)

    def ct_tags(ds, n):
        ds.RescaleIntercept = "-1024"
        ds.RescaleSlope = "1"
        ds.RescaleType = "HU"
        ds.WindowCenter = "400"
        ds.WindowWidth = "1500"

    write_series(out_root, "ct_axial_uint12_hu_shuffled", axial, axial_pos, axial_ori, axial_ps,
                 2.0, sop_class=CT_STORAGE, modality="CT", bits_stored=12, signed=False,
                 extra=ct_tags, shuffled=True)

    # 5. Non-trivial rescale (slope 0.25, intercept -500), unsigned 16 bits, 20 slices.
    sub = [(np.clip(small[k], 0, 4000).astype(np.uint16) * 4) for k in range(20, 40)]

    def slope_tags(ds, n):
        ds.RescaleIntercept = "-500"
        ds.RescaleSlope = "0.25"

    write_series(out_root, "mr_rescale_slope_uint16", sub, sag_pos[20:40], sag_ori, sag_ps, 2.6,
                 sop_class=MR_STORAGE, modality="MR", bits_stored=16, signed=False,
                 extra=slope_tags)

    # 6. 8 bits per pixel.
    eight = [np.clip(small[k] // 8, 0, 255).astype(np.uint8) for k in range(20, 40)]
    write_series(out_root, "sc_uint8", eight, sag_pos[20:40], sag_ori, sag_ps, 2.6,
                 sop_class=SECONDARY_CAPTURE, modality="OT", bits_stored=8, signed=False)

    # 7. No position tags: the order comes from the instance numbers, the spacing from the
    #    slice thickness.
    write_series(out_root, "mr_no_position", sag[20:30], [None] * 10, sag_ori, sag_ps, 2.6,
                 sop_class=MR_STORAGE, modality="MR", bits_stored=16, signed=True,
                 with_geometry=False)

    # 8. A folder with two series of the same study (a main series and a small localizer).
    two = out_root / "two_series_folder"
    write_series(two, "main", sag[20:50], sag_pos[20:50], sag_ori, sag_ps, 2.6,
                 sop_class=MR_STORAGE, modality="MR", bits_stored=16, signed=True,
                 series_number=2, series_description="Main series (30 slices)")
    loc = [np.ascontiguousarray(small[:, :, ::2][k // 1][::2, :]) for k in (10, 32, 54)]
    write_series(two, "localizer", loc, [(ox - 2.6 * k, oy, oz) for k in (10, 32, 54)],
                 sag_ori, (4.0, 4.0), 20.0, sop_class=MR_STORAGE, modality="MR",
                 bits_stored=16, signed=True, series_number=1,
                 series_description="Localizer (3 slices)")
    # The two series are given in the same folder, as a scanner export does.
    for sub_dir in ("main", "localizer"):
        for f in sorted((two / sub_dir).glob("*.dcm")):
            f.rename(two / f"{sub_dir}_{f.name}")
        (two / sub_dir).rmdir()

    # 9. RGB series: not supported, the application must refuse it with a clear message.
    rgb_dir = out_root / "rgb_series_unsupported"
    rgb_dir.mkdir(parents=True, exist_ok=True)
    rgb_series = uid("rgb")
    for n in range(3):
        ds = new_dataset(rgb_dir / f"IM{n + 1:04d}.dcm", SECONDARY_CAPTURE,
                         ExplicitVRLittleEndian, rgb_series, uid("rgb", n), "OT")
        pixels = np.zeros((32, 32, 3), np.uint8)
        pixels[..., n] = np.linspace(0, 255, 32, dtype=np.uint8)[None, :]
        ds.SamplesPerPixel = 3
        ds.PhotometricInterpretation = "RGB"
        ds.PlanarConfiguration = 0
        ds.Rows = ds.Columns = 32
        ds.BitsAllocated = 8
        ds.BitsStored = 8
        ds.HighBit = 7
        ds.PixelRepresentation = 0
        ds.InstanceNumber = n + 1
        ds.PixelData = pixels.tobytes()
        ds["PixelData"].VR = "OB"
        save(ds)

    # 10. Multi-frame files (one file holds the volume), with the per-frame positions in the
    #     functional groups, as the "enhanced" objects do. Minimal, not conformance data.
    for tag, j2k in (("explicit", False), ("jpeg2000_lossless", True)):
        mf_dir = out_root / "mr_multiframe_enhanced"
        mf_dir.mkdir(parents=True, exist_ok=True)
        path = mf_dir / f"mr_multiframe_{tag}.dcm"
        ds = new_dataset(path, ENHANCED_MR_STORAGE, ExplicitVRLittleEndian,
                         uid("multiframe", tag), uid("multiframe", tag, "sop"), "MR")
        ds.SeriesNumber = 1
        ds.InstanceNumber = 1
        ds.SeriesDescription = f"Multi-frame {tag}"
        frames = np.stack(sag).astype(np.int16)
        set_pixels(ds, frames, 16, True)
        shared = Dataset()
        measures = Dataset()
        measures.PixelSpacing = [f"{v:.6f}" for v in sag_ps]
        measures.SliceThickness = "2.600000"
        shared.PixelMeasuresSequence = Sequence([measures])
        orient = Dataset()
        orient.ImageOrientationPatient = [f"{v:.6f}" for v in sag_ori]
        shared.PlaneOrientationSequence = Sequence([orient])
        ds.SharedFunctionalGroupsSequence = Sequence([shared])
        per_frame = []
        for n in range(K):
            frame = Dataset()
            position = Dataset()
            position.ImagePositionPatient = [f"{v:.6f}" for v in sag_pos[n]]
            frame.PlanePositionSequence = Sequence([position])
            per_frame.append(frame)
        ds.PerFrameFunctionalGroupsSequence = Sequence(per_frame)
        save(ds, compress_j2k=j2k)

    # 11. Single images (2D): uncompressed and JPEG 2000, with a window in the header.
    one_dir = out_root / "single_images_2d"
    one_dir.mkdir(parents=True, exist_ok=True)
    for tag, j2k in (("explicit", False), ("jpeg2000_lossless", True)):
        path = one_dir / f"slice_{tag}.dcm"
        ds = new_dataset(path, CT_STORAGE, ExplicitVRLittleEndian, uid("single", tag),
                         uid("single", tag, "sop"), "CT")
        ds.InstanceNumber = 1
        ds.RescaleIntercept = "-1024"
        ds.RescaleSlope = "1"
        ds.WindowCenter = "400"
        ds.WindowWidth = "1500"
        ds.PixelSpacing = ["2.0", "2.0"]
        set_pixels(ds, np.clip(small[32], 0, 3000).astype(np.uint16), 12, False)
        save(ds, compress_j2k=j2k)

    # 12. Invalid data: a truncated file and a file that is not DICOM, to test the error messages.
    bad = out_root / "invalid"
    bad.mkdir(parents=True, exist_ok=True)
    good = (out_root / "mr_sagittal_explicit_int16" / "IM0001.dcm").read_bytes()
    (bad / "truncated.dcm").write_bytes(good[: len(good) // 2])
    (bad / "not_dicom.dcm").write_bytes(b"This file is not a DICOM file.\n")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
