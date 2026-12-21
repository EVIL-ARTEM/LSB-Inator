#include "messenger.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numeric>
#include <vector>

namespace inator::messenger {
namespace {
// A coefficient unit equals 1/8 intensity level per orthonormal basis unit.
// The four positions are AC(1,0), AC(0,1), AC(1,1) and AC(2,0).
constexpr double pi = 3.14159265358979323846;
constexpr double root2 = 1.4142135623730950488;
constexpr unsigned sides[] = {24, 32, 40, 48, 56, 60, 64, 72, 80, 96, 112, 128, 160, 192, 224, 256, 320};
constexpr unsigned freqX[] = {1,0,1,2}, freqY[] = {0,1,1,0};

unsigned aspect(unsigned w, unsigned h) {
    const auto a = std::max(w, h), b = std::min(w, h);
    const double ratio = double(b) / a;
    if (ratio >= .87) return 16;
    if (ratio >= .65) return 12;
    if (ratio >= .53) return 9;
    if (ratio >= .41) return 8;
    return 6;
}
Grid makeGrid(unsigned w, unsigned h, unsigned n, unsigned ratio) {
    unsigned shortSide = (ratio * n + 8) / 16;
    return w >= h ? Grid{n, shortSide} : Grid{shortSide, n};
}
bool fits(unsigned w, unsigned h, Grid g, unsigned minSize) {
    return w >= minSize * g.x && h >= minSize * g.y && g.layout().capacity() > 0;
}
struct Weight {
    unsigned index;
    double w[3];
};
using Axis = std::vector<std::vector<Weight>>;

// Integrate the continuous cosine over the exact pixel footprint. This avoids
// snapping cell edges to an integer after non-integer resizing. A constant
// patch has zero AC response even when its width is e.g. 13.33 pixels.
Axis axis(unsigned pixels, unsigned count) {
    Axis out(count);
    const double scale = double(pixels) / count;
    for (unsigned i = 0; i < count; ++i) {
        unsigned start = i * pixels / count;
        unsigned end = ((i + 1) * pixels + count - 1) / count;
        auto& weights = out[i];
        weights.reserve(end - start);
        for (unsigned j = start; j < end; ++j) {
            const double a = std::clamp(double(j) / scale - i, 0., 1.);
            const double b = std::clamp(double(j + 1) / scale - i, 0., 1.);
            Weight w{j, {b - a, 0, 0}};
            for (unsigned k = 1; k < 3; ++k)
                w.w[k] = root2 * (std::sin(k * pi * b) - std::sin(k * pi * a)) / (k * pi);
            weights.push_back(w);
        }
    }
    return out;
}

using Coeff = std::array<double, 4>;
struct Projector {
    Grid g;
    Axis horizontal, vertical;
    double area;
    Coeff steps{};
    Projector(const Raster& r, Grid grid) : g(grid), horizontal(axis(r.w, g.x)),
        vertical(axis(r.h, g.y)), area(double(r.w) * r.h / g.cells()) {
        // Smaller images integrate a wider fraction of the basis into each
        // pixel. Compensate the leading, frequency-dependent attenuation on
        // both sides. Short messages can use a weaker, less visible signal.
        double base = g.side() <= 56 ? 26. : (g.side() <= 64 ? 32. : 34.);
        for (unsigned j = 0; j < 4; ++j) {
            double fx = double(g.x * freqX[j]) / r.w, fy = double(g.y * freqY[j]) / r.h;
            steps[j] = base / (1. + .8 * (fx * fx + fy * fy));
        }
    }

    Coeff measure(const Raster& r, std::size_t cell) const {
        Coeff coeff{};
        const auto& x = horizontal[cell % g.x];
        for (const auto& y : vertical[cell / g.x]) {
            const Byte* row = &r.rgba[y.index * r.w * 4];
            double c0 = 0, c1 = 0, c2 = 0;
            for (const auto& t : x) {
                auto p = row + 4 * t.index;
                double luma = .299 * p[0] + .587 * p[1] + .114 * p[2];
                c0 += luma * t.w[0];
                c1 += luma * t.w[1];
                c2 += luma * t.w[2];
            }
            coeff[0] += c1 * y.w[0];
            coeff[1] += c0 * y.w[1];
            coeff[2] += c1 * y.w[1];
            coeff[3] += c2 * y.w[0];
        }
        for (auto& c : coeff) c *= 8;
        return coeff;
    }

