// Общая память плагина (внутри iDrive) и программы nbt_sensors (отдельный процесс). Файл в RAM, создаёт и убирает его плагин.
// У каждого поля один писатель. Кадр переходит из рук в руки через ready: 0 пишет программа, 1 показывает плагин.
#ifndef NBTS_SHARED_HPP
#define NBTS_SHARED_HPP

#include "../core/screen.hpp"
#include "qnx.h"
#include <stdio.h>

#ifndef NBTS_RAM
#define NBTS_RAM "/fs/ram3"
#define NBTS_SLOT "/fs/ram3/nbt-sensors-slot"   // ссылка загрузчика на выбранный слот
#define NBTS_SHARED "/dev/shmem/nbt-sensors"
#define NBTS_KEEP "/var/opt/hmi/data/rw/NbtSensorsRT"   // общее для обоих слотов: обновление плагина рекорды не стирает
#endif

namespace nbts {

// Свойства CDS; номер в Sample
inline const char* propertyName(int i) {
    static const char* const n[] = {"driving.speedActual", "driving.gear", "engine.temperature", "sensors.temperatureExterior", "sensors.fuel", "sensors.battery",
                                    "sensors.temperatureInterior", "engine.RPMSpeed"};
    return i >= 0 && i < (int)(sizeof n / sizeof *n) ? n[i] : 0;
}
enum { kProperties = 8, kRing = 64, kPngMax = kViewW * kViewH * 4 + 1000, kEmptyMax = 262144, kMagic = 0x4E425334 };

// CDS сообщает только изменения, поэтому тишина не значит, что числа устарели: на стоянке их могут не менять минутами. Через
// столько секунд тишины числа всё же убираем, а с первым новым сообщением плагин повторяет все последние
#ifndef NBTS_FORGET_SEC
#define NBTS_FORGET_SEC 600
#endif

struct Sample { long long ms; int property; char json[160]; };

struct Shared {
    uint32_t magic, size;                  // чтобы не смешать разные версии двух частей
    int hmi;                               // номер процесса iDrive
    volatile uint32_t pluginBeat;          // растёт, пока жив iDrive
    volatile uint32_t serviceBeat;         // растёт, пока жива программа
    volatile uint32_t stop, visible, page;
    volatile uint32_t view;                // растёт при открытии страницы и смене раздела: кадр нужен сразу
    volatile uint32_t heard;               // секунда последнего сообщения CDS, 0: ещё не было
    volatile uint32_t in, out;             // очередь сообщений CDS
    Sample ring[kRing];
    volatile uint32_t ready, pngSize;
    volatile uint32_t emptySize;           // картинка "Нет данных": плагин показывает её, если программа погибла
    uint8_t png[kPngMax], empty[kEmptyMax];
};

class Log {   // в RAM, не больше 300 строк за запуск
public:
    explicit Log(const char* path) : path_(path), n_(0) {}
    void operator()(const char* text, long value = 0) {
        if (n_ >= 300) return;
        ++n_;
        if (FILE* f = fopen(path_, "a")) { fprintf(f, "NBT_SENSORS %lld %s %ld\n", nowMs(), text, value); fclose(f); }
    }
private:
    const char* path_;
    int n_;
};

}   // namespace nbts
#endif
