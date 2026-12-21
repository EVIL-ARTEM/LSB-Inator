#include "v2/rs.h"
#include <numeric>
#include <random>
#include <iostream>
using namespace inator;
int main() {
    try {
        std::mt19937 g(77121);
        int trials = 0;
        for (unsigned n : {rs::headerParity, rs::parity}) {
            for (unsigned sz = 1; sz <= 255 - n; ++sz) {
                for (unsigned errors : {0u, 1u, 2u, n / 4, n / 2 - 1, n / 2}) {
                    Bytes data(sz);
                    for (auto& x : data) x = Byte(g());
                    auto code = rs::encode(data, n);
                    std::vector<unsigned> perm(code.size());
                    std::iota(perm.begin(), perm.end(), 0u);
                    std::shuffle(perm.begin(), perm.end(), g);
                    for (unsigned i = 0; i < errors; ++i) code[perm[i]] ^= Byte(1 + g() % 255);
                    require(rs::decode(code, n) == errors && code == data, "RS correction failed");
                    ++trials;
                }
                // The least reliable group contains mostly damaged bytes and
                // some intact bytes. Hard decisions alone exceed the RS limit.
                Bytes msg(sz);
                for (auto& x : msg) x = Byte(g());
                auto code = rs::encode(msg,n);
                std::vector<unsigned> order(code.size());
                std::iota(order.begin(), order.end(), 0u);
                std::shuffle(order.begin(), order.end(),g);
                const auto errors = n*5/8;
                std::vector<float> confidence(code.size(),1.f);
                for (unsigned i=0;i<errors;++i) code[order[i]] ^= Byte(1 + g() % 255);
                for (unsigned i=0;i<n*3/8;++i) confidence[order[i]] = .035f;
                for (unsigned i=errors;i<errors + n/8;++i) confidence[order[i]] = .01f;
                require(rs::decode(code,n,confidence)==errors && code==msg, "RS erasures failed");
                ++trials;
            }
        }
        for (unsigned i = 0; i < 10000; ++i) {
            const auto cap = rs::capacity(i);
            require(rs::encodedSize(cap) <= i && rs::encodedSize(cap + 1) > i, "capacity");
        }
        std::cout << "OK. " << trials << " RS correction cases, 10000 capacity checks.\n";
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
