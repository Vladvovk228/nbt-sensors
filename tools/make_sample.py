"""Искусственная поездка для отладки без машины: холодный пуск, прогрев, два разгона. НЕ запись из машины.
Все числа придуманы, давление и температура шин тоже."""
import json

last = {}


def put(name, value):
    text = json.dumps(value, separators=(",", ":"))
    if last.get(name) != text or name == "driving.speedActual":
        print(name, text)
    last[name] = text


def speed_at(t):
    """Кривая скорости, км/ч."""
    if t < 40: return 0
    if t < 60: return (t - 40) * 2.5
    if t < 640: return 50 + 12 * (((t - 60) // 45) % 3 - 1) * min(1, (t - 60) % 45 / 6)
    if t < 655: return max(0, 50 - (t - 640) * 5)
    if t < 660: return 0
    if t < 667: return 100 * ((t - 660) / 5.7) ** 0.82
    if t < 675: return 118.3 - (t - 667) * 4
    if t < 700: return 70
    if t < 702: return 70 + (t - 700) * 15
    if t < 718: return 100 + 110 * ((t - 702) / 16) ** 0.88
    return max(90, 210 - (t - 718) * 4)


t = 0.0
while t < 900:
    v = round(speed_at(t), 1)
    print(f"@ {t:g}")
    oil = 8 + 97 * (1 - 2.718 ** (-t / 330)) + (max(0, 14 - abs(t - 715) / 9) if t > 600 else 0)
    coolant = min(96, 8 + t * 0.42) + (max(0, 9 - abs(t - 700) / 9) if t > 600 else 0)
    tyre = min(14, t / 45)
    put("sensors.fuel", {"fuel": {"range": 540, "reserve": 0, "tanklevel": 48}})
    put("sensors.temperatureExterior", {"temperatureExterior": 6.5})
    put("sensors.temperatureInterior", {"temperatureInterior": round(2 * (22 - 15 * 2.718 ** (-t / 200))) / 2})
    put("engine.temperature", {"temperature": {"engine": round(coolant), "oil": round(oil)}})
    put("sensors.battery", {"battery": 255 if t < 10 else 87})
    put("driving.gear", {"gear": 3 if t < 38 else 5})
    put("nbts.atf", {"atf": round(8 + 74 * (1 - 2.718 ** (-t / 420)))})
    put("nbts.tyres", {k: round(b + tyre * 0.012, 1) if len(k) == 2 else round(8 + tyre + d)
                       for k, b, d in (("fl", 2.2, 0), ("flt", 0, 1), ("fr", 2.2, 0), ("frt", 0, 0),
                                       ("rl", 2.4, 0), ("rlt", 0, 2), ("rr", 2.1, 0), ("rrt", 0, 3))})
    put("driving.speedActual", {"speedActual": v})
    t = round(t + (0.2 if 654 <= t < 730 else 1.0), 1)
