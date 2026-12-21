#pragma once
#include "bytes.h"

namespace inator {
enum class Format { PNG, JPEG };
struct Raster {
    unsigned w = 0, h = 0;
    Bytes rgba;
    Raster() = default;
    Raster(unsigned width, unsigned height);
    void flatten();
    Raster thumbnail(unsigned maxSide) const;
    static Raster read(const Bytes& file);
    Bytes png() const;
    Bytes jpeg(unsigned quality = 96) const;
};
Format formatOf(const Bytes& data);
Format formatOfPath(const std::string& path);
void checkSize(unsigned w, unsigned h);
namespace jpg {
Raster decode(const Bytes& data);
Bytes encode(const Raster& img, unsigned quality);
}
} // namespace inator
