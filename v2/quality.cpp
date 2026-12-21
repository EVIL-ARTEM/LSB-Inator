#include "quality.h"
#include <array>
#include <cmath>

namespace inator {
namespace {
Byte clamp(double v) { return Byte(std::clamp(std::lround(v), 0l, 255l)); }

void softenEdge(Byte* p, std::size_t stride) {
    if (p[3] != 255 || (p - stride)[3] != 255) return;
    for (unsigned c = 0; c < 3; ++c) {
        const int a = (p - 2 * stride)[c], b = (p - stride)[c];
        const int d = p[c], e = (p + stride)[c];
        const int jump = d - b, side = std::abs(b - a) + std::abs(e - d);
        if (std::abs(jump) < 3 || std::abs(jump) > 26 || side * 2 > std::abs(jump) + 2) continue;
        const auto change = std::clamp((jump - (e - d + b - a) * .5) * .31, -6., 6.);
        (p - stride)[c] = clamp(b + change);
        p[c] = clamp(d - change);
    }
}
void deblock(Raster& r) {
    for (unsigned y = 0; y < r.h; ++y)
        for (unsigned x = 8; x + 1 < r.w; x += 8)
            softenEdge(&r.rgba[4 * (y * r.w + x)], 4);
    for (unsigned y = 8; y + 1 < r.h; y += 8)
        for (unsigned x = 0; x < r.w; ++x)
            softenEdge(&r.rgba[4 * (y * r.w + x)], r.w * 4);
}

void sharpen(Raster& r) {
    const auto pixels = r.rgba;
    const int row = int(r.w) * 4;
    for (unsigned y = 1; y + 1 < r.h; ++y) {
        for (unsigned x = 1; x + 1 < r.w; ++x) {
            auto n = 4 * (y * r.w + x);
            if (pixels[n + 3] != 255) continue;
            const auto* q = &pixels[n];
            double change = 0;
            constexpr double luminance[] = {.299, .587, .114};
            for (int c = 0; c < 3; ++c) {
                int neighbours = q[c - 4] + q[c + 4] + q[c - row] + q[c + row];
                change += luminance[c] * (q[c] - neighbours * .25);
            }
            if (std::abs(change) < 2.5 || std::abs(change) > 68.) continue;
            change = std::clamp(change * .29, -7., 7.);
            for (int c = 0; c < 3; ++c) r.rgba[n + c] = clamp(q[c] + change);
        }
    }
}
struct Kernel {
    int idx[4]{};
    double val[4]{};
    Kernel(int i, int count) {
        const double pos = i * .5 - .25;
        const int k = int(std::floor(pos));
        const double t = pos - k, u = t * t, v = u * t;
        val[0] = -.5 * t + u - .5 * v;
        val[1] = 1. - 2.5 * u + 1.5 * v;
        val[2] = .5 * t + 2. * u - 1.5 * v;
        val[3] = -.5 * u + .5 * v;
        for (int j = 0; j < 4; ++j) idx[j] = std::clamp(k + j - 1, 0, count - 1);
    }
};
Raster doubleSize(const Raster& input) {
    Raster out(input.w * 2, input.h * 2);
    std::vector<Kernel> kx;
    for (unsigned x = 0; x < out.w; ++x) kx.emplace_back(x, input.w);
    for (unsigned y = 0; y < out.h; ++y) {
        const Kernel ky(y, input.h);
        for (unsigned x = 0; x < out.w; ++x) {
            double sum[4]{};
            for (int j = 0; j < 4; ++j) {
                const auto* row = &input.rgba[4 * (ky.idx[j] * input.w)];
                for (int i = 0; i < 4; ++i) {
                    const auto* p = row + 4 * kx[x].idx[i];
                    const double w = ky.val[j] * kx[x].val[i] * p[3];
                    for (unsigned c = 0; c < 3; ++c) sum[c] += p[c] * w;
                    sum[3] += w;
                }
            }
            auto dest = &out.rgba[4 * (y * out.w + x)];
            for (int c = 0; c < 3; ++c) dest[c] = sum[3] > .5 ? clamp(sum[c] / sum[3]) : 0;
            dest[3] = clamp(sum[3]);
        }
    }
    return out;
}
}
Raster improve(Raster image, unsigned factor) {
    require(factor == 1 || factor == 2, "Выберите исходный размер или увеличение вдвое.");
    if (factor == 2) checkSize(image.w * 2, image.h * 2);
    deblock(image);
    sharpen(image);
    if (factor == 2) return doubleSize(image);
    return image;
}
} // namespace inator
