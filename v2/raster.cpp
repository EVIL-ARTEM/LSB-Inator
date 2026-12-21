#include "raster.h"
#include "../lodepng.h"
#include <cmath>
#include <cstring>
#include <cctype>

namespace inator {
void checkSize(unsigned w, unsigned h) {
    require(w && h && w <= 65535 && h <= 65535 && std::uint64_t(w) * h <= maxPixels,
            "Допустимо до 50 млн пикселей и до 65 535 пикселей по каждой стороне.");
}
Raster::Raster(unsigned width, unsigned height) : w(width), h(height) {
    checkSize(w, h);
    rgba.resize(std::size_t(w) * h * 4, 255);
}

Format formatOf(const Bytes& data) {
    static constexpr Byte png[8] = {137,80,78,71,13,10,26,10};
    if (data.size() >= 8 && std::equal(png, png + 8, data.begin())) return Format::PNG;
    if (data.size() >= 4 && data[0] == 255 && data[1] == 216 && data[2] == 255) return Format::JPEG;
    throw std::runtime_error("Нужно изображение PNG или JPEG. Проверьте содержимое файла.");
}
Format formatOfPath(const std::string& path) {
    auto dot = path.find_last_of('.');
    auto ext = dot == std::string::npos ? "" : path.substr(dot);
    for (auto& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (ext == ".jpg" || ext == ".jpeg") return Format::JPEG;
    if (ext == ".png") return Format::PNG;
    throw std::runtime_error("Укажите расширение .png, .jpg или .jpeg.");
}

namespace {
// Read only orientation (TIFF IFD0, tag 0x0112). Never copy source EXIF into a
// new carrier; the exact original, including metadata, is kept in a backup.
int orientation(const Bytes& f) {
    for (std::size_t i = 2; i + 4 <= f.size() && f[i] == 0xff;) {
        const Byte marker = f[i + 1];
        if (marker == 0xda || marker == 0xd9) break;
        if (marker == 0xff) { ++i; continue; }
        if (marker == 1 || (marker >= 0xd0 && marker <= 0xd8)) { i += 2; continue; }
        const std::size_t len = (unsigned(f[i + 2]) << 8) | f[i + 3];
        if (len < 2 || len > f.size() - i - 2) break;
        if (marker == 0xe1 && len >= 18 && !std::memcmp(&f[i + 4], "Exif\0\0", 6)) {
            const auto* p = &f[i + 10];
            const std::size_t size = len - 8;
            bool le = p[0] == 'I' && p[1] == 'I';
            if (!le && !(p[0] == 'M' && p[1] == 'M')) return 1;
            auto u16 = [&](std::size_t a) -> unsigned {
                return le ? p[a] + (p[a + 1] << 8) : p[a + 1] + (p[a] << 8);
            };
            auto u32 = [&](std::size_t a) -> std::size_t {
                return le ? u16(a) + (u16(a + 2) << 16) : u16(a + 2) + (u16(a) << 16);
            };
            if (u16(2) != 42) return 1;
            auto off = u32(4);
            if (off > size - 2) return 1;
            auto count = u16(off);
            off += 2;
            for (unsigned j = 0; j < count && off + 12 <= size; ++j, off += 12) {
                if (u16(off) == 0x112 && u16(off + 2) == 3 && u32(off + 4) == 1) {
                    auto v = u16(off + 8);
                    return v >= 1 && v <= 8 ? int(v) : 1;
                }
            }
        }
        i += len + 2;
    }
    return 1;
}
Raster rotate(Raster img, int id) {
    if (id == 1) return img;
    Raster out(id >= 5 ? img.h : img.w, id >= 5 ? img.w : img.h);
    for (unsigned y = 0; y < img.h; ++y)
        for (unsigned x = 0; x < img.w; ++x) {
            auto a = id >= 5 ? y : x, b = id >= 5 ? x : y;
            if (id == 2 || id == 3 || id == 6 || id == 7) a = out.w - 1 - a;
            if (id == 3 || id == 4 || id == 7 || id == 8) b = out.h - 1 - b;
            std::memcpy(&out.rgba[4 * (b * out.w + a)], &img.rgba[4 * (y * img.w + x)], 4);
        }
    return out;
}
}

Raster Raster::read(const Bytes& file) {
    require(file.size() <= maxFile, "Изображение больше 256 МиБ.");
    if (formatOf(file) == Format::JPEG) return rotate(jpg::decode(file), orientation(file));
    Raster img;
    lodepng::State state;
    state.decoder.read_text_chunks = 0;
    state.decoder.remember_unknown_chunks = 0;
    state.decoder.zlibsettings.max_output_size = maxPixels * 9 + MiB;
    auto code = lodepng_inspect(&img.w, &img.h, &state, file.data(), file.size());
    require(code == 0, std::string("Заголовок PNG повреждён. ") + lodepng_error_text(code));
    checkSize(img.w, img.h);
    code = lodepng::decode(img.rgba, img.w, img.h, state, file);
    require(code == 0 && img.rgba.size() == std::size_t(img.w) * img.h * 4,
            std::string("Ошибка чтения PNG. ") + lodepng_error_text(code));
    return img;
}

Bytes Raster::png() const {
    checkSize(w, h);
    require(rgba.size() == std::size_t(w) * h * 4, "Неверный буфер пикселей.");
    Bytes result;
    auto code = lodepng::encode(result, rgba, w, h, LCT_RGBA, 8);
    require(!code, std::string("Ошибка записи PNG. ") + lodepng_error_text(code));
    return result;
}
Bytes Raster::jpeg(unsigned quality) const {
    checkSize(w, h);
    require(quality > 0 && quality <= 100 && rgba.size() == std::size_t(w) * h * 4,
            "Неверный буфер пикселей или качество JPEG.");
    return jpg::encode(*this, quality);
}
void Raster::flatten() {
    for (std::size_t i = 0; i < rgba.size(); i += 4) {
        const auto alpha = rgba[i + 3];
        if (alpha == 255) continue;
        for (unsigned j = 0; j < 3; ++j)
            rgba[i + j] = Byte((rgba[i + j] * alpha + 255 * (255 - alpha) + 127) / 255);
        rgba[i + 3] = 255;
    }
}
Raster Raster::thumbnail(unsigned side) const {
    require(side > 0 && w && h && rgba.size() == std::size_t(w)*h*4,
            "Неверный размер миниатюры.");
    if (std::max(w, h) <= side) return *this;
    const auto scale = double(side) / std::max(w, h);
    Raster out(std::max(1u, unsigned(w * scale + .5)), std::max(1u, unsigned(h * scale + .5)));
    for (unsigned y = 0; y < out.h; ++y) {
        // Integrate every source pixel in proportion to its covered area.
        // Exact fractional edges avoid a shift at non-integer scale factors.
        const auto y1 = y * h, y2 = (y + 1) * h;
        for (unsigned x = 0; x < out.w; ++x) {
            const auto x1 = x * w, x2 = (x + 1) * w;
            std::uint64_t acc[4] = {};
            for (auto yy = y1/out.h; yy <= (y2-1)/out.h; ++yy) {
                auto dy = std::min(y2,(yy+1)*out.h) - std::max(y1,yy*out.h);
                for (auto xx = x1/out.w; xx <= (x2-1)/out.w; ++xx) {
                    auto dx = std::min(x2,(xx+1)*out.w) - std::max(x1,xx*out.w);
                    const auto* src = &rgba[4*(yy*w+xx)];
                    auto weight = std::uint64_t(dx)*dy*src[3];
                    for (unsigned c = 0; c < 3; ++c) acc[c] += weight*src[c];
                    acc[3] += weight;
                }
            }
            auto* dst = &out.rgba[4*(y*out.w+x)];
            for (unsigned c=0; c<3; ++c)
                dst[c] = acc[3] ? Byte((acc[c]+acc[3]/2)/acc[3]) : 0;
            dst[3] = Byte((acc[3]+(w*h)/2)/(w*h));
        }
    }
    return out;
}
} // namespace inator
