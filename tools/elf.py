"""Имена, которые 32-битный файл ELF просит и отдаёт."""
import struct


def symbols(data):
    """(импорт, экспорт, имена разделов)"""
    if data[:7] != b"\x7fELF\1\1\1" or struct.unpack_from("<HH", data, 16) not in ((3, 3), (2, 3)):
        raise ValueError("не 32-битный файл x86")
    at, size, count, names = struct.unpack_from("<I", data, 32)[0], *struct.unpack_from("<HHH", data, 46)
    section = [struct.unpack_from("<10I", data, at + i * size) for i in range(count)]
    text = lambda base, i: data[base + i:data.index(b"\0", base + i)].decode("latin1")
    imports, exports = set(), set()
    for s in section:
        if s[1] == 11:   # SHT_DYNSYM
            strings = section[s[6]][4]
            for i in range(s[4] + 16, s[4] + s[5], 16):
                name, _, _, _, _, home = struct.unpack_from("<IIIBBH", data, i)
                (exports if home else imports).add(text(strings, name))
    return imports, exports, {text(section[names][4], s[0]) for s in section}
