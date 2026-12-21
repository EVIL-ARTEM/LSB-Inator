#include "v2/crypto.h"
#include "fileio.h"
#include <iostream>
using namespace inator;
int main() {
    try {
        crypto::selftest();
        auto data = bytes("Изображение без изменений");
        auto pass = bytes("только для теста 519");
        auto keys = crypto::generate(pass);
        require(keys.pub == crypto::publicKey(keys.secret, pass), "Восстановление открытого ключа.");
        auto sig = crypto::sign(data, keys.secret, pass);
        require(sig.size() == 64 && crypto::verify(data, sig, keys.pub), "Верная подпись.");
        require(!crypto::verify(data, Bytes(64, 0), keys.pub), "Пустая подпись.");
        require(!crypto::verify(data, Bytes(64, 255), keys.pub), "Вне диапазона.");
        sig[2] ^= 128;
        require(!crypto::verify(data, sig, keys.pub), "Подмена подписи.");
        sig[2] ^= 128;
        data.back() ^= 1;
        require(!crypto::verify(data, sig, keys.pub), "Подмена данных.");
        data.back() ^= 1;
        auto box = crypto::seal(crypto::Kind::Image, data, pass);
        require(crypto::open(crypto::Kind::Image, box, pass) == data, "Кузнечик.");
        box.back() ^= 1;
        bool refused = false;
        try { (void)crypto::open(crypto::Kind::Image, box, pass); }
        catch (const std::exception&) { refused = true; }
        require(refused, "Подмена контейнера.");
        std::cout << "OK. ГОСТ, Стрибог-256, Кузнечик, защита от подмены.\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
