#include "screentext.hpp"

#include <algorithm>

namespace sfx {
namespace {

bool IsSpace(wchar_t c) { return c == L' ' || c == 0x3000; }
// Chinese, Japanese and full-width characters.
bool IsWide(wchar_t c) { return (c >= 0x2E80 && c < 0xD7A4) || (c >= 0xF900 && c < 0xFB00) || (c >= 0xFF00 && c < 0xFFEF); }
// Punctuation that must not start a line, or end one.
bool NotFirst(wchar_t c) { return wcschr(L"\uFF0C\u3002\u3001\uFF01\uFF1F\uFF1A\uFF1B\u201D\u2019\uFF09\u300B\u300D\u300F\u3011\u2026\u2014,.!?:;)", c) != nullptr; }
bool NotLast(wchar_t c) { return wcschr(L"\u201C\u2018\uFF08\u300A\u300C\u300E\u3010(", c) != nullptr; }

// Whether a line may end before text[i].
bool CanBreak(const std::wstring& text, size_t i) {
    if (i == 0 || i >= text.size()) return false;
    const wchar_t before = text[i - 1], after = text[i];
    if (IsSpace(before)) return !IsSpace(after);
    if (!IsWide(before) && !IsWide(after)) return false;
    return !IsSpace(after) && !NotFirst(after) && !NotLast(before);
}

std::wstring Trim(const std::wstring& s) {
    size_t a = 0, b = s.size();
    while (a < b && IsSpace(s[a])) ++a;
    while (b > a && IsSpace(s[b - 1])) --b;
    return s.substr(a, b - a);
}

int MeasureLine(const std::wstring& line, void* dc) {
    SIZE size{};
    GetTextExtentPoint32W(static_cast<HDC>(dc), line.c_str(), static_cast<int>(line.size()), &size);
    return size.cx;
}

void DrawQuad(IDirect3DDevice9* dev, IDirect3DTexture9* texture, float left, float top, int width, int height, DWORD alpha) {
    struct Vertex {
        float x, y, z, w;
        DWORD colour;
        float u, v;
    };
    const float right = left + width, bottom = top + height;
    const DWORD colour = (alpha << 24) | 0xFFFFFF;
    const Vertex quad[4] = {{left, top, 0, 1, colour, 0, 0}, {right, top, 0, 1, colour, 1, 0}, {left, bottom, 0, 1, colour, 0, 1}, {right, bottom, 0, 1, colour, 1, 1}};
    const D3DRENDERSTATETYPE off[] = {D3DRS_ZENABLE, D3DRS_LIGHTING, D3DRS_FOGENABLE, D3DRS_STENCILENABLE, D3DRS_ALPHATESTENABLE, D3DRS_SCISSORTESTENABLE, D3DRS_SRGBWRITEENABLE, D3DRS_CLIPPLANEENABLE, D3DRS_SEPARATEALPHABLENDENABLE};
    for (D3DRENDERSTATETYPE s : off) dev->SetRenderState(s, FALSE);
    dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    dev->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
    dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    dev->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
    dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    dev->SetVertexShader(nullptr);
    dev->SetPixelShader(nullptr);
    dev->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
    dev->SetTexture(0, texture);
    dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
    dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    dev->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
    dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    dev->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
    dev->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
    dev->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
    dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    dev->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
    dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
    dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
    dev->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    dev->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, FALSE);
    dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(Vertex));
}

}  // namespace

std::wstring WrapText(const std::wstring& text, int max_width, int (*measure)(const std::wstring&, void*), void* user) {
    std::wstring out;
    for (size_t at = 0; at <= text.size();) {
        size_t end = text.find(L'\n', at);
        if (end == std::wstring::npos) end = text.size();
        std::wstring line = Trim(text.substr(at, end - at));
        at = end + 1;
        // Aim at equal parts, so that no single word is left on a line.
        for (int parts = (measure(line, user) + max_width - 1) / std::max(1, max_width); parts > 1; --parts) {
            const int aim = measure(line, user) / parts;
            size_t best = 0;
            int best_off = 0;
            for (size_t i = 1; i < line.size(); ++i) {
                if (!CanBreak(line, i)) continue;
                const int w = measure(Trim(line.substr(0, i)), user);
                if (w > max_width) break;
                const int distance = abs(w - aim);
                if (!best || distance <= best_off) best = i, best_off = distance;
            }
            if (!best) break;
            out += Trim(line.substr(0, best)) + L"\n";
            line = Trim(line.substr(best));
            if (parts == 2 && measure(line, user) > max_width) ++parts;
        }
        out += line;
        if (at <= text.size()) out += L"\n";
    }
    return out;
}

