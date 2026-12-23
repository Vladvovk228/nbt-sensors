// Холст 1280x480, 24 бита. Всё, что рисуется в машине: маска цветом, полоса, отрезок. Выход за край безопасен.
#ifndef NBTS_CANVAS_HPP
#define NBTS_CANVAS_HPP

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace nbts {

struct Rgb { uint8_t r, g, b; };
inline Rgb rgb(uint32_t v) { const Rgb c = {(uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v}; return c; }

class Canvas {
public:
    enum { W = 1280, H = 480 };
    uint8_t px[W * H * 3];
    uint8_t back[W * H * 3];   // распакованный фон, чтобы не распаковывать его на каждый кадр
    int backPage;              // чей он, от 1; 0: пусто

    // Маска прозрачности w x h, закрашенная одним цветом
    void mask(const uint8_t* m, int w, int h, int x, int y, Rgb c) {
        const int x0 = x < 0 ? -x : 0, y0 = y < 0 ? -y : 0, x1 = w < W - x ? w : W - x, y1 = h < H - y ? h : H - y;
        for (int j = y0; j < y1; ++j) for (int i = x0; i < x1; ++i) put(x + i, y + j, m[j * w + i], c);
    }

    // Полоса с круглыми концами
    void pill(double x, double y, double w, double h, Rgb c) {
        const double r = h / 2;
        segment(x + r, y + r, x + w - r, y + r, r, c);
    }

    void line(double x0, double y0, double x1, double y1, double width, Rgb c) { segment(x0, y0, x1, y1, width / 2, c); }

private:
    void put(int x, int y, int a, Rgb c) {
        if (!a) return;
        uint8_t* p = px + (y * W + x) * 3;
        p[0] = (p[0] * (255 - a) + c.r * a + 127) / 255;
        p[1] = (p[1] * (255 - a) + c.g * a + 127) / 255;
        p[2] = (p[2] * (255 - a) + c.b * a + 127) / 255;
    }
    static int clampi(double v, int hi) { return v < 0 ? 0 : v > hi ? hi : (int)v; }

    // Точки не дальше r от отрезка, край сглажен по расстоянию
    void segment(double ax, double ay, double bx, double by, double r, Rgb c) {
        const double dx = bx - ax, dy = by - ay, len = dx * dx + dy * dy;
        const int x0 = clampi((ax < bx ? ax : bx) - r - 1, W), x1 = clampi((ax > bx ? ax : bx) + r + 2, W);
        const int y0 = clampi((ay < by ? ay : by) - r - 1, H), y1 = clampi((ay > by ? ay : by) + r + 2, H);
        for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) {
            const double px_ = x + .5 - ax, py_ = y + .5 - ay;
            double t = len > 0 ? (px_ * dx + py_ * dy) / len : 0;
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            const double a = r + .5 - sqrt((px_ - dx * t) * (px_ - dx * t) + (py_ - dy * t) * (py_ - dy * t));
            if (a > 0) put(x, y, a >= 1 ? 255 : (int)(a * 255 + .5), c);
        }
    }
};

}   // namespace nbts
#endif
