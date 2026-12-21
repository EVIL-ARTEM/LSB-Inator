#include "rs.h"
#include <array>
#include <numeric>
#include <utility>

namespace inator::rs {
namespace {
struct GF {
    Byte exp[512]{}, log[256]{};
    GF() {
        unsigned x = 1;
        for (int i = 0; i < 255; ++i) {
            exp[i] = Byte(x);
            log[x] = Byte(i);
            x <<= 1;
            if (x & 256) x ^= 0x11d;
        }
        for (int i = 255; i < 512; ++i) exp[i] = exp[i - 255];
    }
    Byte mul(Byte a, Byte b) const { return (a && b) ? exp[log[a] + log[b]] : 0; }
    Byte inv(Byte a) const {
        if (!a) throw std::runtime_error("Ошибка поля Рида — Соломона.");
        return exp[255 - log[a]];
    }
};
const GF gf;
[[noreturn]] void uncorrectable() {
    throw std::runtime_error("Повреждений слишком много для исправления. Используйте исходный файл или резервную копию.");
}
Bytes polynomial(unsigned n) {
    Bytes p(1, 1);
    for (unsigned i = 0; i < n; ++i) {
        p.push_back(0);
        for (std::size_t j = p.size() - 1; j > 0; --j)
            p[j] ^= gf.mul(p[j - 1], gf.exp[i]);
    }
    return p;
}
const Bytes& generator(unsigned n) {
    static const Bytes head = polynomial(headerParity);
    static const Bytes body = polynomial(parity);
    if (n != headerParity && n != parity) throw std::invalid_argument("Недопустимая чётность RS.");
    return n == parity ? body : head;
}
Bytes syndromes(const Bytes& word, unsigned n) {
    Bytes r(n);
    for (unsigned i = 0; i < n; ++i) {
        Byte s = 0, x = gf.exp[i];
        for (Byte c : word) s = gf.mul(s, x) ^ c;
        r[i] = s;
    }
    return r;
}

bool zero(const Bytes& b) { return std::all_of(b.begin(), b.end(), [](Byte x){return x == 0;}); }

// Berlekamp–Massey. Coefficients here are stored low degree first.
Bytes locator(const Bytes& s) {
    Bytes c(s.size() + 1, 0), b(c);
    c[0] = b[0] = 1;
    unsigned degree = 0, shift = 1;
    Byte previous = 1;
    for (unsigned n = 0; n < s.size(); ++n) {
        Byte d = s[n];
        for (unsigned i = 1; i <= degree; ++i) d ^= gf.mul(c[i], s[n - i]);
        if (!d) { ++shift; continue; }
        const auto old = c;
        Byte scale = gf.mul(d, gf.inv(previous));
        for (std::size_t i = shift; i < c.size(); ++i)
            c[i] ^= gf.mul(scale, b[i - shift]);
        if (2 * degree <= n) {
            degree = n + 1 - degree;
            b = old;
            previous = d;
            shift = 1;
        } else ++shift;
    }
    if (!degree || degree > s.size() / 2) uncorrectable();
    c.resize(degree + 1);
    return c;
}

// Find errors by Chien search, solve the first t syndrome equations for
// magnitudes. Known erasures and unknown errors together never exceed parity.
std::size_t correct(Bytes& word, const Bytes& s, const Bytes& lambda) {
    const auto t = lambda.size() - 1;
    if (t > parity || t > s.size()) uncorrectable();
    std::vector<std::size_t> pos;
    for (std::size_t j = 0; j < word.size(); ++j) {
        Byte z = gf.exp[255 - j], v = 0;
        for (auto it = lambda.rbegin(); it != lambda.rend(); ++it) v = gf.mul(v, z) ^ *it;
        if (!v) pos.push_back(j);
    }
    if (pos.size() != t) uncorrectable();
    std::array<std::array<Byte, parity + 1>, parity> a{};
    for (std::size_t i = 0; i < t; ++i) {
        for (std::size_t j = 0; j < t; ++j) a[i][j] = gf.exp[(i * pos[j]) % 255];
        a[i][t] = s[i];
    }
    for (std::size_t k = 0; k < t; ++k) {
        std::size_t pivot = k;
        while (pivot < t && !a[pivot][k]) ++pivot;
        if (pivot == t) uncorrectable();
        if (pivot != k) std::swap(a[pivot], a[k]);
        const Byte inv = gf.inv(a[k][k]);
        for (std::size_t j = k; j <= t; ++j) a[k][j] = gf.mul(a[k][j], inv);
        for (std::size_t i = 0; i < t; ++i) {
            if (i == k || !a[i][k]) continue;
            const Byte factor = a[i][k];
            for (std::size_t j = k; j <= t; ++j) a[i][j] ^= gf.mul(factor, a[k][j]);
        }
    }
    std::size_t count = 0;
    for (std::size_t i = 0; i < t; ++i) {
        word[word.size() - 1 - pos[i]] ^= a[i][t];
        count += a[i][t] != 0;
    }
    return count;
}

std::size_t recover(Bytes& word, const Bytes& s, const std::vector<float>& reliability) {
    auto attempt = [&](const Bytes& lambda) {
        auto copy = word;
        auto count = correct(copy, s, lambda);
        if (!zero(syndromes(copy, unsigned(s.size())))) uncorrectable();
        word.swap(copy);
        return count;
    };
    try { return attempt(locator(s)); }
    catch (const std::runtime_error&) { if (reliability.empty()) throw; }

    // Generalized minimum distance decoding. Eliminate the least reliable
    // positions one at a time from the syndrome sequence, then locate the
    // remaining unknown errors. 2*errors + erasures <= parity. Leave at least
    // four syndromes to check the candidate. The box also requires a valid MAC.
    std::vector<std::size_t> order(word.size());
    std::iota(order.begin(), order.end(), 0u);
    std::stable_sort(order.begin(), order.end(), [&](auto a, auto b) {
        return reliability[a] < reliability[b];
    });
    Bytes f = s;
    Bytes known{1};
    for (unsigned nr = 1; nr + 4 <= s.size(); ++nr) {
        auto x = gf.exp[word.size() - 1 - order[nr - 1]];
        for (std::size_t j = 1; j < f.size(); ++j) f[j - 1] = f[j] ^ gf.mul(f[j - 1], x);
        f.pop_back();
        known.push_back(0);
        for (std::size_t j = known.size() - 1; j; --j) known[j] ^= gf.mul(known[j - 1], x);
        if (nr % 2) continue;
        try {
            if (zero(f)) return attempt(known);
            const auto other = locator(f);
            Bytes lambda(other.size() + nr, 0);
            for (std::size_t i = 0; i < other.size(); ++i)
                for (std::size_t j = 0; j < known.size(); ++j)
                    lambda[i + j] ^= gf.mul(other[i], known[j]);
            return attempt(lambda);
        } catch (const std::runtime_error&) {}
    }
    uncorrectable();
}
}

Bytes encode(const Bytes& msg, unsigned n) {
    const auto& g = generator(n);
    require(!msg.empty() && msg.size() <= 255 - n, "Неверный размер блока RS.");
    Bytes out(msg.size() + n, 0);
    std::copy(msg.begin(), msg.end(), out.begin());
    for (std::size_t i = 0; i < msg.size(); ++i) {
        const Byte x = out[i];
        if (x) for (unsigned j = 1; j <= n; ++j) out[i + j] ^= gf.mul(g[j], x);
    }
    std::copy(msg.begin(), msg.end(), out.begin());
    return out;
}
std::size_t decode(Bytes& word, unsigned n, const std::vector<float>& reliability) {
    (void)generator(n);
    if (word.size() <= n || word.size() > 255 ||
        (!reliability.empty() && reliability.size() != word.size())) uncorrectable();
    const auto s = syndromes(word, n);
    std::size_t count = 0;
    if (!zero(s)) {
        count = recover(word, s, reliability);
    }
    word.resize(word.size() - n);
    return count;
}

std::size_t encodedSize(std::size_t n) {
    require(n <= maxText + 1024, "Превышен предел размера сообщения.");
    return n + ((n + data - 1) / data) * parity;
}
std::size_t capacity(std::size_t available) {
    const auto tail = available % 255;
    return (available / 255) * data + (tail > parity ? tail - parity : 0);
}
Bytes protect(const Bytes& input) {
    Bytes out;
    out.reserve(encodedSize(input.size()));
    for (std::size_t i = 0; i < input.size(); i += data)
        append(out, encode(part(input, i, std::min<std::size_t>(data, input.size() - i))));
    return out;
}
Bytes restore(const Bytes& coded, std::size_t raw, std::size_t& corrected,
              const std::vector<float>& reliability) {
    require(coded.size() == encodedSize(raw), "Повреждена длина пакета RS.");
    require(reliability.empty() || reliability.size() == coded.size(), "Повреждена карта надёжности RS.");
    Bytes out;
    out.reserve(raw);
    for (std::size_t i = 0; i < coded.size(); i += 255) {
        auto word = part(coded, i, std::min<std::size_t>(255, coded.size() - i));
        std::vector<float> scores;
        if (!reliability.empty()) scores.assign(reliability.begin()+i, reliability.begin()+i+word.size());
        corrected += decode(word, parity, scores);
        append(out, word);
    }
    return out;
}
} // namespace inator::rs
