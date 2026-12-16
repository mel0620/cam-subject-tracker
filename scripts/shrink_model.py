"""Store an ONNX model's large weights as 16-bit floats, using only the standard library.

Each converted weight gets a Cast node back to 32-bit. ONNX Runtime folds those while
loading, so the model still runs in 32-bit and only the file gets smaller.
"""
import struct
import sys
from pathlib import Path

FLOAT, FLOAT16 = 1, 10  # TensorProto.DataType
SMALL = 256             # Weights up to this many values stay 32-bit. They save next to nothing.
CHUNK = 1 << 16


def varint(data, at):
    value = shift = 0
    while True:
        byte = data[at]
        at += 1
        value |= (byte & 127) << shift
        if byte < 128:
            return value, at
        shift += 7


def fields(data):
    """Yield (field number, value, the field's whole encoding) for one protobuf message."""
    at = 0
    while at < len(data):
        start = at
        key, at = varint(data, at)
        kind = key & 7
        if kind == 0:
            value, at = varint(data, at)
        else:
            if kind == 2:
                size, at = varint(data, at)
            elif kind in (1, 5):
                size = 8 if kind == 1 else 4
            else:
                raise ValueError(f"Unsupported protobuf wire type {kind}")
            if at + size > len(data):
                raise ValueError("The model file is cut short")
            value = data[at:at + size]
            at += size
        yield key >> 3, value, data[start:at]


def encode(value):
    out = bytearray()
    while value > 127:
        out.append(value & 127 | 128)
        value >>= 7
    out.append(value)
    return bytes(out)


def number(field, value):
    return encode(field << 3) + encode(value)


def block(field, value):
    return encode(field << 3 | 2) + encode(len(value)) + value


def halve(data):
    """Round 32-bit floats to 16-bit. struct rounds to nearest even, as numpy does."""
    out = []
    for at in range(0, len(data), CHUNK * 4):
        part = data[at:at + CHUNK * 4]
        count = len(part) // 4
        out.append(struct.pack(f"<{count}e", *struct.unpack(f"<{count}f", part)))
    return b"".join(out)


def convert(tensor):
    """Return (name, 16-bit tensor), or None for a tensor that should stay as it is."""
    dims, kind, name, raw, values = [], 0, b"", None, []
    for field, value, _ in fields(tensor):
        if field == 1:
            # Repeated integers may be stored one by one or packed together.
            if isinstance(value, int):
                dims.append(value)
            else:
                at = 0
                while at < len(value):
                    dim, at = varint(value, at)
                    dims.append(dim)
        elif field == 2:
            kind = value
        elif field == 4:
            values.append(bytes(value))
        elif field == 8:
            name = bytes(value)
        elif field == 9:
            raw = value
    count = 1
    for dim in dims:
        count *= dim
    if kind != FLOAT or count <= SMALL:
        return None
    weights = b"".join(values) if raw is None else raw
    if len(weights) != count * 4:
        raise ValueError(f"Unexpected data size for weight {name.decode()}")
    shape = b"".join(number(1, dim) for dim in dims)
    return name, shape + number(2, FLOAT16) + block(8, name + b"_half") + block(9, halve(weights))


def cast(name):
    to_float = block(1, b"to") + number(3, FLOAT) + number(20, 2)  # 2 marks an integer attribute.
    return block(1, name + b"_half") + block(2, name) + block(4, b"Cast") + block(5, to_float)


def shrink_graph(graph):
    converted, body = [], []
    for field, value, whole in fields(graph):
        result = convert(value) if field == 5 else None
        if result:
            converted.append(result[0])
            whole = block(5, result[1])
        body.append((field, value, whole))
    if not converted:
        raise ValueError("The model has no 32-bit weights to convert")
    # Older models also list weights as inputs, which would clash with the Cast outputs.
    names = set(converted)
    kept = [whole for field, value, whole in body
            if field != 11 or not any(f == 1 and bytes(v) in names for f, v, _ in fields(value))]
    # Nodes must be in running order, so the casts come first.
    return b"".join([block(1, cast(name)) for name in converted] + kept)


def main():
    if len(sys.argv) != 3:
        sys.exit("Usage: python shrink_model.py SOURCE.onnx RESULT.onnx")
    model = memoryview(Path(sys.argv[1]).read_bytes())
    Path(sys.argv[2]).write_bytes(b"".join(
        block(7, shrink_graph(value)) if field == 7 else whole for field, value, whole in fields(model)))


if __name__ == "__main__":
    main()
