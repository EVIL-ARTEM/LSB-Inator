#include "v2/messenger.h"
#include "fileio.h"
#include <iostream>
using namespace inator;
int main(int argc, char** argv) {
    if (argc < 4) return 2;
    const auto seed = crypto::sha256(bytes("reproducible synthetic test only"));
    const unsigned size = std::stoul(argv[2]);
    Bytes box(size, 0);
    std::uint32_t state = 812311;
    for (auto& c : box) { state = 1664525 * state + 1013904223; c = Byte(state >> 24); }
    Frame frame(Mode::Messenger, box);
    int errors = 0;
    for (int i = 3; i < argc; ++i) {
        std::cout << argv[i] << '\t';
        try {
            auto img = Raster::read(fileio::readFile(argv[i]));
            if (std::string(argv[1]) == "put") {
                auto grid = messenger::choose(img.w, img.h, frame.body.size());
                auto count = messenger::embed(img, frame, seed, grid);
                auto output = img.jpeg();
                fileio::writeFile(std::string(argv[i]) + ".stego.jpg", output);
                auto read = messenger::extract(Raster::read(output), seed, grid.side());
                require(read.data == box, "bad roundtrip");
                std::cout << "EMBED\t" << grid.x << 'x' << grid.y << '\t' << count << '\t' << read.corrected << '\n';
            } else {
                auto read = messenger::extract(img, seed);
                require(read.data == box, "bad payload");
                std::cout << "OK\t" << read.grid << '\t' << read.repeats << '\t' << read.corrected << '\n';
            }
        } catch (const std::exception& e) { std::cout << "FAIL\t" << e.what() << '\n'; ++errors; }
    }
    return errors ? 1 : 0;
}
