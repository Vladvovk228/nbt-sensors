"""Температура масла коробки: где она и сколько сейчас.

  py -3 tools\\gearbox.py find [папка]     без машины: ищет запрос в файлах BMW на этом ПК (INPA, Tool32, ISTA: папка Ecu)
  py -3 tools\\gearbox.py read [--ip ...]  ноутбук на ENET: спрашивает коробку, раз в две секунды

В машину уходит только «прочитать значение» (UDS 0x22) блоку коробки 0x18, найденные номера и ничего больше. Перед чтением
закрыть E-Sys, INPA и ISTA. Файлы BMW никуда не копируются, результат лежит в local/gearbox.json.
"""
import argparse
import json
import pathlib
import re
import socket
import struct
import time

RESULT = pathlib.Path(__file__).resolve().parent.parent / "local" / "gearbox.json"
EGS, TESTER, PORT = 0x18, 0xF4, 6801
SIZES = {"unsigned char": "B", "signed char": "b", "char": "b", "unsigned int": "H", "signed int": "h", "int": "h",
         "unsigned long": "I", "signed long": "i", "long": "i", "float": "f"}


def tables(data):
    """{имя: [{колонка: значение}]} из файла .prg; содержимое под XOR 0xF7."""
    at = struct.unpack_from("<i", data, 0x84)[0]
    if not data.startswith(b"@EDIABAS OBJECT") or at < 0:
        return {}
    plain = data.translate(bytes(b ^ 0xF7 for b in range(256)))
    out = {}
    for i in range(struct.unpack_from("<I", plain, at)[0]):
        name, start, _, columns, rows = struct.unpack_from("<64s4I", plain, at + 4 + i * 0x50)
        cells = plain[start:].split(b"\0", columns * (rows + 1))[:columns * (rows + 1)] if columns * rows < 200000 else []
        cells = [c.decode("latin1") for c in cells]
        head = [c.upper() for c in cells[:columns]]
        out[name.rstrip(b"\0").decode("latin1").upper()] = [dict(zip(head, cells[k:k + columns])) for k in range(columns, len(cells), columns)]
    return out


def oil(*texts):
    t = " ".join(texts).upper()
    return "TEMP" in t and re.search(r"GETRIEBE|OEL|ÖL|SUMPF|ATF|WANDLER", t) and not re.search(r"KUEHL|MOTOR|AUSSEN|UMGEBUNG|ENDSTUFE|SCHWELLE|ZAEHLER", t)


def field(file, did, r, at):
    number = lambda k, default: float(r.get(k, "").replace(",", ".")) if re.fullmatch(r"-?\d+([.,]\d+)?", r.get(k, "")) else default
    return {"file": file, "id": did, "name": r.get("RESULTNAME", ""), "info": r.get("INFO", ""), "unit": r.get("EINHEIT", ""), "at": at,
            "kind": r.get("DATENTYP", "").lower(), "low": r.get("L/H", "").lower() == "low", "mul": number("MUL", 1.0), "div": number("DIV", 1.0) or 1.0, "add": number("ADD", 0.0)}


def scan(path, want=oil):
    t = tables(path.read_bytes())
    for r in t.get("SG_FUNKTIONEN", []):
        if not re.fullmatch(r"0x[0-9A-Fa-f]{1,4}", r.get("ID", "")) or "22" not in r.get("SERVICE", "22"):
            continue
        did, inner = int(r["ID"], 16), t.get(r.get("RES_TABELLE", "-").upper())
        if inner is None:
            if want(r.get("ARG", ""), r.get("RESULTNAME", "")) and r.get("DATENTYP", "").lower() in SIZES:
                yield field(path.stem, did, r, 0)
            continue
        at = 0
        for f in inner:
            kind = f.get("DATENTYP", "").lower()
            if kind not in SIZES:
                break   # дальше места полей неизвестны
            if want(f.get("RESULTNAME", "")):
                yield field(path.stem, did, f, at)
            at += struct.calcsize(SIZES[kind])


