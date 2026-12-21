#include "packet.h"
#include <zlib.h>
#include <limits>

namespace inator {
Packed pack(const Bytes& input) {
    require(!input.empty() && input.size() <= maxText, "Размер сообщения должен быть от 1 байта до 64 МиБ.");
    uLongf n = compressBound(static_cast<uLong>(input.size()));
    Bytes zipped(n);
    require(compress2(zipped.data(), &n, input.data(), static_cast<uLong>(input.size()), 9) == Z_OK,
            "Не удалось сжать сообщение.");
    zipped.resize(n);
    bool use = n < input.size();
    Bytes payload{Byte(use)};
    put32(payload, input.size());
    append(payload, use ? zipped : input);
    return {std::move(payload), use};
}
Bytes unpack(const Bytes& payload) {
    require(payload.size() > 5 && payload[0] < 2, "Формат сообщения не поддерживается.");
    const auto n = get32(payload, 1);
    require(n && n <= maxText, "Превышен предел распаковки 64 МиБ.");
    if (payload[0] == 0) {
        require(payload.size() - 5 == n, "Ошибка длины несжатого текста.");
        return part(payload, 5, n);
    }
    Bytes data(n);
    uLongf target = n;
    uLong source = static_cast<uLong>(payload.size() - 5);
    const auto code = uncompress2(data.data(), &target, payload.data() + 5, &source);
    require(code == Z_OK && target == n && source == payload.size() - 5,
            "Не удалось полностью распаковать текст.");
    return data;
}
Frame::Frame(Mode mode, const Bytes& box) {
    Bytes h{'L','I',2,Byte(mode)};
    put32(h, box.size());
    header = rs::encode(h, rs::headerParity);
    body = rs::protect(box);
}

Layout::Layout(Mode type, std::size_t slotCount) : bitSlots(slotCount), mode(type) {
    headerCopies = type == Mode::Lossless ? 1 : (bitSlots >= 9600 ? 5 : bitSlots >= 4000 ? 3 : 1);
    prefix = headerBytes * headerCopies * 8;
    available = bitSlots > prefix ? (bitSlots - prefix) / 8 : 0;
}
std::size_t Layout::capacity() const {
    const auto n = rs::capacity(available);
    return n > crypto::overhead + 5 ? n - crypto::overhead - 5 : 0;
}
unsigned Layout::copies(std::size_t codedSize) const {
    require(codedSize && codedSize <= available, "Данные не помещаются в выбранную картинку.");
    if (mode == Mode::Lossless) return 1;
    const auto count = available / codedSize;
    return count >= 7 ? 7 : (count >= 5 ? 5 : (count >= 3 ? 3 : 1));
}
void Layout::check(const Frame& frame) const {
    require(frame.header.size() == headerBytes && !frame.body.empty() && frame.body.size() <= available,
            "Сообщение не поместилось даже после сжатия. Выберите более крупное фото или режим PNG без потерь.");
}

namespace {
std::uint32_t mix(std::uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}
}
Scatter::Scatter(std::size_t n, const Bytes& seed) : limit(static_cast<std::uint32_t>(n)) {
    require(n && n <= 0x3fffffffu && seed.size() >= 24, "Некорректное поле для размещения битов.");
    while ((std::uint64_t(1) << (2 * half)) < n) ++half;
    mask = (std::uint32_t(1) << half) - 1;
    for (unsigned i = 0; i < key.size(); ++i) key[i] = get32(seed, i * 4) ^ mix(limit + i);
}
std::size_t Scatter::operator()(std::size_t i) const {
    if (i >= limit) throw std::out_of_range("Вышли за границы носителя.");
    std::uint32_t x = static_cast<std::uint32_t>(i);
    do {
        auto a = x >> half, b = x & mask;
        for (auto k : key) {
            auto y = a ^ (mix(b ^ k) & mask);
            a = b;
            b = y;
        }
        x = (a << half) | b;
    } while (x >= limit);
    return x;
}
} // namespace inator