    void adjust(Raster& r, std::size_t cell, const Coeff& delta) const {
        const auto& xx = horizontal[cell % g.x];
        for (const auto& y : vertical[cell / g.x]) {
            Byte* row = &r.rgba[y.index * r.w * 4];
            for (const auto& x : xx) {
                double diff = 0;
                for (int i = 0; i < 4; ++i)
                    diff += delta[i] * x.w[freqX[i]] * y.w[freqY[i]];
                int inc = int(std::lround(diff * (area / 8)));
                auto p = row + x.index * 4;
                for (unsigned c = 0; c < 3; ++c) p[c] = Byte(std::clamp(int(p[c]) + inc, 0, 255));
            }
        }
    }
};

double offset(std::size_t k, std::uint32_t seed) {
    // Around half a bin, both bit values need a similar adjustment in flat areas.
    auto v = static_cast<std::uint32_t>(k) ^ seed;
    v = (v ^ (v >> 16)) * 0x45d9f3bu;
    v = (v ^ (v >> 16)) * 0x45d9f3bu;
    return .5 + .35 * (double((v ^ (v >> 16)) & 65535u) / 65536.0 - .5);
}

float vote(double value, double shift, double step) {
    const auto x = value / step - shift;
    const auto bin = std::lround(x);
    const auto score = std::max(.025, 1.0 - 2.0 * std::abs(x - bin));
    return float((bin & 1) ? score : -score);
}

Reading readGrid(const Raster& image, const Bytes& seed, Grid g) {
    const auto layout = g.layout();
    Scatter scatter(layout.bitSlots, seed);
    Projector proj(image, g);
    std::vector<Coeff> values(g.cells());
    Bytes ready(g.cells(), 0);
    auto dither = get32(seed, 24);
    auto result = layout.read([&](std::size_t i) {
        const auto slot = scatter(i), cell = slot / 4;
        if (!ready[cell]) {
            values[cell] = proj.measure(image, cell);
            ready[cell] = 1;
        }
        return vote(values[cell][slot % 4], offset(slot, dither), proj.steps[slot % 4]);
    });
    result.grid = g.side();
    return result;
}
}

std::size_t capacity(unsigned w, unsigned h) {
    std::size_t best = 0;
    for (auto n : sides) {
        auto g = makeGrid(w, h, n, aspect(w, h));
        if (fits(w, h, g, 7)) best = std::max(best, g.layout().capacity());
    }
    return best;
}

Grid choose(unsigned w, unsigned h, std::size_t body) {
    Grid selected{0,0};
    double best = -1;
    for (auto n : sides) {
        auto g = makeGrid(w, h, n, aspect(w, h));
        auto layout = g.layout();
        if (!fits(w, h, g, 7) || layout.available < body) continue;
        auto copies = layout.copies(body);
        const auto size = std::min(double(w) / g.x, double(h) / g.y);
        // Balance redundancy and the number of pixels surviving a downscale.
        // Extra repetitions are useful only while the cells stay large enough.
        const double ideal = std::min(80.,44. + .024 * body);
        const double desired = std::min(ideal, std::max(24., double(std::max(w, h)) / 12.));
        double score = 20.0 + (copies >= 3 ? 1.45 : 0.) + std::min(3u, layout.headerCopies)*.2
                       - 9 * std::abs(std::log(n / desired)) - std::max(0., 10. - size) * .85;
        if (score > best || !selected.x) { best = score; selected = g; }
    }
    require(selected.x != 0, "Для режима «Мессенджер» нужно фото крупнее или текст короче. Для длинных сообщений используйте PNG.");
    return selected;
}

unsigned embed(Raster& image, const Frame& frame, const Bytes& seed, Grid grid) {
    const auto layout = grid.layout();
    layout.check(frame);
    image.flatten();
    Projector proj(image, grid);
    Scatter scatter(layout.bitSlots, seed);
    std::vector<Coeff> target(grid.cells());
    Bytes used(grid.cells(), 0);
    const auto dither = get32(seed, 24);
    const auto copies = layout.write(frame, [&](std::size_t i, unsigned bit) {
        const auto slot = scatter(i), cell = slot / 4, index = slot % 4;
        if (!used[cell]) target[cell] = proj.measure(image, cell);
        used[cell] |= Byte(1u << index);
        auto& v = target[cell][index];
        const auto shift = offset(slot, dither) + double(bit);
        const auto step = proj.steps[index];
        v = step * (2.0 * std::round((v / step - shift) / 2.0) + shift);
    });
    // Compensate for integer rounding, clipping and pixels shared between cells.
    for (unsigned turn = 0; turn < 6; ++turn) {
        unsigned changed = 0;
        for (std::size_t i = 0; i < grid.cells(); ++i) {
            if (!used[i]) continue;
            auto measured = proj.measure(image, i);
            Coeff delta{};
            bool needsChange = false;
            for (unsigned j = 0; j < 4; ++j) {
                if (!(used[i] & (1u << j))) continue;
                delta[j] = target[i][j] - measured[j];
                needsChange |= std::abs(delta[j]) > 1.75;
            }
            if (needsChange) { proj.adjust(image, i, delta); ++changed; }
        }
        if (!changed) break;
    }
    return copies;
}

Reading extract(const Raster& image, const Bytes& seed, unsigned hint) {
    const auto ratio = aspect(image.w, image.h);
    std::vector<unsigned> candidates(std::begin(sides), std::end(sides));
    const auto preferred = std::min(56., std::max(24., double(std::max(image.w, image.h)) / 12.));
    std::stable_sort(candidates.begin(), candidates.end(), [&](unsigned a, unsigned b) {
        return std::abs(a - preferred) < std::abs(b - preferred);
    });
    // Also check an adjacent aspect class when a one-pixel rounding during
    // downscaling could have crossed the bucket boundary.
    std::vector<unsigned> ratios{ratio};
    const auto hi = std::max(image.w, image.h), lo = std::min(image.w, image.h);
    for (auto a : {aspect(hi, lo + 1), aspect(hi + 1, lo > 1 ? lo - 1 : 1)})
        if (std::find(ratios.begin(), ratios.end(), a) == ratios.end()) ratios.push_back(a);
    for (auto r : ratios) for (auto n : candidates) {
        if (hint && n != hint) continue;
        auto grid = makeGrid(image.w, image.h, n, r);
        if (!fits(image.w, image.h, grid, 3)) continue;
        try { return readGrid(image, seed, grid); }
        catch (const std::runtime_error&) {}
    }
    throw std::runtime_error("Текст не восстановлен. Проверьте пароль. Возможно, фото слишком сильно сжато, обрезано или не содержит сообщения. Попробуйте оригинал или резервную копию.");
}
} // namespace inator::messenger