def find(folder):
    files = sorted(p for p in pathlib.Path(folder).iterdir() if p.suffix.lower() == ".prg")
    likely = [p for p in files if re.search(r"egs|8hp|^gs|ga8|getriebe", p.stem, re.I)]
    for group in (likely, files):
        out = []
        for p in group:
            try:
                out += scan(p)
            except (struct.error, ValueError, IndexError, OSError):
                continue   # битый или чужой файл
        if out:
            return out
    return []


def folders():
    for drive in "CDEFGH":
        root = pathlib.Path(drive + ":/")
        try:
            if root.is_dir():
                for mask in ("EDIABAS/Ecu", "*/EDIABAS/Ecu", "*/Ecu", "*/*/Ecu", "*/*/*/Ecu"):
                    yield from (p for p in root.glob(mask) if p.is_dir())
        except OSError:
            continue


def value(f, body):
    code = SIZES[f["kind"]]
    if f["at"] + struct.calcsize(code) > len(body):
        return None
    return round(struct.unpack_from(("<" if f["low"] else ">") + code, body, f["at"])[0] * f["mul"] / f["div"] + f["add"], 1)


def config(good, ip):
    """Строка gearbox.cfg для плагина или None. Берём первое поле в градусах, которое он сумеет разобрать."""
    for f in good:
        size, hundredths = struct.calcsize(SIZES[f["kind"]]), f["mul"] / f["div"] * 100
        if re.search(r"C$", f["unit"]) and size <= 2 and not (f["low"] and size > 1) and hundredths == int(hundredths) > 0 and f["add"] == int(f["add"]):
            return "%s %d %x %d %d %d %d\n" % (ip, PORT, f["id"], f["at"], size, hundredths, f["add"])
    return None


# Коробки, для которых формула проверена на машине: тип (ответ на F150) и номер, место, байты, множитель * 100, сдвиг
KNOWN = {"0f14b0": (0xDA12, 0, 2, 100, -48)}


def known(ip=None, port=PORT):
    """(строка gearbox.cfg, пояснение) для уже известной коробки. Два запроса «прочитать»."""
    ip = ip or search_gateway()
    link = Gateway(ip, port)
    try:
        kind = (link.read(EGS, 0xF150) or b"").hex()
        if kind not in KNOWN:
            return None, "будет -- (коробка типа %s ещё не изучена)" % (kind or "?")
        did, at, size, hundredths, add = KNOWN[kind]
        body = link.read(EGS, did) or b""
        if len(body) < at + size:
            return None, "будет -- (коробка не ответила на вопрос о температуре)"
        c = int.from_bytes(body[at:at + size], "big") * hundredths / 100 + add
        if not -50 <= c <= 200:
            return None, "будет -- (коробка ответила %g градусов)" % c
        return "%s %d %x %d %d %d %d\n" % (ip, PORT, did, at, size, hundredths, add), "да, сейчас %g°" % c
    finally:
        link.close()


class Gateway:
    """Шлюз машины, порт 6801. Умеет одно: прочитать значение."""

    def __init__(self, ip, port=PORT):
        self.s = socket.create_connection((ip, port), 3)
        self.s.settimeout(2)

    def take(self, n):
        out = b""
        while len(out) < n:
            part = self.s.recv(n - len(out))
            if not part:
                raise OSError("шлюз закрыл связь")
            out += part
        return out

    def read(self, ecu, did):
        """Байты значения или None: блок такого не знает."""
        self.s.sendall(struct.pack(">IHBBBH", 5, 1, TESTER, ecu, 0x22, did))
        until = time.monotonic() + 5
        while time.monotonic() < until:
            size, kind = struct.unpack(">IH", self.take(6))
            if size > 5000:
                raise OSError("непонятный ответ шлюза")
            body = self.take(size)
            if kind == 0x12:
                self.s.sendall(struct.pack(">IHB", 1, 0x13, TESTER))
            elif 0x40 <= kind < 0x50 or kind == 0xFF:
                raise OSError("шлюз отказал, код %x" % kind)
            elif kind == 1 and body[:1] == bytes([ecu]):
                answer = body[2:]
                if answer[:3] == b"\x62" + struct.pack(">H", did):
                    return answer[3:]
                if answer[:2] == b"\x7f\x22" and answer[2:3] != b"\x78":   # 78: подождите
                    return None
        raise OSError("коробка не ответила")

    def close(self):
        self.s.close()


