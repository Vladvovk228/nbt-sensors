"""Тексты и картинки страницы для iDrive: python resources.py папка"""
import pathlib
import struct
import sys
import xml.etree.ElementTree as ET
import zipfile

here, out = pathlib.Path(__file__).resolve().parent, pathlib.Path(sys.argv[1])
TEXTS = {3: ("Датчики", "Sensors"), 11: ("Машина", "Car"), 12: ("Температуры", "Temperatures"), 13: ("Разгон", "Sprint"), 14: ("Сетка", "Grid")}
LANGUAGES = ["de", "en-UK", "en-US", "es-US", "es-ES", "fr-FR", "fr-CA", "it", "pt", "ru"]

ET.parse(here / "NbtSensors.manifest")
page = ET.parse(here / "NbtSensors.xml")
ids = [e.get("id") for e in page.iter() if e.get("id") and e.tag != "property"]
assert len(ids) == len(set(ids)), "номера в XML повторяются"   # одинаковые номера ломают страницу
used = {int(e.get("textId")) for e in page.iter("textIdModel")}
assert used == set(TEXTS), (used, set(TEXTS))
with zipfile.ZipFile(out / "NbtSensors_Texts.zip", "w", zipfile.ZIP_DEFLATED) as z:
    for lang in LANGUAGES:
        z.writestr(lang + ".txt", f"100000={lang}\n" + "".join(f"{k}={v[lang != 'ru']}\n" for k, v in sorted(TEXTS.items())))
# значки по номерам из XML достаём из общих ресурсов (вид 4 в core/pack.hpp)
pack = (here.parent / "build" / "assets.bin").read_bytes()
blobs = {}
for i in range(struct.unpack_from("<I", pack, 4)[0]):
    name, kind, _, _, at, size = struct.unpack_from("<16s5I", pack, 8 + i * 36)
    if kind == 4:
        blobs[name.rstrip(b"\0").decode()] = pack[at:at + size]
with zipfile.ZipFile(out / "NbtSensors_Images.zip", "w") as z:
    for e in page.iter("imageIdModel"):
        z.writestr(e.get("imageId") + ".png", blobs["icon%d" % (int(e.get("imageId")) - 31)])
