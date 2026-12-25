"""Установщик с окном. Собирается в один файл для Windows: tools/build_exe.sh. Делает то же, что команды tools/car.py."""
import os
import pathlib
import queue
import sys
import threading
import tkinter as tk
from tkinter import messagebox, ttk

import car
import installer
import remote

BUTTONS = [("Проверить", "check"), ("Установить / обновить", "install"), ("Состояние", "status"), ("Выключить", "off"), ("Включить", "on"), ("Удалить", "uninstall")]
QUESTION = {"install": ("Установить плагин в машину?", "Машина стоит, зажигание включено, аккумулятор заряжен?\n\nБудут записаны только две папки плагина. Прошивка, кодировки и CarPlay не меняются.\n\nКабель не отключайте до слова «Готово».", "установить"),
            "uninstall": ("Удалить плагин из машины?", "Будут удалены обе версии, настройки и рекорды разгона.", "удалить")}


WAIT = object()   # рабочий только ждёт перезапуска: кнопки снова доступны


class Output:
    """Вместо консоли: всё, что печатает установщик, попадает в окно."""

    def __init__(self, lines):
        self.lines = lines

    def write(self, text):
        self.lines.put(text)

    def flush(self):
        pass


class Window:
    def __init__(self, root):
        self.root, self.jobs, self.busy, self.next = root, queue.Queue(), None, None
        root.title("Датчики для BMW NBT")
        root.minsize(860, 560)
        root.protocol("WM_DELETE_WINDOW", self.leave)
        box = ttk.Frame(root, padding=16)
        box.pack(fill="both", expand=True)
        ttk.Label(box, text="Датчики для BMW NBT", font=("Segoe UI", 16)).pack(anchor="w")
        ttk.Label(box, text="Машина стоит, зажигание включено, ноутбук подключён кабелем ENET. SSH в NBT уже открыт. «Проверить» и «Состояние» только читают.").pack(anchor="w", pady=(2, 12))
        row = ttk.Frame(box)
        row.pack(fill="x")
        self.ip, self.port, self.password = tk.StringVar(value="169.254.199.99"), tk.StringVar(value="22"), tk.StringVar()
        for name, variable, width, show in (("Адрес", self.ip, 16, ""), ("Порт", self.port, 6, ""), ("Пароль", self.password, 22, "•")):
            ttk.Label(row, text=name).pack(side="left", padx=(0, 6))
            field = ttk.Entry(row, textvariable=variable, width=width, show=show)
            field.pack(side="left", padx=(0, 16))
        field.focus_set()
        row = ttk.Frame(box)
        row.pack(fill="x", pady=12)
        self.buttons = []
        for text, what in BUTTONS:
            b = ttk.Button(row, text=text, command=lambda what=what: self.start(what))
            b.pack(side="left", padx=(0, 6), ipadx=4, ipady=3)
            self.buttons.append(b)
        ttk.Button(row, text="Журналы", command=self.folder).pack(side="right", ipady=3)
        self.bar = ttk.Progressbar(box, mode="indeterminate")
        self.bar.pack(fill="x", pady=(0, 8))
        frame = ttk.Frame(box)
        frame.pack(fill="both", expand=True)
        self.text = tk.Text(frame, wrap="word", font=("Consolas", 10), bg="#101214", fg="#E8E6E1", relief="flat", padx=12, pady=10, state="disabled")
        scroll = ttk.Scrollbar(frame, command=self.text.yview)
        self.text.configure(yscrollcommand=scroll.set)
        scroll.pack(side="right", fill="y")
        self.text.pack(side="left", fill="both", expand=True)
        for tag, colour in (("good", "#8FDC9A"), ("bad", "#FF7A68")):
            self.text.tag_configure(tag, foreground=colour)
        self.rest = ""
        self.tick()

    def show(self, line):
        tag = "good" if line.startswith(("  да", "Готово", "Всё подходит", "Удалено")) else "bad" if line.startswith(("  НЕТ", "Не получилось", "NBT ", "Плагин к этой", "Есть расхождения", "Ошибка")) else ""
        self.text.configure(state="normal")
        self.text.insert("end", line + "\n", tag)
        self.text.configure(state="disabled")
        self.text.see("end")

    def tick(self):
        """Главный поток: печатает строки и задаёт вопросы рабочего."""
        while not self.jobs.empty():
            job = self.jobs.get()
            if isinstance(job, str):
                *lines, self.rest = (self.rest + job).split("\n")
                for line in lines:
                    self.show(line)
            elif job is WAIT:
                self.busy = "wait"
                self.enable()
            elif job is None:
                self.busy = None
                self.bar.stop()
                self.enable()
                if self.next:
                    what, self.next = self.next, None
                    self.start(what)
            else:
                title, body, word, done = job
                done.answer = word if messagebox.askyesno(title, body, icon="warning", default="no") else ""
                done.set()
        self.root.after(80, self.tick)

    def enable(self):
        for b in self.buttons:
            b.state(["!disabled"])

    def ask(self, _):
        done = threading.Event()
        self.jobs.put((*QUESTION[self.busy], done))
        done.wait()
        return done.answer

    def start(self, what):
        if self.busy == "wait":
            self.next = what          # начнём, как только рабочий перестанет ждать
            installer.cancel.set()
            return
        if self.busy:
            return
        if not self.password.get():
            messagebox.showinfo("Пароль", "Введите пароль root для NBT. Он нигде не сохраняется.")
            return
        if not self.port.get().strip().isdigit():
            messagebox.showinfo("Порт", "Порт это число: 22 или 31.")
            return
        self.busy = what
        installer.cancel.clear()
        for b in self.buttons:
            b.state(["disabled"])
        self.bar.start(12)
        self.show("\n— %s —" % dict((w, t) for t, w in BUTTONS)[what])
        threading.Thread(target=self.work, args=(what, self.ip.get().strip(), int(self.port.get()), self.password.get()), daemon=True).start()

    def work(self, what, ip, port, password):
        installer.ask = self.ask
        installer.connect = lambda ip, port, shell: remote.connect(ip, port, password, shell)
        try:
            print("Подключаюсь к %s..." % ip)
            done = installer.command("install" if what == "check" else what, ip, port, what == "check")
            if what == "install" and done:
                self.jobs.put("Перезапустите NBT, я дождусь и проверю сам. Кабель не отключайте. Любая кнопка прекращает ожидание.\n")
                self.jobs.put(WAIT)
                if installer.wait_restart(lambda: remote.connect(ip, port, password)):
                    installer.command("status", ip, port, False)
                elif not installer.cancel.is_set():
                    print("Не дождался. Когда NBT перезапустится, нажмите «Состояние».")
        except SystemExit as error:
            print(error)
        except Exception as error:      # окно должно остаться живым, а причина видна
            print("Ошибка программы: %s: %s" % (type(error).__name__, error))
        self.jobs.put(None)

    def folder(self):
        car.FOLDER.mkdir(parents=True, exist_ok=True)
        if hasattr(os, "startfile"):
            os.startfile(car.FOLDER)

    def leave(self):
        if self.busy and installer.unfinished and not messagebox.askyesno("Идёт работа с машиной", "Прервать?\n\n" + installer.unfinished, icon="warning", default="no"):
            return
        self.root.destroy()


def selftest(target):
    """Всё ли попало в собранный файл: ресурсы, шрифты, SSH, окно."""
    font = pathlib.Path(car.ROOT, "design/fonts/OpenSans-NBT.ttf").read_bytes()
    p = installer.package(None, font, None)
    assert p["slot"]["assets.bin"][0][:4] == b"NBTS" and len(p["slot"]) == 6 and all(car.needs().values()) and car.font_problem(font) is None
    root = tk.Tk()
    Window(root)
    root.update()
    root.destroy()
    pathlib.Path(target).write_text("ok " + p["version"])


def main():
    if sys.argv[1:2] == ["--selftest"]:
        return selftest(sys.argv[2])
    if sys.platform == "win32":
        import ctypes
        try:
            ctypes.windll.shcore.SetProcessDpiAwareness(1)      # чёткий текст на экранах с увеличением
        except (AttributeError, OSError):
            pass
    root = tk.Tk()
    w = Window(root)
    sys.stdout = sys.stderr = Output(w.jobs)
    installer.STATUS = "кнопка «Состояние»"
    root.mainloop()


if __name__ == "__main__":
    main()
