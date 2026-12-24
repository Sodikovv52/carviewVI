#include "image.h"
#include <wincodec.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;
static ComPtr<IWICImagingFactory> wic() { static thread_local bool init = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)); (void)init; ComPtr<IWICImagingFactory> f; CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f)); return f; }

bool loadImage(const WStr& path, Image& im, int maxSide) {
    auto f = wic(); ComPtr<IWICBitmapDecoder> d; ComPtr<IWICBitmapFrameDecode> fr; ComPtr<IWICFormatConverter> c; UINT w, h; if (!f || FAILED(f->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &d)) || FAILED(d->GetFrame(0, &fr)) || FAILED(fr->GetSize(&w, &h)) || !w || !h || w > 16384 || h > 16384) return false;
    ComPtr<IWICBitmapSource> src = fr; if (maxSide && (int)std::max(w, h) > maxSide) { double k = double(maxSide) / std::max(w, h); w = std::max(1u, UINT(w * k)); h = std::max(1u, UINT(h * k)); ComPtr<IWICBitmapScaler> s; if (FAILED(f->CreateBitmapScaler(&s)) || FAILED(s->Initialize(src.Get(), w, h, WICBitmapInterpolationModeFant))) return false; src = s; }
    if (FAILED(f->CreateFormatConverter(&c)) || FAILED(c->Initialize(src.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return false;
    im.w = w; im.h = h; im.px.resize(size_t(w) * h * 4); return SUCCEEDED(c->CopyPixels(nullptr, w * 4, (UINT)im.px.size(), im.px.data()));
}
bool savePng(const WStr& path, const Image& im) {
    auto f = wic(); ComPtr<IWICStream> s; ComPtr<IWICBitmapEncoder> e; ComPtr<IWICBitmapFrameEncode> fr; if (!f || FAILED(f->CreateStream(&s)) || FAILED(s->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) || FAILED(f->CreateEncoder(GUID_ContainerFormatPng, nullptr, &e)) || FAILED(e->Initialize(s.Get(), WICBitmapEncoderNoCache)) || FAILED(e->CreateNewFrame(&fr, nullptr)) || FAILED(fr->Initialize(nullptr)) || FAILED(fr->SetSize(im.w, im.h))) return false;
    WICPixelFormatGUID g = GUID_WICPixelFormat24bppBGR; if (FAILED(fr->SetPixelFormat(&g)) || g != GUID_WICPixelFormat24bppBGR) return false; Vec<u8> b(size_t(im.w) * im.h * 3); for (size_t i = 0, n = size_t(im.w) * im.h; i < n; i++) { b[i * 3] = im.px[i * 4 + 2]; b[i * 3 + 1] = im.px[i * 4 + 1]; b[i * 3 + 2] = im.px[i * 4]; }
    return SUCCEEDED(fr->WritePixels(im.h, im.w * 3, (UINT)b.size(), b.data())) && SUCCEEDED(fr->Commit()) && SUCCEEDED(e->Commit());
}
bool loadSheet(const WStr& path, Sheet& s) {
    // заголовок: число картинок, у каждой имя, число кусков и размер; затем куски, последний из них самый крупный уровень
    Vec<u8> d; if (!readFile(path, d) || d.size() < 64 || memcmp(d.data(), "CZTX", 4)) return false; auto u = [&](size_t o) { u32 v = 0; if (o + 4 <= d.size()) memcpy(&v, &d[o], 4); return v; };
    u32 n = u(8), parts = u(20), size = u(24); if (n != 1 || !parts || parts > 16 || size > d.size()) return false; size_t table = 12 + 16, body = d.size() - size; s = {};
    for (int k = (int)parts - 1; k >= 0; k--) {
        u32 len = u(table + k * 24 + 12), off = u(table + k * 24 + 16); double side = std::sqrt(len * 2.); int w = (int)side; if (w != side || (w & (w - 1)) || w < 512 || body + off + len > d.size()) break; if (s.mip.empty()) s.size = w; else if (w != s.size >> s.mip.size()) break;
        // плитки по 64 КБ: 128 на 64 блока, внутри биты x и y чередуются
        static const u32 X[7] = {1, 4, 8, 64, 256, 1024, 4096}, Y[6] = {2, 16, 32, 128, 512, 2048}; int b = w / 4; Vec<u8> m(len); u32 lx[128]{}, ly[64]{}; for (int i = 0; i < 128; i++) for (int q = 0; q < 7; q++) if (i >> q & 1) lx[i] |= X[q]; for (int i = 0; i < 64; i++) for (int q = 0; q < 6; q++) if (i >> q & 1) ly[i] |= Y[q];
        for (int y = 0; y < b; y++) for (int x = 0; x < b; x++) memcpy(&m[size_t(y * b + x) * 8], &d[body + off + (size_t((y / 64) * (b / 128) + x / 128) * 8192 + (lx[x & 127] | ly[y & 63])) * 8], 8); s.mip.push_back(std::move(m));
    }
    return !s.mip.empty();
}
