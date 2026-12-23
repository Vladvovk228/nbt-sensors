"""Искусственная поездка для отладки без машины: прогрев, разгон, торможение. Не запись из машины."""
import json

speed, coolant, oil, count = 0.0, 20.0, 18.0, 65000
for s in range(120):
    accel = 0 if s < 20 else 9 if s < 32 else 0 if s < 80 else -14 if speed > 0 else 0
    speed = max(0.0, speed + accel)
    coolant = min(95, coolant + 0.9)
    oil = min(128, oil + 1.0)
    count = (count + (300 if speed == 0 else 6000 if accel > 0 else 0 if accel < 0 else 2200)) % 65536
    print(f"@ {s}")
    for name, value in (
        ("sensors.fuel", {"fuel": {"range": 610, "reserve": 0, "tanklevel": 48}}),
        ("sensors.temperatureExterior", {"temperatureExterior": 3.5}),
        ("engine.temperature", {"temperature": {"engine": round(coolant), "oil": round(oil)}}),
        ("engine.consumption", {"consumption": count}),
        ("driving.speedActual", {"speedActual": speed}),
        ("sensors.battery", {"battery": 255 if s < 10 else 87}),
    ):
        print(name, json.dumps(value, separators=(",", ":")))
