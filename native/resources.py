"""Тексты и картинки страницы для iDrive: python resources.py папка"""
import pathlib
import sys
import xml.etree.ElementTree as ET
import zipfile

here, out = pathlib.Path(__file__).resolve().parent, pathlib.Path(sys.argv[1])
TEXTS = {3: ("Датчики", "Sensors"), 11: ("Машина", "Car"), 12: ("Температуры", "Temperatures"), 13: ("Разгон", "Sprint")}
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
with zipfile.ZipFile(out / "NbtSensors_Images.zip", "w"):   # пустой, но iDrive его ждёт
    pass
