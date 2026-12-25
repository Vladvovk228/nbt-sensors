/* Загрузчик со всеми авариями, на ПК: настоящие файлы и настоящий dlopen, только пути свои. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#define RT ROOT "/rt/"
#define LINK ROOT "/slot"
#define INFO ROOT "/info"
#define STARTS ROOT "/starts"
#define USB0 ROOT "/usb0/"
#define USB1 ROOT "/usb1/"
__attribute__((unused)) static int pathmgr_symlink(const char *to, const char *link) { return symlink(to, link); }
__attribute__((unused)) static int pathmgr_unlink(const char *link) { return unlink(link); }
/* Диск NBT закрепляет записи раз в 10 секунд или по fsync. disk: то, что останется, если блок сбросится прямо сейчас */
static int broken_sync, synced;
static int test_fsync(int f)
{
    (void)f;
    if (broken_sync) return -1;
    ++synced;
    return system("rm -rf " ROOT "/disk && cp -a " ROOT "/rt " ROOT "/disk");
}
#define fsync test_fsync
#include "../native/loader.c"

static int bad;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++bad; } } while (0)
static void sh(const char *c) { if (system(c)) { printf("cannot: %s\n", c); exit(1); } }
static void fresh(void) { sh("cd " ROOT " && find . -mindepth 1 ! -name 'main_?.so' -delete && mkdir -p rt/slot-a rt/slot-b usb0 usb1 && cp main_a.so rt/slot-a/libNbtSensorsMain.so && cp main_b.so rt/slot-b/libNbtSensorsMain.so"); }
static void put_file(const char *name, const char *text) { FILE *f = fopen(name, "w"); fputs(text, f); fclose(f); }
static const char *get(const char *name) { static char b[200]; FILE *f = fopen(name, "r"); b[0] = 0; if (f) { b[fread(b, 1, 199, f)] = 0; fclose(f); } return b; }
/* запуск iDrive: 'a', 'b' или 0, если плагина нет */
static int again(void) { const char *p = (const char *)pluginAppInfo.create(0, "x", 0, 0); return p ? *p : 0; }
/* то же после перезагрузки блока: память в RAM чистая */
static int start(void) { unlink(STARTS); return again(); }

int main(void)
{
    char to[200];
    ssize_t n;
    /* первым: загруженную библиотеку система помнит по имени */
    fresh();
    put_file(RT "slot-a/libNbtSensorsMain.so", "not a library");
    CHECK(start() == 0 && start() == 'b');                     /* битый файл: в следующий раз другой слот */
    fresh();
    CHECK(start() == 'a');                                     /* по умолчанию слот a */
    CHECK(!strcmp(get(RT "slot-a/tries"), "1"));
    n = readlink(LINK, to, sizeof to - 1); to[n < 0 ? 0 : n] = 0;
    CHECK(!strcmp(to, ROOT "/rt/slot-a"));
    CHECK(strstr(get(INFO), "running=a") && strstr(get(INFO), "selected=a"));
    CHECK(start() == 'b' && strstr(get(INFO), "running=b"));   /* новая версия не дожила до отметки: берём другую */
    CHECK(start() == 0 && strstr(get(INFO), "running=none"));  /* обе плохие: iDrive работает без нас */
    CHECK(start() == 0);

    fresh();                                                   /* проверенная версия: прощаем восемь коротких запусков */
    put_file(RT "slot-a/proven", "");
    unlink(RT "slot-b/libNbtSensorsMain.so");
    for (int i = 0; i < 9; ++i) CHECK(start() == 'a');         /* машину девять раз подряд открыли и закрыли */
    CHECK(start() == 0);
    put_file(RT "slot-a/tries", "0");                          /* отметка "работает": счёт заново */
    CHECK(start() == 'a');
    put_file(RT "slot-a/tries", "мусор");                      /* испорченный счётчик: не рискуем */
    CHECK(start() == 0);

    fresh();
    put_file(RT "slot", "b\n");
    CHECK(start() == 'b' && strstr(get(INFO), "selected=b"));
    fresh();
    put_file(USB0 "disable_sensors.txt", "");                  /* флешка */
    CHECK(start() == 0 && !strcmp(get(RT "slot-a/tries"), "") && strstr(get(INFO), "disabled"));
    unlink(USB0 "disable_sensors.txt");
    CHECK(start() == 'a');                                     /* вынули: всё как было */
    fresh();
    put_file(USB1 "disable_sensors.txt", "");
    CHECK(start() == 0);
    fresh();
    put_file(RT "disabled", "");
    CHECK(start() == 0);
    fresh();
    put_file(RT "slot-a/incomplete", "");                      /* установка оборвалась */
    CHECK(start() == 'b');
    fresh();
    mkdir(RT "slot-a/tries.tmp", 0755);                        /* счётчик не записать: защиты нет, не запускаемся */
    CHECK(start() == 0);
    sh("cd " ROOT " && find rt usb0 usb1 -delete");
    CHECK(start() == 0);                                       /* папок нет вовсе */
    fresh();                                                   /* версия роняет весь блок сразу после загрузки: счётчик обязан уцелеть */
    sh("rm -rf " ROOT "/disk && cp -a " ROOT "/rt " ROOT "/disk");
    CHECK(start() == 'a');
    sh("rm -rf " ROOT "/rt && cp -a " ROOT "/disk " ROOT "/rt");
    CHECK(start() == 'b');
    sh("rm -rf " ROOT "/rt && cp -a " ROOT "/disk " ROOT "/rt");
    CHECK(start() == 0 && synced > 0);
    fresh();
    broken_sync = 1;                                           /* закрепить запись не удалось: защиты нет, не запускаемся */
    CHECK(start() == 0 && strstr(get(INFO), "unsafe"));
    broken_sync = 0;

    fresh();                                                   /* iDrive падает поздно, уже после отметки, и встаёт без перезагрузки блока */
    put_file(RT "slot-a/proven", "");
    CHECK(start() == 'a');
    for (int i = 0; i < 2; ++i) { put_file(RT "slot-a/tries", "0"); CHECK(again() == 'a'); }
    put_file(RT "slot-a/tries", "0");
    CHECK(again() == 0 && strstr(get(INFO), "restarts") && !strcmp(get(RT "slot-a/tries"), "0"));
    CHECK(again() == 0);
    CHECK(start() == 'a');                                     /* блок перезагрузили: снова работаем */
    fresh();
    put_file(STARTS, "мусор");
    CHECK(again() == 0);
    fresh();
    mkdir(STARTS ".tmp", 0755);                                /* счёт не записать: не запускаемся */
    CHECK(start() == 0);
    pluginAppInfo.destroy((void *)0);
    printf(bad ? "%d failed\n" : "loader: all passed\n", bad);
    return bad != 0;
}