// White letters with a dark outline.
bool ScreenText::Make(IDirect3DDevice9* dev, const D3DSURFACE_DESC& screen, const Style& style) {
    if (texture_) texture_->Release();
    texture_ = nullptr;
    const int size = std::max(16, static_cast<int>(screen.Height * style.size)), border = size / 8 + 1;
    HDC dc = CreateCompatibleDC(nullptr);
    HFONT font = CreateFontW(-size, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, MenuTextFor(L"Font").c_str());
    HGDIOBJ old_font = SelectObject(dc, font);
    const std::wstring lines = WrapText(text_, static_cast<int>(screen.Width * style.width), &MeasureLine, dc);
    RECT r{};
    DrawTextW(dc, lines.c_str(), -1, &r, DT_CALCRECT | DT_CENTER | DT_NOPREFIX);
    const int w = r.right + 2 * border, h = r.bottom + 2 * border;
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    bool ok = false;
    if (bitmap) {
        HGDIOBJ old_bitmap = SelectObject(dc, bitmap);
        SetTextColor(dc, RGB(255, 255, 255));
        SetBkMode(dc, TRANSPARENT);
        r = {border, border, w - border, h};
        DrawTextW(dc, lines.c_str(), -1, &r, DT_CENTER | DT_NOPREFIX | DT_NOCLIP);
        GdiFlush();
        D3DLOCKED_RECT lock;
        if (SUCCEEDED(dev->CreateTexture(w, h, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &texture_, nullptr)) && SUCCEEDED(texture_->LockRect(0, &lock, nullptr, 0))) {
            const DWORD* source = static_cast<const DWORD*>(bits);
            // The outline: the brightest spot within reach. Spread from each
            // inked pixel, as most of the picture is empty.
            std::vector<BYTE> around(static_cast<size_t>(w) * h);
            const int reach = border - 1;
            for (int y = 0; y < h; ++y) {
                for (int x = 0; x < w; ++x) {
                    const BYTE ink = static_cast<BYTE>(source[y * w + x]);
                    if (!ink) continue;
                    for (int dy = -reach; dy <= reach; ++dy) {
                        for (int dx = -reach; dx <= reach; ++dx) {
                            if (dx * dx + dy * dy > reach * reach || x + dx < 0 || y + dy < 0 || x + dx >= w || y + dy >= h) continue;
                            BYTE& to = around[static_cast<size_t>(y + dy) * w + x + dx];
                            to = std::max(to, ink);
                        }
                    }
                }
            }
            for (int y = 0; y < h; ++y) {
                auto row = reinterpret_cast<DWORD*>(static_cast<BYTE*>(lock.pBits) + y * lock.Pitch);
                for (int x = 0; x < w; ++x) {
                    const DWORD a = around[static_cast<size_t>(y) * w + x];
                    const DWORD c = a ? (source[y * w + x] & 0xFF) * 255 / a : 0;
                    row[x] = (a << 24) | (c << 16) | (c << 8) | c;
                }
            }
            texture_->UnlockRect(0);
            width_ = w;
            height_ = h;
            ok = true;
        }
        SelectObject(dc, old_bitmap);
        DeleteObject(bitmap);
    }
    SelectObject(dc, old_font);
    DeleteObject(font);
    DeleteDC(dc);
    return ok;
}

void ScreenText::Draw(IDirect3DDevice9* dev, const std::wstring& text, const Style& style) {
    if (text.empty()) {
        if (texture_) texture_->Release();
        texture_ = nullptr;
        text_.clear();
        return;
    }
    if (dev->TestCooperativeLevel() != D3D_OK) return;
    IDirect3DSurface9 *back = nullptr, *target = nullptr, *depth = nullptr;
    IDirect3DStateBlock9* state = nullptr;
    D3DSURFACE_DESC screen{};
    if (FAILED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back))) return;
    back->GetDesc(&screen);
    if (text != text_ || screen.Width != screen_width_ || screen.Height != screen_height_ || style.size != size_) {
        text_ = text;
        screen_width_ = screen.Width;
        screen_height_ = screen.Height;
        size_ = style.size;
        Make(dev, screen, style);
    }
    if (texture_ && SUCCEEDED(dev->CreateStateBlock(D3DSBT_ALL, &state))) {
        dev->GetRenderTarget(0, &target);
        dev->GetDepthStencilSurface(&depth);
        if (SUCCEEDED(dev->SetRenderTarget(0, back))) {
            dev->SetDepthStencilSurface(nullptr);
            if (SUCCEEDED(dev->BeginScene())) {
                const float left = static_cast<float>((static_cast<int>(screen.Width) - width_) / 2);
                const float top = static_cast<float>(static_cast<int>(style.bottom > 0 ? screen.Height * style.bottom - height_ : screen.Height * style.top));
                DrawQuad(dev, texture_, left - 0.5f, top - 0.5f, width_, height_, static_cast<DWORD>(style.alpha));
                dev->EndScene();
            }
        }
        if (target) dev->SetRenderTarget(0, target);
        dev->SetDepthStencilSurface(depth);
        state->Apply();
        state->Release();
        if (target) target->Release();
        if (depth) depth->Release();
    }
    back->Release();
}

}  // namespace sfx
