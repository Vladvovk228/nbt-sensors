"""Температура коробки: описание из файлов BMW и чтение. python3 tests/test_gearbox.py. Файл и машина здесь поддельные."""
import json
import pathlib
import socket
import struct
import sys
import tempfile
import threading

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "tools"))
import gearbox as g


def prg(tables):
    """Файл описания блока: таблицы, всё содержимое под XOR 0xF7."""
    head, body, at = b"", b"", 0x100 + 4 + 0x50 * len(tables)
    for name, rows in tables.items():
        head += name.encode().ljust(0x40, b"\0") + struct.pack("<4I", at + len(body), 0, len(rows[0]), len(rows) - 1)
        body += b"".join(c.encode("latin1") + b"\0" for r in rows for c in r)
    hidden = bytes(b ^ 0xF7 for b in struct.pack("<I", len(tables)) + head + body)
    start = bytearray(0x100)
    start[:15] = b"@EDIABAS OBJECT"
    struct.pack_into("<I", start, 0x84, 0x100)
    return bytes(start) + hidden


COLUMNS = ["ARG", "ID", "RESULTNAME", "INFO", "EINHEIT", "LABEL", "L/H", "DATENTYP", "NAME", "MUL", "DIV", "ADD", "SG_ADR", "SERVICE", "ARG_TABELLE", "RES_TABELLE"]
row = lambda arg, did, unit="-", kind="-", mul="-", div="-", add="-", service="22", res="-": [arg, did, "STAT_" + arg, "Öl", unit, "-", "high", kind, "-", mul, div, add, "-", service, "-", res]
FILE = prg({
    "JOBRESULT": [["SB", "STATUS_TEXT"], ["0x10", "x"]],
    "SG_FUNKTIONEN": [COLUMNS, row("GETRIEBEOELTEMPERATUR", "0x4101", "°C", "unsigned char", "1.0", "1.0", "-50.0"),
                      row("TEMPERATUR_KUEHLMITTEL", "0x4102", "°C", "unsigned char"), row("MESSWERTE", "0x4103", res="RES_0X4103_R"),
                      row("STEUERN_TEMPERATUR_GETRIEBE", "0x4104", "°C", "unsigned char", service="2E"), row("DREHZAHL", "0x4105", "1/min", "unsigned int")],
    "RES_0x4103_R": [["RESULTNAME", "L/H", "DATENTYP", "MASKE", "NAME", "MUL", "DIV", "ADD", "EINHEIT", "INFO"],
                     ["STAT_GANG_WERT", "-", "unsigned char", "-", "-", "-", "-", "-", "-", "Gang"],
                     ["STAT_TEMPERATUR_OELSUMPF_WERT", "high", "signed int", "-", "-", "1.0", "10.0", "0.0", "°C", "Temp"]],
})
with tempfile.TemporaryDirectory() as t:
    t = pathlib.Path(t)
    (t / "GS8HP_X.PRG").write_bytes(FILE)
    (t / "broken_egs.prg").write_bytes(FILE[:700])
    (t / "motor.prg").write_bytes(b"@EDIABAS OBJECT" + bytes(300))
    found = g.find(t)
    # только чтение (сервис 22), только масло коробки; поле из составного ответа со своим местом
    assert [(f["id"], f["at"], f["kind"], f["mul"], f["div"], f["add"]) for f in found] == [
        (0x4101, 0, "unsigned char", 1, 1, -50), (0x4103, 1, "signed int", 1, 10, 0)], found
    assert found[0]["file"] == "GS8HP_X" and json.loads(json.dumps(found)) == found
assert g.value(found[0], bytes([135])) == 85 and g.value(found[1], b"\3\3\x52") == 85 and g.value(found[1], b"\3\3") is None

# настройка для плагина: только то, что он умеет разобрать (core/gearbox.hpp)
real = {"file": "gs100a", "id": 0xDA12, "name": "STAT_GETRIEBEOELTEMPERATUR_WERT", "info": "", "unit": "Grad C", "at": 0, "kind": "unsigned int", "low": False, "mul": 1.0, "div": 1.0, "add": -48.0}
flag = {**real, "id": 0x4407, "name": "STAT_SIGNAL_GETRIEBEOELTEMPERATUR", "unit": "0/1", "add": 0.0}
assert g.config([flag, real], "169.254.1.2") == "169.254.1.2 6801 da12 0 2 100 -48\n"
assert g.config([{**real, "kind": "unsigned char", "mul": 0.5, "at": 2}], "1.2.3.4") == "1.2.3.4 6801 da12 2 1 50 -48\n"
assert g.config([flag], "1.2.3.4") is None and g.config([{**real, "low": True}], "1.2.3.4") is None and g.config([{**real, "kind": "float"}], "1.2.3.4") is None

asked, KNOWS = [], {}


def gateway(server):
    """Шлюз и коробка: подтверждение, "подождите", ответ; чужие запросы отклоняются."""
    c, _ = server.accept()
    frame = lambda kind, body: c.sendall(struct.pack(">IH", len(body), kind) + body)
    frame(0x12, b"")                                       # проверка связи в неподходящий момент
    while True:
        h = c.recv(6)
        if len(h) < 6:
            return
        n, kind = struct.unpack(">IH", h)
        body = c.recv(n)
        if kind != 1:
            continue
        asked.append(body)
        frame(2, body)
        if body[2:] in KNOWS:
            frame(1, b"\x18\xf4\x62" + body[3:] + KNOWS[body[2:]])
        elif body[2:] == b"\x22\x41\x01":
            frame(1, b"\x18\xf4\x7f\x22\x78")
            frame(1, b"\x18\xf4\x62\x41\x01\x87")
        else:
            frame(1, b"\x18\xf4\x7f\x22\x31")


server = socket.create_server(("127.0.0.1", 0))
threading.Thread(target=gateway, args=(server,), daemon=True).start()
link = g.Gateway("127.0.0.1", server.getsockname()[1])
assert link.read(0x18, 0x4101) == b"\x87" and link.read(0x18, 0x4103) is None
assert asked == [b"\xf4\x18\x22\x41\x01", b"\xf4\x18\x22\x41\x03"]      # чтение и ничего кроме чтения
link.close()

# знакомая коробка: установщик обходится без файлов BMW
def ask_known(**answers):
    KNOWS.clear(); KNOWS.update({bytes.fromhex("22" + k[1:]): bytes.fromhex(v) for k, v in answers.items()})
    threading.Thread(target=gateway, args=(server,), daemon=True).start()
    return g.known("127.0.0.1", server.getsockname()[1])
assert ask_known(_f150="0f14b0", _da12="0060") == ("127.0.0.1 6801 da12 0 2 100 -48\n", "да, сейчас 48°")
for answers in ({"_f150": "0f9999", "_da12": "0060"}, {"_f150": "0f14b0"}, {"_f150": "0f14b0", "_da12": "ffff"}, {}):
    line, why = ask_known(**answers)
    assert line is None and "--" in why
print("gearbox: all passed")
