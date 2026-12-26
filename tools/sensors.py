"""Чего ещё можно узнать у машины: наддув, температура наддувочного воздуха и выхлопа, давление масла, температура тормозов.

  py -3 tools\\sensors.py find [папка]     без машины: ищет запросы в файлах BMW на этом ПК (папки Ecu)
  py -3 tools\\sensors.py read [--ip ...]  ноутбук на ENET, двигатель заведён: спрашивает и показывает числа вживую

В машину уходит только «прочитать значение» (UDS 0x22) блокам двигателя 0x12 и тормозов 0x29. Перед чтением закрыть E-Sys, INPA и
ISTA. Файлы BMW никуда не копируются. Результат: local/sensors.json и local/sensors.txt.
"""
import argparse
import json
import pathlib
import re
import struct
import time

from gearbox import Gateway, folders, scan, search_gateway, value

FOLDER = pathlib.Path(__file__).resolve().parent.parent / "local"
ECU = {"motor": 0x12, "brakes": 0x29}
NAMES = {"motor": "Двигатель", "brakes": "Тормоза (DSC)"}
FILES = {"motor": r"mevd|mev17|msd8|msv|dme|motor|^n[245]\d", "brakes": r"dsc|dxc|mk60|mk100|brem|ehb"}
# тема: что искать в названии значения и чего в нём быть не должно
TOPICS = {
    "motor": [("наддув", r"LADEDRUCK|SAUGROHRDRUCK|BOOST", r"TEMP|REGLER|TASTV|ADAPT"),
              ("давление воздуха", r"UMGEBUNGSDRUCK|ATMOSPH", r"TEMP"),
              ("воздух после турбины", r"LADELUFTTEMP|ANSAUGLUFTTEMP|TEMP\w*_LADELUFT", r"ADAPT"),
              ("выхлоп", r"ABGASTEMP|KAT\w*TEMP|TEMP\w*_(KAT|ABGAS)", r"ADAPT"),
              ("давление масла", r"OELDRUCK|ÖLDRUCK", r"TEMP|ADAPT")],
    "brakes": [("температура тормозов", r"(BREMS|SCHEIBE)\w*TEMP|TEMP\w*(BREMS|SCHEIBE)", r"FLUESSIG|SCHWELLE"),
               ("давление в тормозах", r"BREMSDRUCK|DRUCK\w*BREMS|HAUPTBREMSZYL", r"TEMP|SCHWELLE")],
}
MOST = 400   # вопросов одному блоку за раз


def topic(block, *texts):
    t = " ".join(texts).upper()
    for name, yes, no in TOPICS[block]:
        if re.search(yes, t) and not re.search(no, t):
            return name
    return None


def find(places, say=lambda *_: None):
    """{блок: [поле]} из всех файлов описаний; одинаковые файлы из разных папок берём один раз."""
    out = {b: [] for b in ECU}
    for block in ECU:
        seen = set()
        for place in places:
            for p in sorted(pathlib.Path(place).iterdir()):
                if p.suffix.lower() != ".prg" or p.stem.lower() in seen or not re.search(FILES[block], p.stem, re.I):
                    continue
                seen.add(p.stem.lower())
                try:
                    out[block] += scan(p, lambda *texts: topic(block, *texts))
                except (struct.error, ValueError, IndexError, OSError):
                    continue   # битый или чужой файл
        say("%s: файлов %d, найдено значений %d" % (NAMES[block], len(seen), len(out[block])))
    return out


def choose(link, ecu, fields):
    """(файл, поля, доля ответов): номера в разных файлах значат разное, верен тот файл, на чьи вопросы блок отвечает."""
    answers = {did: link.read(ecu, did) for did in list(dict.fromkeys(f["id"] for f in fields))[:MOST]}
    best = (None, [], 0)
    for file in dict.fromkeys(f["file"] for f in fields):
        mine = [f for f in fields if f["file"] == file and f["id"] in answers]
        good = [f for f in mine if answers[f["id"]] is not None and value(f, answers[f["id"]]) is not None]
        share = len(good) / len(mine) if mine else 0
        if good and (share, len(good)) > (best[2], len(best[1])):
            best = (file, good, share)
    return best


