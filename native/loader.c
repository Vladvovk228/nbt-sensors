/* libNbtSensors.so: маленький загрузчик, который iDrive берёт из Plugins/NbtSensors. Это главная защита: он решает,
 * запускать ли плагин вообще, и сам делает так мало, что ломаться в нём почти нечему.
 *
 * Версии плагина лежат в двух слотах, NbtSensorsRT/slot-a и slot-b; файл slot выбирает один. При каждом старте iDrive:
 *   1. disable_sensors.txt на флешке или файл disabled: не загружаем ничего и ничего не пишем;
 *   2. слот годен, если в нём есть плагин, нет отметки incomplete (её держит установщик, пока пишет) и счётчик tries
 *      меньше предела. Выбранный не годен: берём другой, оба не годны: iDrive работает без нас;
 *   3. tries увеличиваем ДО загрузки. Плагин обнулит его, когда проработает две минуты, и оставит отметку proven.
 *      Новой версии прощаем 0 сорвавшихся стартов, проверенной 8 (короткое пробуждение блока тоже выглядит как срыв).
 *      Диск NBT (fs-qnx6) закрепляет записи раз в 10 секунд; если версия роняет весь блок раньше, счётчик пропал бы и она
 *      грузилась бы вечно. Поэтому fsync, и только потом загрузка. Не удалось записать или закрепить: не загружаем;
 *   4. счёт запусков в RAM: iDrive поднялся больше трёх раз без перезагрузки блока, значит, он падает поздно, уже после
 *      отметки. До перезагрузки (RAM очистится) работаем без плагина;
 *   5. ссылка /fs/ram3/nbt-sensors-slot ведёт в выбранный слот, через неё манифест находит страницу и тексты.
 * Идея слотов и отметок: nbt-aacp (aa_loader.c), код свой. Собирается без библиотек: функции берутся у самого iDrive. */
#include <dlfcn.h>
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>
#ifndef RT
#include <sys/pathmgr.h>
#define RT "/var/opt/hmi/data/rw/NbtSensorsRT/"
#define LINK "/fs/ram3/nbt-sensors-slot"
#define INFO "/fs/ram3/nbt-sensors-info"
#define STARTS "/fs/ram3/nbt-sensors-starts"
#define USB0 "/fs/usb0/"
#define USB1 "/fs/usb1/"
#endif
#define STICK "disable_sensors.txt"
enum { LIMIT_NEW = 1, LIMIT_PROVEN = 9, LIMIT_BOOT = 3 };

struct PluginAppInfo {
    unsigned short major, minor;
    const char *name, *vendor;
    void *(*create)(void *, const char *, const void *, const void *);
    void (*destroy)(void *);
};
static const struct PluginAppInfo *real;

static char *put(char *d, const char *s) { while (*s) *d++ = *s++; *d = 0; return d; }
static int exists(const char *path) { return access(path, F_OK) == 0; }
static const char *in_slot(char *out, char slot, const char *name)
{
    char *p = put(out, RT "slot-");
    *p++ = slot;
    *p++ = '/';
    put(p, name);
    return out;
}
static int read_small(const char *path, char *out, int size)
{
    const int f = open(path, O_RDONLY);
    int n = f < 0 ? -1 : (int)read(f, out, size - 1);
    if (f >= 0) close(f);
    out[n < 0 ? 0 : n] = 0;
    return n;
}
/* рядом, затем rename: половины файла не бывает. keep: вернуться, только когда это уже точно на диске */
static int write_whole(const char *path, const char *text, int keep)
{
    char tmp[160];
    int f, n = 0, ok;
    while (text[n]) ++n;
    put(put(tmp, path), ".tmp");
    f = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (f < 0) return 0;
    ok = write(f, text, n) == n;
    ok = ok && rename(tmp, path) == 0 && (!keep || fsync(f) == 0);   /* после rename: закрепит и содержимое, и имя */
    return close(f) == 0 && ok;
}

static int count(const char *path)   /* цифра из файла; нет файла: 0, испорчен: предел */
{
    char b[8];
    if (!exists(path)) return 0;
    return read_small(path, b, sizeof b) >= 1 && b[0] >= '0' && b[0] <= '9' ? b[0] - '0' : 9;
}
static int tries(char slot)   /* сколько стартов подряд не дожили до отметки */
{
    char p[160];
    return count(in_slot(p, slot, "tries"));
}
static int usable(char slot)
{
    char p[160];
    return exists(in_slot(p, slot, "libNbtSensorsMain.so")) && !exists(in_slot(p, slot, "incomplete")) &&
           tries(slot) < (exists(in_slot(p, slot, "proven")) ? LIMIT_PROVEN : LIMIT_NEW);
}
static void info(const char *running, const char *selected)   /* для --log и установщика */
{
    char b[80];
    put(put(put(put(put(b, "running="), running), "\nselected="), selected), "\n");
    write_whole(INFO, b, 0);
}

static void *create(void *dispatcher, const char *name, const void *parameters, const void *configuration)
{
    char p[160], b[8], number[2] = {0, 0}, run[2] = {0, 0}, want[2] = {'a', 0};
    void *library;
    real = 0;
    if (exists(USB0 STICK) || exists(USB1 STICK) || exists(RT "disabled")) { info("disabled", "-"); return 0; }
    if (read_small(RT "slot", b, sizeof b) >= 1 && b[0] == 'b') want[0] = 'b';
    run[0] = usable(want[0]) ? want[0] : usable(want[0] ^ 'a' ^ 'b') ? want[0] ^ 'a' ^ 'b' : 0;
    info(run[0] ? run : "none", want);
    if (!run[0]) return 0;
    if (count(STARTS) >= LIMIT_BOOT) { info("restarts", want); return 0; }
    number[0] = (char)('0' + count(STARTS) + 1);
    if (!write_whole(STARTS, number, 0)) { info("none", want); return 0; }
    number[0] = (char)('0' + tries(run[0]) + 1);
    if (!write_whole(in_slot(p, run[0], "tries"), number, 1)) { info("unsafe", want); return 0; }
    in_slot(p, run[0], "");
    { int n = 0; while (p[n]) ++n; p[n - 1] = 0; }   /* папка без косой черты в конце */
    pathmgr_unlink(LINK);
    if (pathmgr_symlink(p, LINK) != 0) return 0;
    library = dlopen(in_slot(p, run[0], "libNbtSensorsMain.so"), RTLD_NOW | RTLD_LOCAL);
    if (!library) return 0;
    real = (const struct PluginAppInfo *)dlsym(library, "pluginAppInfo");
    return real && real->create ? real->create(dispatcher, name, parameters, configuration) : 0;
}

static void destroy(void *app)
{
    if (real && real->destroy && app) real->destroy(app);
}

extern const struct PluginAppInfo pluginAppInfo;
__attribute__((visibility("default"))) const struct PluginAppInfo pluginAppInfo = {1, 0, "NbtSensors", "nbt-sensors", create, destroy};
