"""python3 tools/compare.py макет.png кадр.png ...  Кадр NBT против утверждённого макета. Падает при заметной разнице."""
import sys
import numpy as np
from PIL import Image

failed = False
for a, b in zip(sys.argv[1::2], sys.argv[2::2]):
    x, y = (np.asarray(Image.open(p).convert("RGB")).astype(float) for p in (a, b))
    d = np.abs(x - y).max(2)
    # по плиткам 16x16: сглаживание букв даёт немного, а пропавшая или съехавшая надпись много
    t = d.reshape(30, 16, 80, 16).mean((1, 3))
    r, c = np.unravel_index(t.argmax(), t.shape)
    # mean: в макете браузер подмешивает в фон шум на 1-2 единицы, в ресурсах он убран, это даёт около 1.0-1.2
    ok = d.mean() < 1.5 and t.max() < 40
    failed |= not ok
    print(f"{'ok  ' if ok else 'DIFF'} {b}: mean {d.mean():.2f}, worst tile {t.max():.0f} at {c * 16},{r * 16}")
sys.exit(failed)
