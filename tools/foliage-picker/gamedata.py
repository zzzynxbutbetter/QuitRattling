"""Readers for the parts of Fallout 4's data that the picker needs: BA2 archives and plugin records."""
import struct
import zlib
from pathlib import Path


class Archives:
    """Every file in the given .ba2 archives, looked up by lowercase backslash path."""

    def __init__(self, paths):
        self.files = {}
        for path in paths:
            if path.exists():
                self._index(path)

    def _index(self, path):
        with open(path, "rb") as f:
            magic, version, kind, count, names_at = struct.unpack("<4sI4sIQ", f.read(24))
            if magic != b"BTDX":
                raise ValueError(f"{path} is not a BA2 archive")
            if version in (2, 3):
                f.read(8 if version == 2 else 12)
            entries = []
            for _ in range(count):
                if kind == b"GNRL":
                    e = struct.unpack("<I4sIIQIII", f.read(36))
                    entries.append(("file", path, e[4], e[5], e[6]))
                else:
                    head = struct.unpack("<I4sIBBHHHBBH", f.read(24))
                    chunks = [struct.unpack("<QIIHHI", f.read(24))[:3] for _ in range(head[4])]
                    height, width, mips, fmt, cube = head[6], head[7], head[8], head[9], head[10] & 1
                    entries.append(("tex", path, height, width, mips, fmt, cube, chunks))
            f.seek(names_at)
            for entry in entries:
                (length,) = struct.unpack("<H", f.read(2))
                name = f.read(length).decode("cp1252").lower().replace("/", "\\")
                self.files[name] = entry

    def __contains__(self, name):
        return name in self.files

    def read(self, name):
        entry = self.files[name]
        with open(entry[1], "rb") as f:
            def chunk(offset, packed, size):
                f.seek(offset)
                return zlib.decompress(f.read(packed)) if packed else f.read(size)

            if entry[0] == "file":
                return chunk(*entry[2:])
            _, _, height, width, mips, fmt, cube, chunks = entry
            # Rebuild the DDS header (with the DX10 extension) that BA2 strips off.
            header = struct.pack("<4s7I44x", b"DDS ", 124, 0x1007 | 0x20000, height, width, 0, 1, mips)
            header += struct.pack("<II4s5I", 32, 4, b"DX10", 0, 0, 0, 0, 0)
            header += struct.pack("<5I", 0x1000, 0, 0, 0, 0)
            header += struct.pack("<5I", fmt, 3, 4 if cube else 0, 1, 0)
            return header + b"".join(chunk(*c) for c in chunks)


def records(path, wanted):
    """Yield (type, form_id, body) for records of the wanted types, walking into every group."""
    data = Path(path).read_bytes()
    pos = 0
    end = len(data)
    while pos < end:
        kind = data[pos:pos + 4]
        size, flags, form_id = struct.unpack_from("<III", data, pos + 4)
        if kind == b"GRUP":
            pos += 24
            continue
        if kind in wanted:
            body = data[pos + 24:pos + 24 + size]
            if flags & 0x40000:
                body = zlib.decompress(body[4:])
            yield kind, form_id, body
        pos += 24 + size


def subrecords(body):
    pos = 0
    big = None
    while pos < len(body):
        kind, size = struct.unpack_from("<4sH", body, pos)
        pos += 6
        if kind == b"XXXX":
            (big,) = struct.unpack_from("<I", body, pos)
            pos += size
            continue
        if big is not None:
            size, big = big, None
        yield kind, body[pos:pos + size]
        pos += size


def zstring(value):
    return value.split(b"\0")[0].decode("cp1252")


def masters(path):
    with open(path, "rb") as f:
        head = f.read(24)
        body = f.read(struct.unpack_from("<I", head, 4)[0])
    return [zstring(v) for k, v in subrecords(body) if k == b"MAST"]


# --- NIF (Fallout 4, BS version 130) ---------------------------------------------------------

NODE_TYPES = {"NiNode", "BSFadeNode", "BSLeafAnimNode", "BSTreeNode", "BSMultiBoundNode",
              "NiSwitchNode", "BSOrderedNode", "BSValueNode", "NiBillboardNode", "BSDamageStage",
              "BSBlastNode", "BSDebrisNode", "NiBSAnimationNode"}
SHAPE_TYPES = {"BSTriShape", "BSSubIndexTriShape", "BSMeshLODTriShape"}