def search_gateway():
    """Адрес шлюза на кабеле ENET. Он отвечает своими данными (там VIN): их не читаем и не показываем."""
    own = {i[4][0] for i in socket.getaddrinfo(socket.gethostname(), None, socket.AF_INET)}
    for address in sorted(a for a in own if a.startswith("169.254.")):
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
            s.settimeout(1.5)
            s.bind((address, 0))
            s.sendto(b"\0\0\0\0\0\x11", ("169.254.255.255", 6811))
            try:
                return s.recvfrom(2000)[1][0]
            except OSError:
                continue
    raise SystemExit("Шлюз машины не нашёлся: проверьте кабель ENET и зажигание или укажите --ip")


def main():
    p = argparse.ArgumentParser(description="Температура масла коробки")
    p.add_argument("command", choices=["find", "read"])
    p.add_argument("folder", nargs="?", help="папка Ecu")
    p.add_argument("--ip")
    a = p.parse_args()
    if a.command == "find":
        places = [pathlib.Path(a.folder)] if a.folder else list(dict.fromkeys(folders()))
        found = []
        for place in places:
            print("Смотрю", place, flush=True)
            found += [f for f in find(place) if f not in found]
        if not found:
            raise SystemExit("Не нашлось. Укажите папку с файлами .prg:  py -3 tools\\gearbox.py find C:\\EDIABAS\\Ecu")
        RESULT.parent.mkdir(exist_ok=True)
        RESULT.write_text(json.dumps(found, ensure_ascii=False, indent=1), encoding="utf-8")
        for f in found[:80]:
            print("  %-14s %04X +%d  %-44s x%g /%g %+g %s" % (f["file"], f["id"], f["at"], f["name"], f["mul"], f["div"], f["add"], f["unit"]))
        print("Записано в", RESULT)
        return
    if not RESULT.is_file():
        raise SystemExit("Сначала без машины:  py -3 tools\\gearbox.py find")
    found = json.loads(RESULT.read_text(encoding="utf-8"))
    ip = a.ip or search_gateway()
    try:
        link = Gateway(ip)
        kind = link.read(EGS, 0xF150)
        print("Коробка отвечает, тип", kind.hex() if kind else "не назвала")
        good = []
        for did in list(dict.fromkeys(f["id"] for f in found))[:60]:
            body = link.read(EGS, did)
            if body is None:
                continue
            for f in found:
                if f["id"] == did and value(f, body) is not None and (did, f["name"]) not in [(x["id"], x["name"]) for x in good]:
                    good.append(f)
                    print("  %04X %-44s %6.1f %s   байты %s" % (did, f["name"], value(f, body), f["unit"], body.hex()))
        if not good:
            raise SystemExit("Коробка не знает ни одного из найденных запросов")
        line = config(good, ip)
        if line:
            RESULT.with_name("gearbox.cfg").write_text(line)
            print("Настройка для плагина записана в", RESULT.with_name("gearbox.cfg"))
        print("Дальше раз в две секунды, остановка Ctrl+C")
        while True:
            bodies = {d: link.read(EGS, d) for d in dict.fromkeys(f["id"] for f in good)}
            print(time.strftime("%H:%M:%S  ") + "  ".join("%s=%s" % (f["name"], value(f, bodies[f["id"]] or b"")) for f in good[:6]), flush=True)
            time.sleep(2)
    except OSError as error:
        raise SystemExit(f"Не получилось: {error}. Закройте E-Sys, INPA, ISTA и повторите")
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
