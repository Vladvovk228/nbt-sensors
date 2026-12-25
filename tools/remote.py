"""Связь с NBT для окна установщика: SSH с паролем, который вводит владелец. Пароль нигде не сохраняется и в журнал не попадает."""
import logging

import paramiko

import car

logging.getLogger("paramiko").addHandler(logging.NullHandler())
logging.getLogger("paramiko").propagate = False
SILENCE = 180   # секунд без единого байта: связь считаем оборванной


class Remote:
    """Ведёт себя как процесс ssh в car.Car: stdin, stdout, kill, wait."""

    def __init__(self, client, command):
        self.client = client
        self.channel = client.get_transport().open_session(timeout=20)
        self.channel.settimeout(SILENCE)
        self.channel.exec_command(command)
        self.stdin = self.stdout = self

    def write(self, data):
        self.channel.sendall(data)

    def flush(self):
        pass

    def read1(self, size):
        try:
            return self.channel.recv(size)
        except OSError:
            return b""      # car.Car скажет "связь прервалась"

    def kill(self):
        self.client.close()

    close = kill

    def wait(self, *_):
        self.client.close()


def connect(ip, port, password, shell=car.LOOP):
    client = paramiko.SSHClient()
    client.set_missing_host_key_policy(paramiko.AutoAddPolicy())   # кабель прямо в машину, ключ не запоминаем
    try:
        client.connect(ip, port, "root", password, look_for_keys=False, allow_agent=False, timeout=8, banner_timeout=20, auth_timeout=20)
        return car.Car(Remote(client, shell))
    except paramiko.AuthenticationException:
        client.close()
        raise SystemExit("NBT не принял пароль. Проверьте пароль и раскладку клавиатуры.") from None
    except (OSError, EOFError, paramiko.SSHException) as error:
        client.close()
        raise SystemExit("NBT по адресу %s, порт %s, не отвечает (%s).\nПроверьте кабель ENET, зажигание, порт (22 или 31) и открыт ли SSH." % (ip, port, error or type(error).__name__)) from None
