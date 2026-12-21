# Part of the Krolmeister Project (2019-2026).

"""Chunk files used for boot data, scenes, text and fonts before the Lua era.

The layout is IFF-like, with big-endian sizes:

    "DATA" <u32 size> <4-byte form id> { <4-byte chunk id> <u32 size> <bytes> [pad] }*

The earliest form of the engine uses the standard IFF tag `FORM` in place of `DATA`.

Chunks are padded to an even length. A chunk whose id is `DATA` holds a
nested form (its body starts with a form id). Later games wrap every scene
this way: an outer `FLAG` form with an `EVNT` chunk and a nested `SCEN` form.

This module splits a file into its chunks and joins them back. It does not
interpret chunk contents.
"""

import os
import struct

from .util import FileNamer, FormatError, read_file, read_manifest, write_file, write_manifest


class Chunk:
    def __init__(self, ident, data=None, form=None, pad=None):
        self.ident = ident  # 4-character string
        self.data = data  # bytes, for a plain chunk
        self.form = form  # Form, for a nested DATA chunk
        self.pad = pad  # pad byte value if the chunk is odd-sized and padded


class Form:
    def __init__(self, ident, chunks, tail=b""):
        self.ident = ident
        self.chunks = chunks
        self.tail = tail  # bytes after the last complete chunk

    @classmethod
    def parse_body(cls, body):
        """Parse a form body: the form id followed by chunks."""
        if len(body) < 4:
            raise FormatError("form body is too short")
        ident = body[:4].decode("latin-1")
        chunks = []
        pos = 4
        while pos + 8 <= len(body):
            size = struct.unpack_from(">I", body, pos + 4)[0]
            if pos + 8 + size > len(body):
                break
            chunk_id = body[pos:pos + 4].decode("latin-1")
            data = body[pos + 8:pos + 8 + size]
            pos += 8 + size
            pad = None
            if size & 1 and pos < len(body):
                pad = body[pos]
                pos += 1
            chunk = Chunk(chunk_id, data=data, pad=pad)
            if chunk_id == "DATA":
                try:
                    nested = cls.parse_body(data)
                    if nested.build_body() == data and nested.chunks:
                        chunk = Chunk(chunk_id, form=nested, pad=pad)
                except FormatError:
                    pass
            chunks.append(chunk)
        return cls(ident, chunks, body[pos:])

    def build_body(self):
        out = bytearray(self.ident.encode("latin-1"))
        for c in self.chunks:
            data = c.form.build_body() if c.form is not None else c.data
            out += c.ident.encode("latin-1") + struct.pack(">I", len(data)) + data
            if c.pad is not None:
                out.append(c.pad)
        out += self.tail
        return bytes(out)


class IffFile:
    def __init__(self, form, slack=b"", tag=b"DATA"):
        self.form = form
        self.slack = slack  # bytes after the outer form
        self.tag = tag  # b"DATA", or b"FORM" in the earliest form

    @classmethod
    def parse(cls, buf):
        buf = bytes(buf)
        if buf[:4] not in (b"DATA", b"FORM") or len(buf) < 12:
            raise FormatError("not a chunk file: %r" % buf[:12])
        size = struct.unpack_from(">I", buf, 4)[0]
        if 8 + size > len(buf):
            raise FormatError("chunk file is shorter than its header says")
        out = cls(Form.parse_body(buf[8:8 + size]), buf[8 + size:], buf[:4])
        if out.build() != buf:
            raise FormatError("chunk file does not rebuild exactly")
        return out

    def build(self):
        body = self.form.build_body()
        return self.tag + struct.pack(">I", len(body)) + body + self.slack

    # ── directory form ───────────────────────────────────────────────────

    def unpack(self, directory):
        manifest = {"format": "iff"}
        if self.tag != b"DATA":
            manifest["tag"] = self.tag.decode("latin-1")
        if self.slack:
            manifest["slack"] = self.slack.hex()
        manifest.update(_unpack_form(self.form, directory))
        write_manifest(directory, manifest)

    @classmethod
    def pack(cls, directory):
        manifest = read_manifest(directory)
        if manifest.get("format") != "iff":
            raise FormatError("%s is not an unpacked chunk file" % directory)
        return cls(_pack_form(manifest, directory), bytes.fromhex(manifest.get("slack", "")),
                   manifest.get("tag", "DATA").encode("latin-1"))


def _unpack_form(form, directory):
    os.makedirs(directory, exist_ok=True)
    namer = FileNamer()
    rows = []
    for n, c in enumerate(form.chunks):
        row = {"id": c.ident}
        if c.pad is not None:
            row["pad"] = c.pad
        stem = "%03d_%s" % (n, c.ident.strip())
        if c.form is not None:
            sub = namer.name(stem, "", n)
            row["dir"] = sub
            row.update(_unpack_form(c.form, os.path.join(directory, sub)))
        else:
            file_name = namer.name(stem, ".bin", n)
            row["file"] = file_name
            write_file(os.path.join(directory, file_name), c.data)
        rows.append(row)
    out = {"form": form.ident, "chunks": rows}
    if form.tail:
        out["tail"] = form.tail.hex()
    return out


def _pack_form(node, directory):
    chunks = []
    for row in node["chunks"]:
        if "dir" in row:
            chunks.append(Chunk(row["id"], form=_pack_form(row, os.path.join(directory, row["dir"])), pad=row.get("pad")))
        else:
            chunks.append(Chunk(row["id"], data=read_file(os.path.join(directory, row["file"])), pad=row.get("pad")))
    return Form(node["form"], chunks, bytes.fromhex(node.get("tail", "")))
