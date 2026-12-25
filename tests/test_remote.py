"""Связь установщика с окном: настоящий SSH с паролем. Нужен paramiko; без него проверка пропускается. python3 tests/test_remote.py"""
import os
import pathlib
import shutil
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "tools"))
try:
    import paramiko
except ImportError:
    raise SystemExit("remote: skipped, no paramiko")
import car
import fake_nbt
import installer as ins
import remote

SECRET = "пароль-7"
port = fake_nbt.start(SECRET, [shutil.which("mksh") or "sh"])


def refused(*how):
    try:
        remote.connect(*how)
    except SystemExit as error:
        assert SECRET not in str(error)
        return str(error)
    raise AssertionError("пустил")


assert "пароль" in refused("127.0.0.1", port, "wrong")
assert "не отвечает" in refused("127.0.0.1", 1, SECRET)
with tempfile.TemporaryDirectory() as t:
    k = remote.connect("127.0.0.1", port, SECRET)
    k.root = t
    data = os.urandom(200000)
    k.send(t + "/x", data)
    assert k.run("cat %s/x" % t) == data and k.run("echo one") == b"one\n"
    pathlib.Path(t, "fs/ram3").mkdir(parents=True)
    p = ins.package(None, None, None)
    assert ins.install(k, p, say=lambda *_: None, pause=0) == "a"
    assert pathlib.Path(t + car.RW + "/NbtSensorsRT/slot-a/assets.bin").read_bytes() == p["slot"]["assets.bin"][0]
    assert ins.uninstall(k, say=lambda *_: None, pause=0) == []
    k.p.kill()                                    # выдернули кабель: понятная ошибка, а не вечное ожидание
    try:
        k.run("echo x")
        raise SystemExit("обрыв не замечен")
    except ValueError:
        pass
print("remote: all passed")
