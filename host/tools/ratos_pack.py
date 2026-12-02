# SPDX-License-Identifier: GPL-3.0-only
"""RPK1 pack builder (design 12.2, plan Task 14). Stdlib only.

    python3 -I -X utf8 host/tools/ratos_pack.py --tree host/test/cfg/ref/tree --out host/test/ratos/pack/ratos.rpk [--seq 1]
    python3 -I -X utf8 host/tools/ratos_pack.py --selftest

The image layout (all integers little-endian):
  header, 128 bytes at offset 0:
    0 "RPK1" | 4 u16 version=1 | 6 u16 header_len=128 | 8 u32 seq | 12 u32 file_count | 16 u32 index_off=128 | 20 u32 index_len
    24 u32 data_off | 28 u32 data_len | 32 u8[20] tree_commit | 52 u8[20] configurator_commit | 72 u8[32] sha256 of
    [index_off, data_off+data_len) | 104 u32 flags=0 | 108 u8[16] reserved | 124 u32 crc32(bytes 0..123)
  index at index_off: file_count entries of 20 bytes {path_off, path_len, data_off, data_len, crc32} (path_off relative to
    index_off, data_off relative to the header's data_off), sorted by path bytes strictly; then the path table (the paths back to
    back in entry order, UTF-8, no leading slash, no NUL), zero padded to a multiple of 4.
  data: the files back to back in entry order, each zero padded to a multiple of 4.
Source text is converted exactly as Python's universal newlines do (CRLF and lone CR to LF) and must be valid UTF-8."""
import hashlib, os, struct, sys, zlib

MAX_IMAGE = 0x180000
HEADER_LEN = 128


def _pad4(n):
    return (n + 3) & ~3


def normalize_text(path, data):
    try:
        data.decode('utf-8')
    except UnicodeDecodeError as e:
        raise ValueError('%s: invalid UTF-8 (%s)' % (path, e))
    return data.replace(b'\r\n', b'\n').replace(b'\r', b'\n')


def build_pack(files, seq, tree_commit_hex, configurator_commit_hex):
    """files: dict path -> bytes. Returns the image bytes."""
    tree = bytes.fromhex(tree_commit_hex)
    cfgr = bytes.fromhex(configurator_commit_hex)
    if len(tree) != 20 or len(cfgr) != 20:
        raise ValueError('commit ids must be 40 hex digits')
    items = []
    for path, data in files.items():
        raw = path.encode('utf-8')
        if not raw or raw.startswith(b'/') or raw.endswith(b'/') or b'\0' in raw or b'//' in raw:
            raise ValueError('%s: bad path' % path)
        if any(c in ('.', '..') for c in path.split('/')):
            raise ValueError('%s: bad path component' % path)
        items.append((raw, normalize_text(path, data)))
    items.sort(key=lambda it: it[0])
    for a, b in zip(items, items[1:]):
        if a[0] == b[0]:
            raise ValueError('%s: duplicate path' % a[0].decode('utf-8'))
    names = set(r for r, _ in items)
    for raw, _ in items:
        parts = raw.split(b'/')
        for i in range(1, len(parts)):
            if b'/'.join(parts[:i]) in names:
                raise ValueError('%s: a file and a directory share the name' % b'/'.join(parts[:i]).decode('utf-8'))
    n = len(items)
    table = b''.join(r for r, _ in items)
    index_len = _pad4(n * 20 + len(table))
    index = bytearray()
    path_off = n * 20
    data_off = 0
    data = bytearray()
    for raw, content in items:
        index += struct.pack('<5I', path_off, len(raw), data_off, len(content), zlib.crc32(content) & 0xFFFFFFFF)
        path_off += len(raw)
        data += content + b'\0' * (_pad4(len(content)) - len(content))
        data_off = len(data)
    index += table
    index += b'\0' * (index_len - len(index))
    body = bytes(index) + bytes(data)
    digest = hashlib.sha256(body).digest()
    head = bytearray()
    head += b'RPK1' + struct.pack('<HHIIII', 1, HEADER_LEN, seq, n, HEADER_LEN, index_len)
    head += struct.pack('<II', HEADER_LEN + index_len, len(data))
    head += tree + cfgr + digest + struct.pack('<I', 0) + b'\0' * 16
    assert len(head) == 124, len(head)
    head += struct.pack('<I', zlib.crc32(bytes(head)) & 0xFFFFFFFF)
    return bytes(head) + body


