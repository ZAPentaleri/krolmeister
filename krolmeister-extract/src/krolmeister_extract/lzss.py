# Part of the Krolmeister Project (2019-2026).

"""LZSS codec used by CIF trees, CIF files and AVF video.

The scheme is Haruhiko Okumura's 1989 LZSS (4096-byte ring buffer primed with
spaces, write position starting at 4078, matches of 3..18 bytes), with one
twist: every byte of the compressed stream has a running 8-bit counter added
to it, starting at zero.

`compress` is a faithful port of the encoder in Okumura's LZSS.C, including
its binary search trees, because the match the encoder picks depends on tree
state and the output has to be byte-identical to what the original tools
produced.
"""

N = 4096
F = 18
THRESHOLD = 2
NIL = N

_SUB = [bytes((b - k) & 0xFF for b in range(256)) for k in range(256)]
_ADD = [bytes((b + k) & 0xFF for b in range(256)) for k in range(256)]


def _shift(data, tables):
    out = bytearray(data)
    for k in range(1, 256):
        out[k::256] = out[k::256].translate(tables[k])
    return bytes(out)


def unmask(data):
    """Remove the running-counter obfuscation from a compressed stream."""
    return _shift(data, _SUB)


def mask(data):
    """Apply the running-counter obfuscation to a plain LZSS stream."""
    return _shift(data, _ADD)


def decompress(data, size):
    """Decode `data` and return exactly `size` bytes."""
    return _decode(data, size)[0]


def decompress_all(data):
    """Decode `data` until it runs out, for streams whose unpacked size is not stored."""
    return _decode(data, None)[0]


def consumed(data, size):
    """Return how many compressed bytes are needed to produce `size` bytes."""
    return _decode(data, size)[1]


def _decode(data, size):
    src = unmask(data)
    n = len(src)
    ring = bytearray(b" " * N)
    r = N - F
    out = bytearray()
    i = 0
    flags = 0
    while size is None or len(out) < size:
        flags >>= 1
        if not flags & 0x100:
            if i >= n:
                break
            flags = src[i] | 0xFF00
            i += 1
        if flags & 1:
            if i >= n:
                break
            c = src[i]
            i += 1
            out.append(c)
            ring[r] = c
            r = (r + 1) & 4095
        else:
            if i + 1 >= n:
                break
            lo = src[i]
            hi = src[i + 1]
            i += 2
            pos = lo | ((hi & 0xF0) << 4)
            for k in range((hi & 0x0F) + THRESHOLD + 1):
                c = ring[(pos + k) & 4095]
                out.append(c)
                ring[r] = c
                r = (r + 1) & 4095
    if size is None:
        return bytes(out), i
    if len(out) < size:
        raise ValueError("LZSS stream ended after %d of %d bytes" % (len(out), size))
    del out[size:]
    return bytes(out), i


def compress(data):
    """Encode `data` exactly as Okumura's LZSS.C does, then apply the mask."""
    length = len(data)
    if length == 0:
        return b""

    text = bytearray(b" " * (N + F - 1))
    lson = [NIL] * (N + 1)
    rson = [NIL] * (N + 257)
    dad = [NIL] * (N + 1)
    match_position = 0
    match_length = 0

    def insert_node(r):
        nonlocal match_position, match_length
        cmp = 1
        p = N + 1 + text[r]
        rson[r] = NIL
        lson[r] = NIL
        match_length = 0
        key = text[r:r + F]
        while True:
            if cmp >= 0:
                if rson[p] != NIL:
                    p = rson[p]
                else:
                    rson[p] = r
                    dad[r] = p
                    return
            else:
                if lson[p] != NIL:
                    p = lson[p]
                else:
                    lson[p] = r
                    dad[r] = p
                    return
            other = text[p:p + F]
            if key == other:
                match_position = p
                match_length = F
                break
            i = 1
            while key[i] == other[i]:
                i += 1
            cmp = key[i] - other[i]
            if i > match_length:
                match_position = p
                match_length = i
        dad[r] = dad[p]
        lson[r] = lson[p]
        rson[r] = rson[p]
        dad[lson[p]] = r
        dad[rson[p]] = r
        if rson[dad[p]] == p:
            rson[dad[p]] = r
        else:
            lson[dad[p]] = r
        dad[p] = NIL

    def delete_node(p):
        if dad[p] == NIL:
            return
        if rson[p] == NIL:
            q = lson[p]
        elif lson[p] == NIL:
            q = rson[p]
        else:
            q = lson[p]
            if rson[q] != NIL:
                while True:
                    q = rson[q]
                    if rson[q] == NIL:
                        break
                rson[dad[q]] = lson[q]
                dad[lson[q]] = dad[q]
                lson[q] = lson[p]
                dad[lson[p]] = q
            rson[q] = rson[p]
            dad[rson[p]] = q
        dad[q] = dad[p]
        if rson[dad[p]] == p:
            rson[dad[p]] = q
        else:
            lson[dad[p]] = q
        dad[p] = NIL

    out = bytearray()
    code_buf = bytearray(17)
    code_buf_ptr = 1
    bit = 1
    s = 0
    r = N - F

    ln = min(F, length)
    text[r:r + ln] = data[:ln]
    src = ln
    for i in range(1, F + 1):
        insert_node(r - i)
    insert_node(r)

    while ln > 0:
        if match_length > ln:
            match_length = ln
        if match_length <= THRESHOLD:
            match_length = 1
            code_buf[0] |= bit
            code_buf[code_buf_ptr] = text[r]
            code_buf_ptr += 1
        else:
            code_buf[code_buf_ptr] = match_position & 0xFF
            code_buf[code_buf_ptr + 1] = ((match_position >> 4) & 0xF0) | (match_length - (THRESHOLD + 1))
            code_buf_ptr += 2
        bit = (bit << 1) & 0xFF
        if bit == 0:
            out += code_buf[:code_buf_ptr]
            code_buf[0] = 0
            code_buf_ptr = 1
            bit = 1
        last_match_length = match_length
        i = 0
        while i < last_match_length and src < length:
            c = data[src]
            src += 1
            delete_node(s)
            text[s] = c
            if s < F - 1:
                text[s + N] = c
            s = (s + 1) & 4095
            r = (r + 1) & 4095
            insert_node(r)
            i += 1
        while i < last_match_length:
            i += 1
            delete_node(s)
            s = (s + 1) & 4095
            r = (r + 1) & 4095
            ln -= 1
            if ln:
                insert_node(r)
    if code_buf_ptr > 1:
        out += code_buf[:code_buf_ptr]
    return mask(out)