class Reader:
    def __init__(self, data, pos=0):
        self.data, self.pos = data, pos

    def get(self, fmt):
        values = struct.unpack_from("<" + fmt, self.data, self.pos)
        self.pos += struct.calcsize("<" + fmt)
        return values[0] if len(values) == 1 else values

    def skip_list(self, extra=0):
        """Skip a counted list of 4-byte values, then `extra` more bytes."""
        count = self.get("I")
        self.pos += 4 * count + extra

    def text(self, length_fmt):
        length = self.get(length_fmt)
        value = self.data[self.pos:self.pos + length]
        self.pos += length
        return zstring(value)


def _blocks(data):
    r = Reader(data, data.index(b"\n") + 1)
    _version, _endian, _user, count, bsver = r.get("IBIII")
    if bsver != 130:
        raise ValueError(f"unsupported NIF BS version {bsver}")
    for _ in range(4):
        r.text("B")
    types = [r.text("I") for _ in range(r.get("H"))]
    type_of = [types[r.get("H") & 0x7FFF] for _ in range(count)]
    sizes = [r.get("I") for _ in range(count)]
    string_count, _longest = r.get("II")
    strings = [r.text("I") for _ in range(string_count)]
    r.skip_list()
    blocks = []
    for kind, size in zip(type_of, sizes):
        blocks.append((kind, r.pos))
        r.pos += size
    return blocks, strings


def _av_object(r):
    """Name index and local transform shared by nodes and shapes."""
    name = r.get("i")
    r.skip_list(4)                  # extra data refs, controller
    r.get("I")                      # flags
    t = r.get("3f")
    m = r.get("9f")
    s = r.get("f")
    r.get("i")                      # collision object
    return name, (t, m, s)


def _apply(transform, p):
    t, m, s = transform
    return tuple(s * (m[3 * i] * p[0] + m[3 * i + 1] * p[1] + m[3 * i + 2] * p[2]) + t[i] for i in range(3))


def parse_nif(data):
    """Return the shapes as {positions, uvs, indices, material, texture}, in model space."""
    blocks, strings = _blocks(data)
    string = lambda i: strings[i] if 0 <= i < len(strings) else ""
    parents = {}
    nodes = {}
    shapes = []
    for index, (kind, offset) in enumerate(blocks):
        r = Reader(data, offset)
        if kind in NODE_TYPES:
            _, nodes[index] = _av_object(r)
            for _ in range(r.get("I")):
                parents[r.get("i")] = index
        elif kind in SHAPE_TYPES:
            _, local = _av_object(r)
            r.get("4f")             # bounding sphere
            _skin, shader, _alpha = r.get("3i")
            desc, triangles, vertices, size = r.get("QIHI")
            if not size:
                continue
            stride = (desc & 0xF) * 4
            flags = desc >> 44
            uv_at = ((desc >> 8) & 0xF) * 4 if flags & 0x2 else None
            position = "3f" if flags & 0x400 else "3e"
            positions, uvs = [], []
            for v in range(vertices):
                at = r.pos + v * stride
                positions.append(struct.unpack_from("<" + position, data, at))
                uvs.append(struct.unpack_from("<2e", data, at + uv_at) if uv_at is not None else (0.0, 0.0))
            indices = struct.unpack_from(f"<{triangles * 3}H", data, r.pos + vertices * stride)
            shapes.append((index, local, shader, positions, uvs, indices))

    out = []
    for index, local, shader, positions, uvs, indices in shapes:
        chain = [local]
        node = parents.get(index)
        while node is not None:
            chain.append(nodes[node])
            node = parents.get(node)
        for transform in chain:
            positions = [_apply(transform, p) for p in positions]
        material, texture = "", ""
        if 0 <= shader < len(blocks) and blocks[shader][0] == "BSLightingShaderProperty":
            r = Reader(data, blocks[shader][1])
            r.get("I")              # shader type
            material = string(r.get("i"))
            r.skip_list(4)
            r.pos += 24             # shader flags, UV offset and scale
            textures = r.get("i")
            if 0 <= textures < len(blocks):
                r = Reader(data, blocks[textures][1])
                if r.get("I"):
                    texture = r.text("I")
        out.append({"positions": positions, "uvs": uvs, "indices": indices,
                    "material": material, "texture": texture})
    return out
