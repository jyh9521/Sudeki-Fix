// Text drawn over the finished frame with a Windows font, so that every
// language works (implemented in screentext.cpp).
#pragma once
#include "core.hpp"

#include <d3d9.h>

namespace sfx {

class ScreenText {
public:
    struct Style {
        float size = 1.0f / 32;   // letter height, part of the screen height
        float top = 0.12f;        // position of the first line, part of the screen height
        float bottom = 0;         // not 0: position of the end of the last line instead
        float width = 0.8f;       // lines are broken at this part of the screen width
        int alpha = 255;
    };
    // Draws the text centred. An empty text frees the picture of the last one.
    void Draw(IDirect3DDevice9* dev, const std::wstring& text, const Style& style);

private:
    bool Make(IDirect3DDevice9* dev, const D3DSURFACE_DESC& screen, const Style& style);

    IDirect3DTexture9* texture_ = nullptr;
    std::wstring text_;
    int width_ = 0, height_ = 0;
    UINT screen_width_ = 0, screen_height_ = 0;
    float size_ = 0;
};

// Breaks lines that are too wide and balances the parts. Breaks at spaces,
// and between the letters of scripts written without them.
std::wstring WrapText(const std::wstring& text, int max_width, int (*measure)(const std::wstring&, void*), void* user);

}  // namespace sfx
