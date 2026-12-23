"""Check the grid + battery + focal QEMU run described in docs/menu-localization.md."""
import json
import struct
import sys
from pathlib import Path

from test_menu_locale import rows


def check(folder, firmware):
    manifest = json.loads((folder / 'combo/Z62APP.BIN.json').read_text())
    symbols = manifest['symbols']
    loaded = (folder / 'loaded.bin').read_bytes()
    roots = (folder / 'roots.bin').read_bytes()
    rom = firmware.read_bytes()
    base = 0xd1000000

    def read(address, size):
        if address >= base:
            start, data = address - base, loaded
        else:
            start, data = address - 0x10020000, rom
        assert 0 <= start <= len(data) - size
        return data[start:start + size]

    def word(address):
        return int.from_bytes(read(address, 4), 'little')

    def pointer(table, n):
        return word(table + 4 * n)

    assert word(base + symbols['z62_labels_ready']) == 1
    texts, styles, offsets, attrs = struct.unpack_from('<4I', roots, 16)
    assert texts == 0x116c1ffc
    assert read(styles, 0x9e4) == read(0x11081940, 0x9e4)
    keys = ['FOCAL', 'BATTERY', 'GOLDEN', 'ON', 'OFF']
    labels = [r for r in rows() if r[1] in keys]
    assert [r[1] for r in labels] == keys
    for lang in range(36):
        index = pointer(offsets, lang)
        attr = pointer(attrs, lang)
        assert read(index, 0x9e5 * 4) == read(pointer(0x116c1f6c, lang), 0x9e5 * 4)
        assert read(attr, 0x9e4) == read(pointer(0x116c208c, lang), 0x9e4)
        for i, label in enumerate(labels, 0x9e5):
            start, end = pointer(index, i), pointer(index, i + 1)
            text = read(pointer(texts, lang) + start, end - start).decode('utf-16le')
            assert text == label[{8: 3, 9: 4}.get(lang, 2)], (lang, i, text)
    print('36 stock banks preserved, 180 labels decoded')

    faces, sizes, groups = struct.unpack_from('<3I', roots)
    for table, stock, count in ((faces, 0x10c10bbc, 24), (sizes, 0x10c10c1c, 24),
                                (groups, 0x1094c048, 18)):
        assert read(table, count * 4) == read(stock, count * 4)
    font = pointer(faces, 24)
    assert read(pointer(groups, 18) + 64, 1) == read(pointer(groups, 18) + 72, 1) == bytes([24])
    mapping, index, outlines = struct.unpack('<3I', read(font + 40, 12))
    expected = sorted(set('\0黄金分割黃電量百分比顯示电显'))
    assert int.from_bytes(read(font + mapping + 6, 2), 'little') == len(expected)
    for i, char in enumerate(expected):
        code, glyph = struct.unpack('<HH', read(font + mapping + 8 + i * 6, 4))
        assert code == ord(char) and glyph == i
        start, end = struct.unpack('<HH', read(font + index + 10 + 2 * i, 4))
        assert start < end <= pointer(sizes, 24) - outlines
    assert end == pointer(sizes, 24) - outlines
    print('supplemental font map and outline bounds OK')

    def row(name, index, key, skip=0):
        address = base + symbols[name] + skip + 28 * index
        assert word(address) == 0x9e5 + keys.index(key), (name, index, hex(word(address)))
        assert not word(address + 16) & 0x200

    row('z62_grid_menu', 0, 'OFF')
    row('z62_grid_menu', 3, 'GOLDEN')
    print('grid rows OK')
    for i, key in enumerate(('BATTERY', 'FOCAL'), 2):
        row('module_config_menu', i, key)
        for n, choice in enumerate(('OFF', 'ON')):
            row(key.lower() + '_page', n, choice, 30 * 4)
    print('setup rows and choices OK')


if __name__ == '__main__':
    check(Path(sys.argv[1]), Path(sys.argv[2]))
