#!/usr/bin/env python3
"""Transplant Igalia's patched GeckoView native libs and omni.ja into a built APK.

Stock Maven GeckoView speaks external VR shmem v20/0.0.12, whereas Wolvic's
ExternalVR expects v21/0.0.13. This script copies the 14 Gecko entries from the
official Wolvic v1.10 release APK into our freshly built googlevr APK, strips
stale JAR signatures, keeps assets/omni.ja uncompressed (ZIP_STORED), and
verifies the resulting archive before zipalign/apksigner runs.
"""

from __future__ import annotations

import argparse
import hashlib
import os
import sys
import zipfile

GECKO_ENTRIES = (
    "lib/arm64-v8a/libclearkey.so",
    "lib/arm64-v8a/libcrashhelper.so",
    "lib/arm64-v8a/libcrashtools.so",
    "lib/arm64-v8a/libfreebl3.so",
    "lib/arm64-v8a/libgkcodecs.so",
    "lib/arm64-v8a/liblgpllibs.so",
    "lib/arm64-v8a/libmozavcodec.so",
    "lib/arm64-v8a/libmozavutil.so",
    "lib/arm64-v8a/libmozglue.so",
    "lib/arm64-v8a/libnss3.so",
    "lib/arm64-v8a/libplugin-container.so",
    "lib/arm64-v8a/libsoftokn3.so",
    "lib/arm64-v8a/libxul.so",
    "assets/omni.ja",
)

SIGNATURE_EXTENSIONS = (".SF", ".RSA", ".DSA", ".EC")


def compute_sha256(path: str) -> str:
    """Return lowercase hex SHA-256 of a file."""
    digest = hashlib.sha256()
    with open(path, "rb") as handle:
        while True:
            chunk = handle.read(1024 * 1024)
            if not chunk:
                break
            digest.update(chunk)
    return digest.hexdigest()


def is_signature_entry(name: str) -> bool:
    """Return True if an APK entry is part of JAR v1 signing metadata."""
    if not name.startswith("META-INF/"):
        return False
    upper = name.upper()
    if upper == "META-INF/MANIFEST.MF":
        return True
    return upper.endswith(SIGNATURE_EXTENSIONS)


def clone_zip_info(src: zipfile.ZipInfo, compress_type: int) -> zipfile.ZipInfo:
    """Create a clean ZipInfo preserving timestamp, mode bits, and compression."""
    dst = zipfile.ZipInfo(src.filename, date_time=src.date_time)
    dst.compress_type = compress_type
    dst.external_attr = src.external_attr
    dst.create_system = src.create_system
    return dst


def transplant(donor_path: str, target_path: str, output_path: str, expected_sha256: str | None) -> None:
    """Replace Gecko entries in target APK with those from donor APK."""
    if expected_sha256:
        actual_sha256 = compute_sha256(donor_path)
        if actual_sha256.lower() != expected_sha256.lower():
            raise RuntimeError(
                f"Donor SHA-256 mismatch: expected {expected_sha256}, got {actual_sha256}"
            )
        print(f"Verified donor SHA-256: {actual_sha256}")

    gecko_set = set(GECKO_ENTRIES)
    donor_sizes: dict[str, int] = {}

    with zipfile.ZipFile(donor_path, "r") as donor_zip, zipfile.ZipFile(target_path, "r") as target_zip:
        donor_names = set(donor_zip.namelist())
        target_names = set(target_zip.namelist())

        missing_donor = [name for name in GECKO_ENTRIES if name not in donor_names]
        if missing_donor:
            raise RuntimeError(f"Donor APK is missing expected Gecko entries: {missing_donor}")

        missing_target = [name for name in GECKO_ENTRIES if name not in target_names]
        if missing_target:
            raise RuntimeError(f"Target APK is missing expected Gecko entries: {missing_target}")

        os.makedirs(os.path.dirname(os.path.abspath(output_path)), exist_ok=True)
        tmp_output = output_path + ".tmp"

        with zipfile.ZipFile(tmp_output, "w") as out_zip:
            for target_info in target_zip.infolist():
                name = target_info.filename
                if is_signature_entry(name):
                    continue

                if name in gecko_set:
                    data = donor_zip.read(name)
                    donor_sizes[name] = len(data)
                    compress_type = zipfile.ZIP_STORED if name == "assets/omni.ja" else target_info.compress_type
                    out_info = clone_zip_info(target_info, compress_type)
                    out_zip.writestr(out_info, data, compress_type=compress_type)
                    if name == "lib/arm64-v8a/libxul.so":
                        has_shmem_v13 = b"0.0.13" in data
                        print(f"libxul.so transplanted ({len(data)} bytes, shmem 0.0.13 present={has_shmem_v13})")
                else:
                    data = target_zip.read(name)
                    out_info = clone_zip_info(target_info, target_info.compress_type)
                    out_zip.writestr(out_info, data, compress_type=target_info.compress_type)

        os.replace(tmp_output, output_path)

    # Verify output archive integrity and invariants.
    with zipfile.ZipFile(output_path, "r") as verify_zip:
        verify_infos = {info.filename: info for info in verify_zip.infolist()}
        for name in GECKO_ENTRIES:
            if name not in verify_infos:
                raise RuntimeError(f"Verification failed: missing {name} in {output_path}")
            if verify_infos[name].file_size != donor_sizes[name]:
                raise RuntimeError(
                    f"Verification failed: {name} size {verify_infos[name].file_size} != {donor_sizes[name]}"
                )
        omni_info = verify_infos["assets/omni.ja"]
        if omni_info.compress_type != zipfile.ZIP_STORED:
            raise RuntimeError(
                f"Verification failed: assets/omni.ja compress_type={omni_info.compress_type}, expected ZIP_STORED"
            )
        leftover_sigs = [n for n in verify_infos if is_signature_entry(n)]
        if leftover_sigs:
            raise RuntimeError(f"Verification failed: leftover signature entries {leftover_sigs}")

    print(
        f"Successfully transplanted {len(GECKO_ENTRIES)} Gecko entries into {output_path} "
        f"(omni.ja Stored, {donor_sizes['assets/omni.ja']} bytes)"
    )


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--donor", required=True, help="Path to official Wolvic v1.10 release APK")
    parser.add_argument("--target", required=True, help="Path to built googlevr APK")
    parser.add_argument("--output", required=True, help="Path to write transplanted unsigned APK")
    parser.add_argument("--donor-sha256", default=None, help="Expected SHA-256 of donor APK")
    args = parser.parse_args()

    transplant(args.donor, args.target, args.output, args.donor_sha256)
    return 0


if __name__ == "__main__":
    sys.exit(main())