def main_ones(block, good):
    """Что показывать вживую: до двух значений на каждую тему, напряжения датчиков в последнюю очередь."""
    out = []
    for name, *_ in TOPICS[block]:
        mine = [f for f in good if topic(block, f["name"], f["info"]) == name]
        out += sorted(mine, key=lambda f: "SPANNUNG" in f["name"] or "REGELUNG" in f["name"])[:2]
    return out


def formula(f, body):
    return "байты %s, %s %s x%g /%g %+g = %g %s" % (body.hex(), f["kind"], "low" if f["low"] else "high", f["mul"], f["div"], f["add"], value(f, body), f["unit"])


def show(good, bodies):
    return "  ".join("%s %g %s" % (f["name"], value(f, bodies[f["id"]] or b"") or 0, f["unit"]) if value(f, bodies[f["id"]] or b"") is not None else f["name"] + " --" for f in good)


def read(ip):
    source = FOLDER / "sensors.json"
    if not source.is_file():
        raise SystemExit("Сначала без машины:  py -3 tools\\sensors.py find")
    found, chosen = json.loads(source.read_text(encoding="utf-8")), {}
    ip = ip or search_gateway()
    print("Спрашиваю блоки, это до минуты...", flush=True)
    with open(FOLDER / "sensors.txt", "a", encoding="utf-8") as log:
        def say(text):
            print(text, flush=True)
            log.write(text + "\n")
            log.flush()
        say(time.strftime("=== %Y-%m-%d %H:%M"))
        link = None
        for block, ecu in ECU.items():
            try:
                link = Gateway(ip)      # после молчания блока старая связь может нести чужие ответы: берём новую
                kind = link.read(ecu, 0xF150)
                file, good, share = choose(link, ecu, found[block])
            except OSError as error:
                say("%s: не ответил (%s)" % (NAMES[block], error))
                continue
            say("%s: тип %s, вопросов в файлах %d, подошёл файл %s, ответов %d%%" % (NAMES[block], kind.hex() if kind else "?", len({f["id"] for f in found[block]}), file or "ни один", share * 100))
            for f in good:
                say("   %04X +%d  %-22s %-40s %s" % (f["id"], f["at"], topic(block, f["name"], f["info"]) or "", f["name"], formula(f, link.read(ecu, f["id"]) or b"\0" * 8)))
            if good:
                chosen[block] = main_ones(block, good)
        if not chosen:
            raise SystemExit("Ничего не ответило. Двигатель заведён? E-Sys, INPA и ISTA закрыты?")
        print("Числа раз в секунду, остановка Ctrl+C. Слегка нажмите на газ на месте: наддув должен измениться.")
        link = Gateway(ip)
        try:
            while True:
                for block, good in chosen.items():
                    say(time.strftime("%H:%M:%S  ") + show(good, {d: link.read(ECU[block], d) for d in dict.fromkeys(f["id"] for f in good)}))
                time.sleep(1)
        except OSError as error:
            raise SystemExit("Связь прервалась: %s" % error)
        except KeyboardInterrupt:
            print("Записано в", FOLDER / "sensors.txt")


def main():
    p = argparse.ArgumentParser(description="Наддув, выхлоп, тормоза: только чтение")
    p.add_argument("command", choices=["find", "read"])
    p.add_argument("folder", nargs="?", help="папка Ecu")
    p.add_argument("--ip")
    a = p.parse_args()
    if a.command == "read":
        return read(a.ip)
    places = [pathlib.Path(a.folder)] if a.folder else list(dict.fromkeys(folders()))
    if not places:
        raise SystemExit("Папка с файлами .prg не нашлась, укажите её:  py -3 tools\\sensors.py find C:\\EDIABAS\\Ecu")
    print("Смотрю", ", ".join(map(str, places)), flush=True)
    found = find(places, print)
    FOLDER.mkdir(exist_ok=True)
    (FOLDER / "sensors.json").write_text(json.dumps(found, ensure_ascii=False, indent=1), encoding="utf-8")
    for block, fields in found.items():
        for name, *_ in TOPICS[block]:
            mine = [f for f in fields if topic(block, f["name"], f["info"]) == name]
            print("  %-24s %s" % (name, "нет" if not mine else "в файлах: " + ", ".join(list(dict.fromkeys(f["file"] for f in mine))[:8])))
    print("Записано в", FOLDER / "sensors.json")


if __name__ == "__main__":
    main()
