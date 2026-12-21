#include "raster.h"
#include <cstring>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

namespace inator::jpg {
using Microsoft::WRL::ComPtr;
namespace {
void check(HRESULT hr) {
    if (FAILED(hr)) throw std::runtime_error("Не удалось обработать JPEG в Windows Imaging Component. Код " + std::to_string(std::uint32_t(hr)) + ".");
}
class Com {
    HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
public:
    Com() { if (result != RPC_E_CHANGED_MODE) check(result); }
    ~Com() { if (SUCCEEDED(result)) CoUninitialize(); }
};
ComPtr<IWICImagingFactory> makeFactory() {
    ComPtr<IWICImagingFactory> f;
    check(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f)));
    return f;
}
}
Raster decode(const Bytes& file) {
    Com com;
    auto f = makeFactory();
    ComPtr<IWICStream> stream;
    check(f->CreateStream(&stream));
    check(stream->InitializeFromMemory(const_cast<Byte*>(file.data()), static_cast<DWORD>(file.size())));
    ComPtr<IWICBitmapDecoder> decoder;
    check(f->CreateDecoder(GUID_ContainerFormatJpeg, &GUID_VendorMicrosoft, &decoder));
    check(decoder->Initialize(stream.Get(), WICDecodeMetadataCacheOnDemand));
    ComPtr<IWICBitmapFrameDecode> frame;
    check(decoder->GetFrame(0, &frame));
    UINT w = 0, h = 0;
    check(frame->GetSize(&w, &h));
    Raster img(w, h);
    ComPtr<IWICFormatConverter> converter;
    check(f->CreateFormatConverter(&converter));
    check(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone,
                                nullptr, 0, WICBitmapPaletteTypeCustom));
    check(converter->CopyPixels(nullptr, 4 * w, static_cast<UINT>(img.rgba.size()), img.rgba.data()));
    return img;
}

Bytes encode(const Raster& img, unsigned quality) {
    Com com;
    auto f = makeFactory();
    ComPtr<IStream> stream;
    check(CreateStreamOnHGlobal(nullptr, TRUE, &stream));
    ComPtr<IWICBitmapEncoder> encoder;
    check(f->CreateEncoder(GUID_ContainerFormatJpeg, &GUID_VendorMicrosoft, &encoder));
    check(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache));
    ComPtr<IWICBitmapFrameEncode> frame;
    ComPtr<IPropertyBag2> props;
    check(encoder->CreateNewFrame(&frame, &props));
    PROPBAG2 slot{};
    wchar_t name[] = L"ImageQuality";
    slot.pstrName = name;
    VARIANT value{};
    value.vt = VT_R4;
    value.fltVal = quality / 100.0f;
    check(props->Write(1, &slot, &value));
    check(frame->Initialize(props.Get()));
    check(frame->SetSize(img.w, img.h));
    WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
    check(frame->SetPixelFormat(&format));
    require(IsEqualGUID(format, GUID_WICPixelFormat24bppBGR), "Недоступен кодек JPEG 24 bpp.");
    Bytes row(3 * img.w);
    for (unsigned y = 0; y < img.h; ++y) {
        auto p = &img.rgba[y * img.w * 4];
        for (unsigned x = 0; x < img.w; ++x, p += 4)
            for (unsigned c = 0; c < 3; ++c) row[3 * x + c] = p[2 - c];
        check(frame->WritePixels(1, 3 * img.w, 3 * img.w, row.data()));
    }
    check(frame->Commit());
    check(encoder->Commit());
    STATSTG stat{};
    check(stream->Stat(&stat, STATFLAG_NONAME));
    require(stat.cbSize.QuadPart > 0 && stat.cbSize.QuadPart <= maxFile, "Недопустимый размер JPEG.");
    Bytes result(static_cast<std::size_t>(stat.cbSize.QuadPart));
    check(stream->Seek(LARGE_INTEGER{}, STREAM_SEEK_SET, nullptr));
    ULONG got = 0;
    check(stream->Read(result.data(), static_cast<ULONG>(result.size()), &got));
    require(got == result.size(), "Неполная запись JPEG.");
    return result;
}
} // namespace inator::jpg
#else
#include <cstdio>
#include <cstdlib>
#include <setjmp.h>
#include <memory>
extern "C" {
#include <jpeglib.h>
}

