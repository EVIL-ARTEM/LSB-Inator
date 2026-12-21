#include "v2/raster.h"
#include "fileio.h"
#include <iostream>
using namespace inator;
int main() {
    try {
        auto raw = Raster::read(fileio::readFile("original.png"));
        auto jpg = raw.jpeg();
        auto out = Raster::read(jpg);
        require(raw.w == out.w && raw.h == out.h && formatOf(jpg) == Format::JPEG, "JPEG round trip");
        auto png = out.png();
        require(Raster::read(png).rgba == out.rgba, "PNG round trip");
        require(raw.thumbnail(128).w == 128, "thumbnail");
        bool error = false;
        try { (void)Raster::read({0xff, 0xd8, 0xff, 0x00}); }
        catch (...) { error = true; }
        require(error, "short JPEG");
        std::cout << "OK, JPEG " << raw.w << "x" << raw.h << " " << jpg.size() << " bytes.\n";
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