def parse_pack(image):
    """Independent reader for the selftest and the generator: returns (header dict, {path: bytes}); raises ValueError."""
    if len(image) < HEADER_LEN or image[:4] != b'RPK1':
        raise ValueError('magic')
    (ver, hlen, seq, n, ioff, ilen, doff, dlen) = struct.unpack_from('<HHIIIIII', image, 4)
    if ver != 1 or hlen != HEADER_LEN or ioff != HEADER_LEN or doff != ioff + ilen:
        raise ValueError('header fields')
    if zlib.crc32(image[:124]) & 0xFFFFFFFF != struct.unpack_from('<I', image, 124)[0]:
        raise ValueError('header crc')
    if len(image) != doff + dlen:
        raise ValueError('size')
    if hashlib.sha256(image[ioff:doff + dlen]).digest() != image[72:104]:
        raise ValueError('sha256')
    out = {}
    last = None
    for i in range(n):
        po, pl, do, dl, crc = struct.unpack_from('<5I', image, ioff + 20 * i)
        path = image[ioff + po:ioff + po + pl]
        if last is not None and not path > last:
            raise ValueError('order')
        last = path
        content = image[doff + do:doff + do + dl]
        if zlib.crc32(content) & 0xFFFFFFFF != crc:
            raise ValueError('file crc')
        out[path.decode('utf-8')] = content
    head = {'seq': seq, 'file_count': n, 'index_off': ioff, 'index_len': ilen, 'data_off': doff, 'data_len': dlen,
            'tree_commit': image[32:52].hex(), 'configurator_commit': image[52:72].hex(), 'sha256': image[72:104].hex()}
    return head, out


def selftest():
    c = '0123456789abcdef0123456789abcdef01234567'
    files = {'b/x.cfg': b'one\r\ntwo\rthree\n', 'a.cfg': b'', 'b-y.cfg': b'z' * 5, 'b/c/d.cfg': 'é'.encode('utf-8')}
    img = build_pack(files, 7, c, c)
    head, back = parse_pack(img)
    assert head['seq'] == 7 and head['file_count'] == 4
    assert back == {'b/x.cfg': b'one\ntwo\nthree\n', 'a.cfg': b'', 'b-y.cfg': b'zzzzz', 'b/c/d.cfg': 'é'.encode('utf-8')}
    assert len(img) % 4 == 0
    assert build_pack(files, 7, c, c) == img
    for bad in ({'x': b'\xff'}, {'/x': b''}, {'a': b'', 'a/b': b''}, {'a/../b': b''}):
        try:
            build_pack(bad, 1, c, c)
        except ValueError:
            continue
        raise AssertionError('accepted %r' % list(bad))
    print('selftest ok')


def main(argv):
    if argv == ['--selftest']:
        return selftest()
    seq = 1
    tree = out = None
    i = 0
    while i < len(argv):
        if argv[i] == '--tree' and i + 1 < len(argv):
            tree = argv[i + 1]; i += 2
        elif argv[i] == '--out' and i + 1 < len(argv):
            out = argv[i + 1]; i += 2
        elif argv[i] == '--seq' and i + 1 < len(argv):
            seq = int(argv[i + 1]); i += 2
        else:
            sys.exit('usage: ratos_pack.py --tree DIR --out FILE [--seq N] | --selftest')
    if not tree or not out:
        sys.exit('usage: ratos_pack.py --tree DIR --out FILE [--seq N] | --selftest')
    here = os.path.dirname(os.path.abspath(__file__))
    sys.path.insert(0, os.path.join(here, 'cfg_oracle'))
    import fetch_tree  # the pinned RatOS-configurator commit
    files = {}
    for root, dirs, names in os.walk(tree):
        dirs.sort()
        for nm in sorted(names):
            if nm.endswith('.cfg'):
                full = os.path.join(root, nm)
                with open(full, 'rb') as f:
                    files[os.path.relpath(full, tree).replace(os.sep, '/')] = f.read()
    img = build_pack(files, seq, fetch_tree.COMMIT, fetch_tree.COMMIT)
    if len(img) > MAX_IMAGE:
        sys.exit('image of %d bytes exceeds %d' % (len(img), MAX_IMAGE))
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with open(out, 'wb') as f:
        f.write(img)
    print('packed %d files, %d bytes, sha256 %s' % (len(files), len(img), hashlib.sha256(img).hexdigest()))


if __name__ == '__main__':
    main(sys.argv[1:])