namespace inator::jpg {
namespace {
struct Errors {
    jpeg_error_mgr base{};
    jmp_buf jump{};
    char msg[JMSG_LENGTH_MAX]{};
};
extern "C" void onJpegError(j_common_ptr codec) {
    auto e = reinterpret_cast<Errors*>(codec->err);
    (*codec->err->format_message)(codec, e->msg);
    longjmp(e->jump, 1);
}
// State lives on the heap. No automatic C++ object is skipped by longjmp.
struct Reader {
    jpeg_decompress_struct codec{};
    Errors error{};
    Raster img;
    Bytes row;
    ~Reader() { if (codec.mem) jpeg_destroy_decompress(&codec); }
};
struct Writer {
    jpeg_compress_struct codec{};
    Errors error{};
    Bytes row;
    unsigned char* out = nullptr;
    unsigned long len = 0;
    ~Writer() { if (codec.mem) jpeg_destroy_compress(&codec); std::free(out); }
};
}
Raster decode(const Bytes& file) {
    auto state = std::make_unique<Reader>();
    auto& c = state->codec;
    c.err = jpeg_std_error(&state->error.base);
    c.err->error_exit = onJpegError;
    if (setjmp(state->error.jump))
        throw std::runtime_error(std::string("Ошибка чтения JPEG. ") + state->error.msg);
    jpeg_create_decompress(&c);
    jpeg_mem_src(&c, file.data(), file.size());
    jpeg_read_header(&c, TRUE);
    checkSize(c.image_width, c.image_height);
    c.out_color_space = JCS_RGB;
    jpeg_start_decompress(&c);
    state->img = Raster(c.output_width, c.output_height);
    state->row.resize(c.output_width * 3);
    while (c.output_scanline < c.output_height) {
        JSAMPROW row = state->row.data();
        auto dest = state->img.rgba.data() + c.output_scanline * c.output_width * 4;
        require(jpeg_read_scanlines(&c, &row, 1) == 1, "Неполный JPEG.");
        for (unsigned x = 0; x < c.output_width; ++x)
            std::memcpy(dest + 4 * x, row + 3 * x, 3);
    }
    jpeg_finish_decompress(&c);
    return std::move(state->img);
}
Bytes encode(const Raster& img, unsigned quality) {
    auto state = std::make_unique<Writer>();
    auto& c = state->codec;
    c.err = jpeg_std_error(&state->error.base);
    c.err->error_exit = onJpegError;
    if (setjmp(state->error.jump))
        throw std::runtime_error(std::string("Ошибка записи JPEG. ") + state->error.msg);
    jpeg_create_compress(&c);
    jpeg_mem_dest(&c, &state->out, &state->len);
    c.image_width = img.w;
    c.image_height = img.h;
    c.input_components = 3;
    c.in_color_space = JCS_RGB;
    jpeg_set_defaults(&c);
    jpeg_set_quality(&c, int(quality), TRUE);
    jpeg_start_compress(&c, TRUE);
    state->row.resize(img.w * 3);
    while (c.next_scanline < img.h) {
        JSAMPROW row = state->row.data();
        auto src = img.rgba.data() + c.next_scanline * img.w * 4;
        for (unsigned x = 0; x < img.w; ++x)
            std::memcpy(row + 3 * x, src + 4 * x, 3);
        require(jpeg_write_scanlines(&c, &row, 1) == 1, "Ошибка записи строки JPEG.");
    }
    jpeg_finish_compress(&c);
    require(state->len && state->len <= maxFile, "Недопустимый размер JPEG.");
    return Bytes(state->out, state->out + state->len);
}
} // namespace inator::jpg
#endif
