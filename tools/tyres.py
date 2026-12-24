"""Где в iDrive лежат давление и температура шин: python tools/tyres.py HmiMain3D

Штатная страница "Состояние а/м" берёт их из объекта CDevVehTyresMonitor. Адреса у каждой версии прошивки свои, поэтому
ищем по имени класса и по командам, которые с ним работают. Перевод единиц тоже проверяем: температура = число - 40,
давление = число / 10 бар. Хоть что-то не сошлось: ValueError, и экран вместо чисел показывает "--".
"""
import re
import struct
import sys

ORDER = "0123"   # колёса: перед левое, перед правое, зад левое, зад правое. Предположение, сверить в машине


class Program:
    def __init__(self, data):
        if data[:7] != b"\x7fELF\1\1\1":
            raise ValueError("не программа x86 или она сжата")
        at, size, count = struct.unpack_from("<I", data, 28)[0], *struct.unpack_from("<HH", data, 42)
        self.data = data
        self.parts = [p for p in (struct.unpack_from("<8I", data, at + i * size) for i in range(count)) if p[0] == 1]

    def address(self, offset):
        for _, off, start, _, length, *_ in self.parts:
            if off <= offset < off + length:
                return start + offset - off
        return None

    def offset(self, address):
        for _, off, start, _, length, *_ in self.parts:
            if start <= address < start + length:
                return off + address - start
        raise ValueError("адрес вне программы")

    def places(self, value):
        """Адреса, где записано это слово."""
        found = (self.address(m.start()) for m in re.finditer(re.escape(struct.pack("<I", value)), self.data))
        return [a for a in found if a]

    def real(self, address):
        return struct.unpack_from("<f", self.data, self.offset(address))[0]


def one(values, what):
    values = set(values)
    if len(values) != 1:
        raise ValueError("%s: вариантов %d" % (what, len(values)))
    return values.pop()


def find(data):
    p = Program(data)
    word = lambda b: struct.unpack("<I", b)[0]
    name = p.address(one((m.start() for m in re.finditer(rb"19CDevVehTyresMonitor\0", data)), "имя класса"))
    kinds = [a - 4 for a in p.places(name)]                                  # описание типа: имя вторым словом
    tables = [a + 4 for k in kinds for a in p.places(k) if data[p.offset(a - 4):p.offset(a - 4) + 4] == b"\0\0\0\0"]
    table = one(tables, "таблица класса")
    starts = [m.start() for m in re.finditer(rb"\xc7[\x00-\x07]" + re.escape(struct.pack("<I", table)), data)]
    halves, pointers = set(), set()
    for s in starts:
        body = data[s:s + 0xC0]
        fields = sorted(m[1][0] for m in re.finditer(rb"\x66\xc7[\x40-\x47](.)\xfe\xff", body, re.S))
        if fields:
            halves.add(tuple(fields))
        pointers.update(word(m[1]) for m in re.finditer(rb"\xc7\x05(....)\0\0\0\0", body, re.S))
    fields = one(halves, "поля шин")
    if fields != tuple(range(fields[0], fields[0] + 16, 2)):
        raise ValueError("поля шин идут не подряд")
    # указатель на единственный объект: деструктор его обнуляет, остальные сначала проверяют
    pointer = one((x for x in pointers if b"\x83\x3d" + struct.pack("<I", x) + b"\0" in data), "указатель на объект")
    push = rb"\x66\x0f\x6e\xc2\x66\x0f\xd6\x45\xf8\xdf\x6d\xf8"
    if not any(p.real(word(m[1])) == 40 for m in re.finditer(rb"\x0f\xb7\x14\x50" + push + rb"\xd8\x25(....)", data, re.S)):
        raise ValueError("перевод температуры другой")
    if not any(p.real(word(m[1])) == 10 for m in re.finditer(rb"\x0f\xb7\x54\x50\x08" + push + rb"\xd8\x35(....)", data, re.S)):
        raise ValueError("перевод давления другой")
    return {"pointer": pointer, "type": table, "temp": fields[0], "bar": fields[0] + 8}


def config(data):
    """Строка для tyres.cfg, её читает core/tyre_memory.hpp."""
    f = find(data)
    return "%x %x %x %x %s\n" % (f["pointer"], f["type"], f["temp"], f["bar"], ORDER)


if __name__ == "__main__":
    with open(sys.argv[1], "rb") as f:
        print(config(f.read()), end="")
