#include "workflow.h"
#include "../lsb.h"
#include "../rc4.h"
#include "../utf8.h"
#include <limits>

namespace inator {
namespace {
Layout lossless(unsigned w, unsigned h) {
    return Layout(Mode::Lossless, std::size_t(w) * h * 3);
}
std::size_t rgb(std::size_t index) {
    return index + index / 3; // R, G, B, skip alpha
}
Reading readLossless(const Raster& image, const Bytes& seed) {
    auto layout = lossless(image.w, image.h);
    Scatter scatter(layout.bitSlots, seed);
    return layout.read([&](std::size_t bit) {
        return (image.rgba[rgb(scatter(bit))] & 1) ? 1.f : -1.f;
    });
}
void writeLossless(Raster& image, const Frame& frame, const Bytes& seed) {
    auto layout = lossless(image.w, image.h);
    Scatter scatter(layout.bitSlots, seed);
    layout.write(frame, [&](std::size_t i, unsigned bit) {
        auto& c = image.rgba[rgb(scatter(i))];
        c = Byte((c & 0xfe) | bit);
    });
}
Reading readPacket(const Raster& image, const Bytes& seed) {
    try { return readLossless(image, seed); }
    catch (const std::runtime_error&) { return messenger::extract(image, seed); }
}
}

void checkPassword(const Bytes& pass) {
    require(pass.size() <= 4096 && utf8::countCodePoints(str(pass)) >= 8,
            "Введите не менее 8 символов пароля. Для новых файлов лучше длинная уникальная фраза.");
}
std::size_t capacity(unsigned w, unsigned h, Mode mode) {
    checkSize(w, h);
    return mode == Mode::Lossless ? lossless(w, h).capacity() : messenger::capacity(w, h);
}
Carrier hide(const Bytes& source, const Bytes& message, const Bytes& pass, Mode mode, Format out) {
    require(mode != Mode::Lossless || out == Format::PNG, "Режим LSB требует PNG на выходе.");
    checkPassword(pass);
    auto img = Raster::read(source);
    auto packed = pack(message);
    const auto n = packed.payload.size() - 5;
    const auto limit = capacity(img.w, img.h, mode);
    require(n <= limit, "После упаковки нужно " + std::to_string(n) + " байт, доступно " +
            std::to_string(limit) + ". Выберите более крупное изображение или режим PNG без потерь.");
    auto box = crypto::seal(crypto::Kind::Message, packed.payload, pass);
    Frame frame(mode, box);
    auto seed = crypto::placementKey(pass);
    Wipe clear{seed};
    Carrier result;
    result.originalSize = message.size();
    result.storedSize = n;
    result.deflated = packed.deflated;
    if (mode == Mode::Lossless) {
        writeLossless(img, frame, seed);
        result.repeats = 1;
    } else {
        auto grid = messenger::choose(img.w, img.h, frame.body.size());
        result.grid = grid.side();
        result.repeats = messenger::embed(img, frame, seed, grid);
    }
    result.file = out == Format::PNG ? img.png() : img.jpeg();
    // Decode the exact file that will be saved, not the pre-encoding buffer.
    img = Raster{};
    auto check = Raster::read(result.file);
    auto packet = mode == Mode::Lossless ? readLossless(check, seed) :
                  messenger::extract(check, seed, result.grid);
    require(packet.data == box, "Самопроверка файла не прошла. Выберите большее изображение.");
    result.corrected = packet.corrected;
    return result;
}

Reading reveal(const Bytes& file, const Bytes& pass) {
    checkPassword(pass);
    auto image = Raster::read(file);
    auto seed = crypto::placementKey(pass);
    Wipe clear{seed};
    auto result = readPacket(image, seed);
    result.data = unpack(crypto::open(crypto::Kind::Message, result.data, pass));
    return result;
}
Reading revealLegacy(const Bytes& file, const Bytes& rc4Key, const Bytes& stegoKey) {
    require(formatOf(file) == Format::PNG, "Для версии 1.1 нужен исходный PNG.");
    auto image = Raster::read(file);
    require(!rc4Key.empty() && !stegoKey.empty(), "Укажите оба ключа версии 1.1.");
    auto raw = rc4::crypt(lsb::extract(image.rgba, stegoKey), rc4Key);
    require(raw.size() > 4 && str(part(raw, 0, 4)) == "STG1", "Ошибка ключа RC4 или повреждённое сообщение версии 1.1.");
    Reading r;
    r.data = part(raw, 4, raw.size() - 4);
    return r;
}
std::vector<Simulation> simulate(const Bytes& carrier, const Bytes& pass,
                                const std::vector<std::pair<unsigned, unsigned>>& profiles) {
    checkPassword(pass);
    auto image = Raster::read(carrier);
    auto seed = crypto::placementKey(pass);
    Wipe clear{seed};
    const auto original = readPacket(image, seed);
    (void)unpack(crypto::open(crypto::Kind::Message, original.data, pass));
    image.flatten();
    std::vector<Simulation> trials;
    for (auto [side, quality] : profiles) {
        require(side && side <= 65535 && quality >= 1 && quality <= 100, "Некорректные параметры моделирования.");
        auto small = image.thumbnail(side);
        auto file = small.jpeg(quality);
        Simulation trial{small.w, small.h, quality, file.size(), false, 0};
        try {
            const auto received = Raster::read(file);
            const auto tested = original.mode == Mode::Lossless ? readLossless(received, seed) :
                messenger::extract(received, seed, original.grid);
            trial.success = tested.data == original.data;
            trial.corrected = tested.corrected;
        } catch (const std::runtime_error&) { trial.success = false; }
        trials.push_back(trial);
    }
    return trials;
}

// A reserve protects both byte streams. Re-encoding from pixels would lose
// metadata, signatures and original JPEG quantisation. The text is recovered
// from the restored carrier instead of storing a third plaintext copy.
Bytes backup(const Bytes& source, const Bytes& marked, const Bytes& pass) {
    checkPassword(pass);
    (void)Raster::read(source);
    require(marked.size() <= maxFile, "Слишком большой файл для резерва.");
    (void)reveal(marked, pass);
    Bytes inner;
    inner.reserve(4 + source.size() + marked.size());
    put32(inner, source.size());
    append(inner, source);
    append(inner, marked);
    return crypto::seal(crypto::Kind::Backup, inner, pass);
}
Backup restore(const Bytes& archive, const Bytes& pass) {
    checkPassword(pass);
    require(archive.size() <= 2 * maxFile + 4 + crypto::overhead, "Превышен предел размера резерва.");
    auto inner = crypto::open(crypto::Kind::Backup, archive, pass);
    require(inner.size() >= 6, "В резерве нет изображения.");
    const auto n = get32(inner, 0);
    require(n > 0 && n <= maxFile && n < inner.size() - 4 && inner.size() - 4 - n <= maxFile,
            "Повреждена структура резерва.");
    Backup result;
    result.original = part(inner, 4, n);
    result.carrier = part(inner, 4 + n, inner.size() - 4 - n);
    Bytes{}.swap(inner);
    (void)Raster::read(result.original);
    result.text = reveal(result.carrier, pass).data;
    return result;
}

bool signedImage(const Bytes& archive) {
    return archive.size() >= crypto::overhead && archive[0] == 'L' && archive[1] == 'I'
        && archive[2] == 2 && archive[3] == Byte(crypto::Kind::SignedImage);
}
Bytes encryptImage(const Bytes& source, const Bytes& pass, const Bytes& key, const Bytes& signingPass) {
    checkPassword(pass);
    (void)Raster::read(source);
    if (key.empty()) {
        require(signingPass.empty(), "Не выбран закрытый ключ для подписи.");
        return crypto::seal(crypto::Kind::Image, source, pass);
    }
    checkPassword(signingPass);
    auto inner = crypto::sign(source, key, signingPass);
    append(inner, source);
    return crypto::seal(crypto::Kind::SignedImage, inner, pass);
}
Bytes decryptImage(const Bytes& archive, const Bytes& pass, const Bytes& pub) {
    checkPassword(pass);
    require(archive.size() <= maxFile + 64 + crypto::overhead, "Зашифрованное изображение слишком велико.");
    bool isSigned = signedImage(archive);
    require(isSigned == !pub.empty(), isSigned ?
            "Подписанный контейнер требует открытый ключ отправителя (.pub)." :
            "В контейнере нет подписи. Проверка по открытому ключу невозможна.");
    auto plain = crypto::open(isSigned ? crypto::Kind::SignedImage : crypto::Kind::Image, archive, pass);
    if (isSigned) {
        require(plain.size() > 64, "Подписанный контейнер оборван.");
        auto sig = part(plain, 0, 64);
        plain.erase(plain.begin(), plain.begin() + 64);
        require(crypto::verify(plain, sig, pub), "Подпись неверна. Изображение не сохранено.");
    }
    (void)Raster::read(plain);
    return plain;
}
} // namespace inator
