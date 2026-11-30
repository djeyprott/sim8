"""Reader/writer for the sim8 binary world file format (version 1.0).

Layout (all little-endian, every section 64-byte aligned):

    Header (128 bytes)
        char[8]  magic            "SIM8WRLD"
        u16      version_major
        u16      version_minor
        u32      header_size      (128)
        u32      section_count
        u32      flags            (reserved, 0)
        u64      section_table_offset
        u32      grid_frequency
        u32      cell_count
        f64[4]   rotation         quaternion (x, y, z, w) applied to the base icosahedron
        char[56] baker_version    UTF-8, zero padded

    Section table (section_count x 48 bytes)
        char[4]  id
        u8       dtype            see DTYPES
        u8       components       values per element (e.g. 3 for a vector)
        u8       compression      0 = none (1 = zstd, reserved)
        u8       reserved
        u64      count            number of elements
        u64      offset           from start of file
        u64      stored_size      bytes on disk
        u64      raw_size         bytes after decompression
        u32      crc32            of the raw bytes
        u32      reserved

Readers must skip unknown section ids, so minor versions can add sections.
"""

from __future__ import annotations

import json
import struct
import zlib
from dataclasses import dataclass

import numpy as np

MAGIC = b"SIM8WRLD"
VERSION = (1, 0)
HEADER_SIZE = 128
ENTRY_SIZE = 48
ALIGN = 64

DTYPES = {
    1: np.uint8, 2: np.int8, 3: np.uint16, 4: np.int16,
    5: np.uint32, 6: np.int32, 7: np.uint64, 8: np.int64,
    9: np.float32, 10: np.float64, 11: np.uint8,  # 11 = raw bytes (UTF-8 / JSON)
}
DTYPE_CODES = {np.dtype(v).str: k for k, v in DTYPES.items() if k != 11}

_HEADER_FMT = "<8sHHIIIQII4d56s"
_ENTRY_FMT = "<4sBBBBQQQQII"
assert struct.calcsize(_HEADER_FMT) == HEADER_SIZE
assert struct.calcsize(_ENTRY_FMT) == ENTRY_SIZE


@dataclass
class Section:
    id: str
    data: np.ndarray        # shape (count,) or (count, components)
    is_bytes: bool = False


def _align(n: int) -> int:
    return (n + ALIGN - 1) // ALIGN * ALIGN


def write_world(path, sections, *, frequency, cell_count, rotation_xyzw, baker_version):
    entries = []
    blobs = []
    offset = _align(HEADER_SIZE + ENTRY_SIZE * len(sections))
    for s in sections:
        if len(s.id) != 4:
            raise ValueError(f"section id must be 4 chars: {s.id!r}")
        arr = np.ascontiguousarray(s.data)
        if s.is_bytes:
            code, comps, count = 11, 1, arr.size
        else:
            code = DTYPE_CODES[arr.dtype.newbyteorder("<").str]
            comps = 1 if arr.ndim == 1 else arr.shape[1]
            count = arr.shape[0]
        raw = arr.astype(arr.dtype.newbyteorder("<"), copy=False).tobytes()
        entries.append(struct.pack(
            _ENTRY_FMT, s.id.encode("ascii"), code, comps, 0, 0,
            count, offset, len(raw), len(raw), zlib.crc32(raw), 0))
        blobs.append((offset, raw))
        offset = _align(offset + len(raw))

    header = struct.pack(
        _HEADER_FMT, MAGIC, VERSION[0], VERSION[1], HEADER_SIZE, len(sections), 0,
        HEADER_SIZE, frequency, cell_count, *rotation_xyzw,
        baker_version.encode("utf-8")[:56].ljust(56, b"\0"))

    with open(path, "wb") as f:
        f.write(header)
        f.write(b"".join(entries))
        for off, raw in blobs:
            f.seek(off)
            f.write(raw)
        f.truncate(offset)


def read_world(path):
    with open(path, "rb") as f:
        buf = f.read()
    (magic, vmaj, vmin, hsize, nsec, _flags, table_off, freq, ncell,
     qx, qy, qz, qw, baker) = struct.unpack_from(_HEADER_FMT, buf, 0)
    if magic != MAGIC:
        raise ValueError("not a sim8 world file")
    if vmaj != VERSION[0]:
        raise ValueError(f"unsupported major version {vmaj}")
    header = dict(version=(vmaj, vmin), frequency=freq, cell_count=ncell,
                  rotation_xyzw=(qx, qy, qz, qw),
                  baker_version=baker.rstrip(b"\0").decode("utf-8"))
    sections = {}
    for i in range(nsec):
        (sid, code, comps, comp, _r, count, off, stored, raw_size, crc, _r2) = \
            struct.unpack_from(_ENTRY_FMT, buf, table_off + i * ENTRY_SIZE)
        sid = sid.decode("ascii")
        if comp != 0:
            raise ValueError(f"section {sid}: compression {comp} not supported here")
        raw = buf[off:off + stored]
        if zlib.crc32(raw) != crc:
            raise ValueError(f"section {sid}: checksum mismatch")
        if code not in DTYPES:
            continue  # unknown type: skip, per the forward-compatibility rule
        arr = np.frombuffer(raw, dtype=np.dtype(DTYPES[code]).newbyteorder("<"))
        if code == 11:
            sections[sid] = raw
        else:
            sections[sid] = arr.reshape(count, comps) if comps > 1 else arr
    return header, sections


def json_section(sid, obj) -> Section:
    data = np.frombuffer(json.dumps(obj, indent=1).encode("utf-8"), dtype=np.uint8)
    return Section(sid, data, is_bytes=True)


def update_world(path_in, path_out, new_sections, meta_updates=None):
    """Copy a world file, adding or replacing sections and merging keys into META."""
    header, old = read_world(path_in)
    meta = json.loads(old.pop("META", b"{}"))
    meta.update(meta_updates or {})
    replaced = {s.id for s in new_sections}
    keep = [Section(sid, data) for sid, data in old.items()
            if sid not in replaced and not isinstance(data, bytes)]
    keep += [Section(sid, np.frombuffer(data, dtype=np.uint8), is_bytes=True)
             for sid, data in old.items() if sid not in replaced and isinstance(data, bytes)]
    sections = keep + list(new_sections) + [json_section("META", meta)]
    write_world(path_out, sections, frequency=header["frequency"], cell_count=header["cell_count"],
                rotation_xyzw=header["rotation_xyzw"], baker_version=header["baker_version"])
