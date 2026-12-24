"""Имена, которые 32-битный файл ELF просит и отдаёт."""
import struct


def symbols(data):
    """(импорт, экспорт, имена разделов). ValueError, если имён прочитать нельзя: пустой ответ означал бы "ничего нет"."""
    if data[:7] != b"\x7fELF\1\1\1" or struct.unpack_from("<HH", data, 16) not in ((3, 3), (2, 3)):
        raise ValueError("не 32-битный файл x86")
    text = lambda base, i: data[base + i:data.index(b"\0", base + i)].decode("latin1")
    at, size, count, names = struct.unpack_from("<I", data, 32)[0], *struct.unpack_from("<HHH", data, 46)
    section = [struct.unpack_from("<10I", data, at + i * size) for i in range(count)] if at else []
    tables = [(s[4], s[5] // 16, section[s[6]][4]) for s in section if s[1] == 11] or [dynamic(data)]   # 11: SHT_DYNSYM
    imports, exports = set(), set()
    for table, total, strings in tables:
        for i in range(table + 16, table + total * 16, 16):
            name, _, _, _, _, home = struct.unpack_from("<IIIBBH", data, i)
            (exports if home else imports).add(text(strings, name))
    return imports, exports, {text(section[names][4], s[0]) for s in section}


def dynamic(data):
    """(таблица имён, сколько их, строки) без разделов: так, как их ищет загрузчик. В образе прошивки разделов нет."""
    at, size, count = struct.unpack_from("<I", data, 28)[0], *struct.unpack_from("<HH", data, 42)
    parts = [struct.unpack_from("<8I", data, at + i * size) for i in range(count)]
    def offset(address):
        for kind, off, start, _, length, *_ in parts:
            if kind == 1 and start <= address < start + length:
                return off + address - start
        raise ValueError("таблица имён вне файла")
    tags = {}
    for kind, off, _, _, length, *_ in parts:
        if kind == 2:
            for i in range(off, off + length, 8):
                tag, value = struct.unpack_from("<II", data, i)
                if not tag:
                    break
                tags.setdefault(tag, value)
    if not {4, 5, 6} <= set(tags):   # DT_HASH, DT_STRTAB, DT_SYMTAB
        raise ValueError("в файле нет таблицы имён")
    return offset(tags[6]), struct.unpack_from("<I", data, offset(tags[4]) + 4)[0], offset(tags[5])
