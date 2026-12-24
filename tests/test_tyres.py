"""Поиск шин в HmiMain3D: python3 tests/test_tyres.py [HmiMain3D]. Без файла: на маленьком подобии с теми же командами."""
import pathlib
import struct
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "tools"))
import tyres

BASE, NAME, TYPE, TABLE, CODE, FORTY, TEN = 0x8048000, 0x200, 0x240, 0x280, 0x400, 0x300, 0x304
POINTER = 0x9900D30
u = lambda *v: struct.pack("<%dI" % len(v), *v)


def program(temp=0x4E, bar=0x56, forty=40.0, invalid=0xFFFE, pointer=POINTER):
    """Конструктор, деструктор и две функции перевода единиц, как их собрал компилятор BMW."""
    d = bytearray(0x1000)
    d[:52] = b"\x7fELF\1\1\1" + bytes(9) + struct.pack("<HHIIIIIHHHHHH", 2, 3, 1, BASE + CODE, 52, 0, 0, 52, 32, 1, 0, 0, 0)
    d[52:84] = struct.pack("<8I", 1, 0, BASE, BASE, len(d), len(d), 5, 0x1000)
    d[NAME:NAME + 24] = b"19CDevVehTyresMonitor\0".ljust(24, b"\0")
    d[TYPE:TYPE + 8] = u(0x98C0000, BASE + NAME)
    d[TABLE:TABLE + 16] = u(0, BASE + TYPE, BASE + CODE, BASE + CODE)
    d[FORTY:FORTY + 8] = struct.pack("<ff", forty, 10.0)
    code = b"\xc7\x03" + u(BASE + TABLE + 8) + b"\x90" * 40
    for i in range(4):
        for at in (temp, bar):
            code += b"\x66\xc7\x43" + bytes([at + 2 * i]) + struct.pack("<H", invalid)
    code += b"\xc3" + b"\x90" * 200
    code += b"\xc7\x03" + u(BASE + TABLE + 8) + b"\x90" * 30 + b"\xc7\x05" + u(pointer, 0) + b"\xc3" + b"\x90" * 200
    code += b"\x83\x3d" + u(pointer) + b"\x00\x90\x90"
    code += bytes.fromhex("0fb71450 660f6ec2 660fd645f8 df6df8 d825") + u(BASE + FORTY) + b"\xc9\xc3"
    code += bytes.fromhex("0fb7545008 660f6ec2 660fd645f8 df6df8 d835") + u(BASE + TEN) + b"\xc9\xc3"
    d[CODE:CODE + len(code)] = code
    return bytes(d)


assert tyres.find(program()) == {"pointer": POINTER, "type": BASE + TABLE + 8, "temp": 0x4E, "bar": 0x56}
assert tyres.config(program()) == "9900d30 %x 4e 56 0123\n" % (BASE + TABLE + 8)
for broken in (program(bar=0x60), program(forty=32.0), program(invalid=0), b"", b"iwlyfmbp" + bytes(500), program().replace(b"19CDev", b"19CXev"),
               program().replace(b"\x83\x3d" + u(POINTER), b"\x90" * 6)):   # не то, что мы разбирали: лучше "--", чем чужие числа
    try:
        tyres.find(broken)
        raise SystemExit("принята непонятная программа")
    except ValueError:
        pass
if len(sys.argv) > 1:
    print(tyres.config(pathlib.Path(sys.argv[1]).read_bytes()), end="")
print("tyres: all passed")
