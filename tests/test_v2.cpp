#include "fixture.h"
#include "auth.h"
#include "lsb.h"
#include "rc4.h"
#include "v2/storage.h"
#include "v2/quality.h"
#include <iostream>
#include <numeric>
#include <random>

namespace fs = std::filesystem;
using namespace inator;
namespace {
template<class F>
void rejects(F f, const char* msg) {
    try { f(); }
    catch (const std::exception&) { return; }
    throw std::runtime_error(msg);
}
struct Temp {
    fs::path path = fs::temp_directory_path() / ("lsbi-v2-" + hex(crypto::random(12)));
    Temp() { require(fs::create_directory(path),"Scratch directory"); }
    ~Temp() { std::error_code ec; fs::remove_all(path,ec); }
    std::string file(const std::string& x) const { return (path/fs::u8path(x)).u8string(); }
};
const Bytes pass = bytes("Пример 853 и 🌅");
const Bytes other = bytes("Пример 853 и 🌇");
const Bytes msg = bytes("Отправляю письмо. Оно должно дойти целиком.\nПроверка символов Ё, №, ☀.");
void scatter() {
    auto seed=crypto::sha256(msg);
    for (std::size_t n : {1,2,3,4,5,31,64,97,255,256,257,4097,71936}) {
        Scatter order(n, seed);
        std::vector<bool> seen(n);
        for (std::size_t i=0;i<n;++i) {
            auto index=order(i);
            require(index<n && !seen[index] && order(i)==index, "Invalid scatter permutation");
            seen[index]=true;
        }
        rejects([&]{order(n);},"Out-of-bounds placement");
    }
}
void lossless() {
    auto image=specimen::landscape(640,400);
    for (std::size_t i=3;i<image.rgba.size();i+=4) image.rgba[i]=Byte(i/4);
    auto src=image.png();
    auto cap=capacity(image.w,image.h,Mode::Lossless);
    Bytes large{0xef,0xbb,0xbf};
    for (int i=0;i<13000;++i) append(large,bytes("Строка №"+std::to_string(i)+" — пример.\r\n"));
    auto carrier = hide(src,large,pass,Mode::Lossless,Format::PNG);
    require(large.size()>cap && carrier.deflated && carrier.storedSize <= cap,"Wrong compressed length");
    auto decoded = Raster::read(carrier.file);
    for (std::size_t i=0;i<decoded.rgba.size();++i)
        require((decoded.rgba[i]^image.rgba[i])<=(i%4==3 ? 0 : 1),"PNG channel changed");
    const auto seed = crypto::placementKey(pass);
    Layout layout(Mode::Lossless, image.w*image.h*3);
    Scatter scatter(layout.bitSlots,seed);
    auto flip = [&](std::size_t bit) {
        const auto k=scatter(bit);
        decoded.rgba[k+k/3]^=1;
    };
    for (unsigned i=0;i<16;++i) flip(i*8);
    for (unsigned i=0;i<32;++i) flip(layout.prefix+i*8+6);
    auto read=reveal(decoded.png(),pass);
    require(read.corrected==48 && read.data==large && read.mode==Mode::Lossless, "Incorrect PNG repair");
    for (unsigned i=32;i<65;++i) flip(layout.prefix+i*8+6);
    rejects([&]{ reveal(decoded.png(),pass); },"Corrupted PNG accepted");
    rejects([&]{ reveal(carrier.file,other); },"Wrong PNG password");
    rejects([&]{ hide(src,msg,pass,Mode::Lossless,Format::JPEG); },"LSB in JPEG");
    rejects([&]{ hide(src,crypto::random(cap+500),pass,Mode::Lossless,Format::PNG); },"Oversized random data");
    rejects([&]{ hide(Raster(4,4).png(),msg,pass,Mode::Messenger,Format::JPEG); },"Tiny carrier");
    rejects([&]{ pack({}); },"Empty input");
    rejects([&]{ unpack(Bytes{1,255,255,255,255,1}); },"Overflow in compressed length");
    auto extra=pack(large).payload;
    extra.push_back(7);
    rejects([&]{ unpack(extra); },"Trailing data in zlib payload");
    auto old=bytes("STG1");
    append(old,msg);
    lsb::embed(image.rgba,rc4::crypt(old,pass),other);
    require(revealLegacy(image.png(),pass,other).data==msg,"Old format");
    rejects([&]{revealLegacy(image.png(),other,other);},"Incorrect legacy key");
}
void testMessenger() {
    auto source=specimen::landscape().jpeg(94);
    auto sent=hide(source,msg,pass,Mode::Messenger,Format::JPEG);
    auto reduced=Raster::read(sent.file).thumbnail(640).jpeg(60);
    auto m=reveal(reduced,pass);
    require(m.data==msg && m.mode==Mode::Messenger,"JPEG 640x400 Q60");
    auto alternate=hide(source,msg,pass,Mode::Messenger,Format::PNG);
    require(reveal(Raster::read(alternate.file).thumbnail(800).jpeg(65),pass).data==msg,
            "Messenger PNG converted to JPEG");
    auto runs=simulate(sent.file,pass,{{1280,75},{800,65},{640,60},{48,10}});
    require(runs.size()==4 && runs[0].success && runs[1].success && runs[2].success && !runs[3].success,
            "Local simulation");
    auto restored=improve(Raster::read(reduced),2);
    require(restored.w==1280 && restored.h==800,"Resized dimensions");
    const auto saved=backup(source,sent.file,pass);
    auto recovered=restore(saved,pass);
    require(recovered.original==source && recovered.carrier==sent.file && recovered.text==msg,
            "Byte-exact backup");
    auto bad=saved;
    bad[51]^=1;
    rejects([&]{restore(bad,pass);},"Altered backup accepted");
    rejects([&]{restore(saved,other);},"Wrong backup password");
    rejects([&]{decryptImage(saved,pass);},"Incorrect container type");
    auto keys=crypto::generate(other);
    auto sealed=encryptImage(sent.file,pass,keys.secret,other);
    require(signedImage(sealed) && decryptImage(sealed,pass,keys.pub)==sent.file,"Signed image");
    rejects([&]{decryptImage(sealed,pass);},"Signature check bypassed");
    auto stranger=crypto::generate(pass);
    rejects([&]{decryptImage(sealed,pass,stranger.pub);},"Another signer's public key");
    sealed.back()^=1;
    rejects([&]{decryptImage(sealed,pass,keys.pub);},"Altered signed image");
    const auto unsignedFile=encryptImage(source,pass);
    require(!signedImage(unsignedFile) && decryptImage(unsignedFile,pass)==source,"Unsigned image");
    rejects([&]{decryptImage(unsignedFile,pass,keys.pub);},"Unexpected unsigned file accepted");
    Temp tmp;
    auto dir=tmp.file("Получено");
    saveBackupFiles(dir,recovered);
    rejects([&]{saveBackupFiles(dir,recovered);},"Reusing existing directory");
    auto out=tmp.file("Получено/original.jpg");
    rejects([&]{fileio::writeNew(out,msg);},"Overwriting source");
    require(fileio::readFile(out)==source,"Source not preserved");
    rejects([&]{saveImage(tmp.file("sent.png"),sent.file);},"Wrong extension accepted");
}
void accounts() {
    Temp tmp;
    auto f=tmp.file("users.dat");
    auth::setUserFile(f);
    const auto pw = std::string("Старый2026");
    std::uint64_t hash=14695981039346656037ULL;
    for (unsigned char x : "Old:"+pw) hash=(hash^x)*1099511628211ULL;
    Bytes user{3,'O','l','d'};
    for (int i=56;i>=0;i-=8) user.push_back(Byte(hash>>i));
    fileio::writeNew(f,user);
    require(auth::login("Old",pw) && !auth::login("Old","Wrong"),"Read v1.1 login");
    auth::registerUser("New",pw);
    require(auth::login("New",pw) && auth::login("Old",pw) && !auth::login("New",pw+"1"),
            "Mixed legacy and current profiles");
    auto record=fileio::readFile(f);
    require(record.size()==user.size()+54 && record[user.size()]==0 && record[user.size()+1]==2,
            "New account record");
}
}
int main() {
    try {
        scatter();
        lossless();
        testMessenger();
        accounts();
        std::cout<<"OK. v2 PNG/JPEG, legacy, repair, backup, accounts and signed envelopes.\n";
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n'; return 1;}
}
