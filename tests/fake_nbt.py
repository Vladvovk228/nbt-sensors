"""Поддельный NBT: SSH-сервер, команды выполняет оболочка в указанной папке через chroot или с путями внутри неё.
python3 tests/fake_nbt.py <порт> <пароль> <папка-корень>   (нужны права root и busybox-static)"""
import socket
import subprocess
import sys
import threading

import paramiko


class Door(paramiko.ServerInterface):
    def __init__(self, password):
        self.password, self.command, self.ready = password, None, threading.Event()

    def get_allowed_auths(self, _):
        return "password"

    def check_auth_password(self, user, password):
        return paramiko.AUTH_SUCCESSFUL if (user, password) == ("root", self.password) else paramiko.AUTH_FAILED

    def check_channel_request(self, *_):
        return paramiko.OPEN_SUCCEEDED

    def check_channel_exec_request(self, _, command):
        self.command = command.decode()
        self.ready.set()
        return True


def serve(client, key, password, shell):
    t = paramiko.Transport(client)
    t.add_server_key(key)
    door = Door(password)
    try:
        t.start_server(server=door)
        channel = t.accept(20)
        if not channel or not door.ready.wait(5):
            return
        p = subprocess.Popen([*shell, "-c", door.command], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, bufsize=0)

        def inward():
            while data := channel.recv(32768):
                p.stdin.write(data)
            p.stdin.close()
        threading.Thread(target=inward, daemon=True).start()
        while data := p.stdout.read(32768):
            channel.sendall(data)
        channel.send_exit_status(p.wait())
        channel.close()
    except (paramiko.SSHException, OSError, EOFError):
        pass
    finally:
        t.close()


def start(password, shell, port=0):
    """Порт работающего сервера."""
    key, door = paramiko.RSAKey.generate(2048), socket.create_server(("127.0.0.1", port))

    def loop():
        while True:
            threading.Thread(target=serve, args=(door.accept()[0], key, password, shell), daemon=True).start()
    threading.Thread(target=loop, daemon=True).start()
    return door.getsockname()[1]


if __name__ == "__main__":
    start(sys.argv[2], ["chroot", sys.argv[3], "/bin/sh"], int(sys.argv[1]))
    print("ready", flush=True)
    threading.Event().wait()
