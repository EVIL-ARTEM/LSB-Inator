#pragma once
#include "packet.h"
#include "raster.h"

namespace inator::messenger {
// Кадр разбит на сетку, привязанную к доле ширины и высоты изображения.
// Подбор сетки повторяется при чтении, размер оригинала знать не требуется.
struct Grid {
    unsigned x, y;
    unsigned side() const { return std::max(x, y); }
    std::size_t cells() const { return std::size_t(x) * y; }
    Layout layout() const { return Layout(Mode::Messenger, cells() * 4); }
};
std::size_t capacity(unsigned w, unsigned h);
Grid choose(unsigned w, unsigned h, std::size_t body);
unsigned embed(Raster& image, const Frame& frame, const Bytes& seed, Grid grid);
Reading extract(const Raster& image, const Bytes& seed, unsigned hint = 0);
}
