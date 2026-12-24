/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "../platform/VitaStats.h"
#include "X8DrawingEngine.h"

#include "../config/Config.h"
#include "../core/Guard.hpp"
#include "../core/Numerics.hpp"
#include "../interface/ColourWithFlags.h"
#include "../interface/Screenshot.h"
#include "../interface/Viewport.h"
#include "../interface/Window.h"
#include "../interface/WindowBase.h"
#include "../scenes/intro/IntroScene.h"
#include "BlendColourMap.h"
#include "Drawing.Screen.h"
#include "Drawing.Sprite.h"
#include "Drawing.String.h"
#include "Drawing.h"
#include "IDrawingEngine.h"
#include "InvalidationGrid.h"
#include "LightFX.h"
#include "Line.h"
#include "TTF.h"
#include "WeatherDrawer.h"

#include <algorithm>
#include <cassert>
#include <cstring>

using namespace OpenRCT2;
using namespace OpenRCT2::Drawing;
using namespace OpenRCT2::Ui;

X8WeatherDrawer::X8WeatherDrawer()
{
    _weatherPixels = new WeatherPixel[_weatherPixelsCapacity];
}

X8WeatherDrawer::~X8WeatherDrawer()
{
    delete[] _weatherPixels;
}

void X8WeatherDrawer::Draw(
    RenderTarget& rt, int32_t x, int32_t y, int32_t width, int32_t height, int32_t xStart, int32_t yStart,
    const uint8_t* weatherpattern)
{
    const uint8_t* pattern = weatherpattern;
    auto patternXSpace = *pattern++;
    auto patternYSpace = *pattern++;

    uint8_t patternStartXOffset = xStart % patternXSpace;
    uint8_t patternStartYOffset = yStart % patternYSpace;

    uint32_t pixelOffset = rt.LineStride() * y + x;
    uint8_t patternYPos = patternStartYOffset % patternYSpace;

    PaletteIndex* screenBits = rt.bits;

    // Stores the colours of changed pixels
    WeatherPixel* newPixels = &_weatherPixels[_weatherPixelsCount];
    for (; height != 0; height--)
    {
        auto patternX = pattern[patternYPos * 2];
        if (patternX != 0xFF)
        {
            if (_weatherPixelsCount < (_weatherPixelsCapacity - static_cast<uint32_t>(width)))
            {
                uint32_t finalPixelOffset = width + pixelOffset;

                uint32_t xPixelOffset = pixelOffset;
                xPixelOffset += (static_cast<uint8_t>(patternX - patternStartXOffset)) % patternXSpace;

                auto patternPixel = pattern[patternYPos * 2 + 1];
                for (; xPixelOffset < finalPixelOffset; xPixelOffset += patternXSpace)
                {
                    PaletteIndex current_pixel = screenBits[xPixelOffset];
                    screenBits[xPixelOffset] = static_cast<PaletteIndex>(patternPixel);
                    _weatherPixelsCount++;

                    // Store colour and position
                    *newPixels++ = { xPixelOffset, current_pixel };
                }
            }
        }

        pixelOffset += rt.LineStride();
        patternYPos++;
        patternYPos %= patternYSpace;
    }
}

void X8WeatherDrawer::Restore(RenderTarget& rt)
{
    if (_weatherPixelsCount > 0)
    {
        uint32_t numPixels = rt.LineStride() * rt.height;
        PaletteIndex* bits = rt.bits;
        for (uint32_t i = 0; i < _weatherPixelsCount; i++)
        {
            WeatherPixel weatherPixel = _weatherPixels[i];
            if (weatherPixel.Position >= numPixels)
            {
                // Pixel out of bounds, bail
                break;
            }

            bits[weatherPixel.Position] = weatherPixel.Colour;
        }
        _weatherPixelsCount = 0;
    }
}

#ifdef __WARN_SUGGEST_FINAL_METHODS__
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wsuggest-final-methods"
#endif

X8DrawingEngine::X8DrawingEngine([[maybe_unused]] IUiContext& uiContext)
{
    _drawingContext = new X8DrawingContext(this);
    _mainRT.DrawingEngine = this;
    LightFx::SetAvailable(true);
    _lastLightFXenabled = Config::Get().general.enableLightFx;
}

X8DrawingEngine::~X8DrawingEngine()
{
    delete _drawingContext;
    delete[] _bits;
}

void X8DrawingEngine::Initialise()
{
}

void X8DrawingEngine::Resize(uint32_t width, uint32_t height)
{
    uint32_t pitch = width;
    ConfigureBits(width, height, pitch);

    _drawingContext->BeginDraw();
    _drawingContext->Clear(_mainRT, PaletteIndex::pi10);
    _drawingContext->EndDraw();
}

void X8DrawingEngine::SetPalette([[maybe_unused]] const GamePalette& palette)
{
}

void X8DrawingEngine::SetVSync([[maybe_unused]] bool vsync)
{
    // Not applicable for this engine
}

void X8DrawingEngine::Invalidate(int32_t left, int32_t top, int32_t right, int32_t bottom)
{
    _invalidationGrid.invalidate(left, top, right, bottom);
}

void X8DrawingEngine::BeginDraw()
{
    if (!IntroIsPlaying())
    {
        // HACK we need to re-configure the bits if light fx has been enabled / disabled
        if (_lastLightFXenabled != Config::Get().general.enableLightFx)
        {
            Resize(_width, _height);
            GfxInvalidateScreen();
            _lastLightFXenabled = Config::Get().general.enableLightFx;
        }
        _weatherDrawer.Restore(_mainRT);
    }

    _drawingContext->BeginDraw();
}

void X8DrawingEngine::EndDraw()
{
    _drawingContext->EndDraw();
}

void X8DrawingEngine::PaintWindows()
{
    if (gPaintForceRedraw)
    {
        WindowUpdateAllViewports();
        WindowDrawAll(_mainRT, 0, 0, _width, _height);
    }
    else
    {
        // Redraw dirty regions before updating the viewports, otherwise
        // when viewports get panned, they copy dirty pixels
        { VITA_MEASURE(dirty1); DrawAllDirtyBlocks(); }
        { VITA_MEASURE(viewupd); WindowUpdateAllViewports(); }
        DrawAllDirtyBlocks();
    }
}

void X8DrawingEngine::PaintWeather()
{
    DrawWeather(_mainRT, &_weatherDrawer);
}

void X8DrawingEngine::CopyRect(int32_t x, int32_t y, int32_t width, int32_t height, int32_t dx, int32_t dy)
{
    if (dx == 0 && dy == 0)
        return;

    // Originally 0x00683359
    // Adjust for move off screen
    // NOTE: when zooming, there can be x, y, dx, dy combinations that go off the
    // screen; hence the checks. This code should ultimately not be called when
    // zooming because this function is specific to updating the screen on move
    int32_t lmargin = std::min(x - dx, 0);
    int32_t rmargin = std::min(static_cast<int32_t>(_width) - (x - dx + width), 0);
    int32_t tmargin = std::min(y - dy, 0);
    int32_t bmargin = std::min(static_cast<int32_t>(_height) - (y - dy + height), 0);
    x -= lmargin;
    y -= tmargin;
    width += lmargin + rmargin;
    height += tmargin + bmargin;

    int32_t stride = _mainRT.LineStride();
    PaletteIndex* to = _mainRT.bits + y * stride + x;
    PaletteIndex* from = _mainRT.bits + (y - dy) * stride + x - dx;

    if (dy > 0)
    {
        // If positive dy, reverse directions
        to += (height - 1) * stride;
        from += (height - 1) * stride;
        stride = -stride;
    }

    // Move bytes
    for (int32_t i = 0; i < height; i++)
    {
        memmove(to, from, width);
        to += stride;
        from += stride;
    }
}

std::string X8DrawingEngine::Screenshot()
{
    return ScreenshotDumpPNG(_mainRT);
}

IDrawingContext* X8DrawingEngine::GetDrawingContext()
{
    if (!_drawingContext->IsActive())
    {
        Guard::Fail("Drawing context is not active.");
        return nullptr;
    }
    return _drawingContext;
}

DrawingEngineFlags X8DrawingEngine::GetFlags()
{
    return { DrawingEngineFlag::dirtyOptimisations, DrawingEngineFlag::parallelDrawing };
}

void X8DrawingEngine::InvalidateImage([[maybe_unused]] uint32_t image)
{
    // Not applicable for this engine
}

RenderTarget* X8DrawingEngine::getRT()
{
    return &_mainRT;
}

void X8DrawingEngine::ConfigureBits(uint32_t width, uint32_t height, uint32_t pitch)
{
    size_t newBitsSize = pitch * height;
    PaletteIndex* newBits = new PaletteIndex[newBitsSize];
    if (_bits == nullptr)
    {
        std::fill_n(newBits, newBitsSize, PaletteIndex::transparent);
    }
    else
    {
        if (_pitch == pitch)
        {
            std::copy_n(_bits, std::min(_bitsSize, newBitsSize), newBits);
        }
        else
        {
            PaletteIndex* src = _bits;
            PaletteIndex* dst = newBits;

            uint32_t minWidth = std::min(_width, width);
            uint32_t minHeight = std::min(_height, height);
            for (uint32_t y = 0; y < minHeight; y++)
            {
                std::copy_n(src, minWidth, dst);
                if (pitch - minWidth > 0)
                {
                    std::fill_n(dst + minWidth, pitch - minWidth, PaletteIndex::transparent);
                }
                src += _pitch;
                dst += pitch;
            }
        }
        delete[] _bits;
    }

    _bits = newBits;
    _bitsSize = newBitsSize;
    _width = width;
    _height = height;
    _pitch = pitch;

    RenderTarget* rt = &_mainRT;
    rt->bits = _bits;
    rt->x = 0;
    rt->y = 0;
    rt->width = width;
    rt->height = height;
    rt->pitch = _pitch - width;

    ConfigureDirtyGrid();

    if (LightFx::IsAvailable())
    {
        LightFx::UpdateBuffers(*rt);
    }
}

void X8DrawingEngine::OnDrawDirtyBlock(int32_t, int32_t, int32_t, int32_t)
{
}

void X8DrawingEngine::ConfigureDirtyGrid()
{
#ifdef __vita__
    // As wide as the columns that the map is drawn in, see DrawDirtyBlocksByWindow
    const auto blockWidth = 1u << 5;
    const auto blockHeight = 1u << 6;
#else
    const auto blockWidth = 1u << 7;
    const auto blockHeight = 1u << 7;
#endif

    _invalidationGrid.reset(_width, _height, blockWidth, blockHeight);
}

#ifdef __vita__
/**
 * Draws the dirty blocks of the map in narrow columns and all at once, and every other window at most
 * once instead of once per dirty rectangle. The map takes most of the time: each column goes through
 * all tiles that could reach into it, whatever its height, and can be drawn on another core.
 * Returns false if the map does not fill the screen behind all windows.
 */
bool X8DrawingEngine::DrawDirtyBlocksByWindow()
{
    auto* mainWindow = WindowGetMain();
    if (mainWindow == nullptr || mainWindow->viewport == nullptr || !mainWindow->isVisible)
        return false;

    std::vector<WindowBase*> windows;
    bool possible = mainWindow->windowPos.x <= 0 && mainWindow->windowPos.y <= 0
        && mainWindow->width >= static_cast<int32_t>(_width) && mainWindow->height >= static_cast<int32_t>(_height);
    WindowVisitEach([&](WindowBase* w) {
        if (w == mainWindow)
            possible = possible && windows.empty();
        else if (w->isVisible)
            windows.push_back(w);
    });
    if (!possible)
        return false;

    const auto isTransparent = [](const WindowBase& w) { return w.flags.has(WindowFlag::transparent); };
    const auto overlap = [](const WindowBase& a, const WindowBase& b) {
        return a.windowPos.x < b.windowPos.x + b.width && b.windowPos.x < a.windowPos.x + a.width
            && a.windowPos.y < b.windowPos.y + b.height && b.windowPos.y < a.windowPos.y + a.height;
    };

    const int32_t columns = _invalidationGrid.getColumnCount();
    const int32_t rows = _invalidationGrid.getRowCount();
    const int32_t blockWidth = _invalidationGrid.getBlockWidth();
    const int32_t blockHeight = _invalidationGrid.getBlockHeight();
    const int32_t offsetX = _invalidationGrid.getOffsetX();
    const int32_t screenWidth = _width;
    const int32_t screenHeight = _height;
    // A copy, because windows may invalidate something while they are drawn
    static std::vector<uint8_t> dirty;
    dirty = _invalidationGrid.getBlocks();
    _invalidationGrid.clear();

    struct Blocks
    {
        int32_t left, top, right, bottom; // inclusive
    };
    const auto blocksOf = [&](const WindowBase& w) {
        return Blocks{ std::max(0, (w.windowPos.x + offsetX) / blockWidth), std::max(0, w.windowPos.y / blockHeight),
                       std::min(columns - 1, (w.windowPos.x + w.width - 1 + offsetX) / blockWidth),
                       std::min(rows - 1, (w.windowPos.y + w.height - 1) / blockHeight) };
    };

    const auto usedBlocksOf = [&](const WindowBase& w) {
        const auto area = blocksOf(w);
        Blocks used = { columns, rows, -1, -1 };
        for (int32_t y = area.top; y <= area.bottom; y++)
        {
            for (int32_t x = area.left; x <= area.right; x++)
            {
                if (dirty[y * columns + x] != 0)
                    used = { std::min(used.left, x), std::min(used.top, y), std::max(used.right, x), std::max(used.bottom, y) };
            }
        }
        return used;
    };

    // A transparent window has to be drawn exactly where everything below was drawn, so blocks get added until
    // each column of blocks in it is either completely dirty or not at all. If it overlaps other windows, it is
    // drawn completely or not at all, together with what is below.
    constexpr int32_t kMaxGap = 2;
    for (bool changed = true; changed;)
    {
        changed = false;
        for (int32_t x = 0; x < columns; x++)
        {
            // One high part is faster than two low ones with a small gap
            int32_t last = -1;
            for (int32_t y = 0; y < rows; y++)
            {
                if (dirty[y * columns + x] == 0)
                    continue;
                if (last >= 0 && y - last > 1 && y - last - 1 <= kMaxGap)
                {
                    for (int32_t gap = last + 1; gap < y; gap++)
                        dirty[gap * columns + x] = 1;
                }
                last = y;
            }
        }
        const auto markAll = [&](const Blocks& area) {
            for (int32_t y = area.top; y <= area.bottom; y++)
            {
                for (int32_t x = area.left; x <= area.right; x++)
                {
                    changed = changed || dirty[y * columns + x] == 0;
                    dirty[y * columns + x] = 1;
                }
            }
        };
        for (const auto* w : windows)
        {
            if (!isTransparent(*w))
                continue;
            const auto area = blocksOf(*w);
            bool isOverlapped = false;
            for (const auto* other : windows)
            {
                if (other == w || !overlap(*w, *other))
                    continue;
                isOverlapped = true;
                // The other one may be drawn in more places than the dirty blocks
                const auto used = usedBlocksOf(*other);
                if (std::max(used.left, area.left) <= std::min(used.right, area.right)
                    && std::max(used.top, area.top) <= std::min(used.bottom, area.bottom))
                    markAll(area);
            }
            if (isOverlapped)
            {
                if (usedBlocksOf(*w).right >= 0)
                    markAll(area);
                continue;
            }
            for (int32_t x = area.left; x <= area.right; x++)
            {
                for (int32_t y = area.top; y <= area.bottom; y++)
                {
                    if (dirty[y * columns + x] != 0)
                    {
                        markAll({ x, area.top, x, area.bottom });
                        break;
                    }
                }
            }
        }
    }

    // The map, without the windows in front of it
    ViewportBeginBatch();
    for (int32_t x = 0; x < columns; x++)
    {
        for (int32_t y = 0; y < rows; y++)
        {
            if (dirty[y * columns + x] == 0)
                continue;
            const int32_t top = y;
            while (y < rows && dirty[y * columns + x] != 0)
                y++;
            const int32_t left = std::max(0, x * blockWidth - offsetX);
            const int32_t right = std::min(screenWidth, (x + 1) * blockWidth - offsetX);
            const int32_t bottom = std::min(screenHeight, y * blockHeight);
            if (left >= right || top * blockHeight >= bottom)
                continue;
            OnDrawDirtyBlock(left, top * blockHeight, right, bottom);
            WindowDrawWithoutTransparent(_mainRT, *mainWindow, left, top * blockHeight, right, bottom);
        }
    }
    ViewportEndBatch();

    for (auto* w : windows)
    {
        const auto area = blocksOf(*w);
        if (area.top > area.bottom)
            continue; // outside of the screen
        const auto draw = [&](int32_t firstColumn, int32_t firstRow, int32_t lastColumn, int32_t lastRow) {
            const int32_t left = std::max({ 0, w->windowPos.x + 0, firstColumn * blockWidth - offsetX });
            const int32_t top = std::max({ 0, w->windowPos.y + 0, firstRow * blockHeight });
            const int32_t right = std::min({ screenWidth, w->windowPos.x + w->width, (lastColumn + 1) * blockWidth - offsetX });
            const int32_t bottom = std::min({ screenHeight, w->windowPos.y + w->height, (lastRow + 1) * blockHeight });
            if (left < right && top < bottom)
                WindowDrawWithoutTransparent(_mainRT, *w, left, top, right, bottom);
        };

        if (isTransparent(*w))
        {
            for (int32_t x = area.left; x <= area.right; x++)
            {
                const int32_t first = x;
                while (x <= area.right && dirty[area.top * columns + x] != 0)
                    x++;
                if (x > first)
                    draw(first, area.top, x - 1, area.bottom);
            }
            continue;
        }

        const auto used = usedBlocksOf(*w);
        if (used.right >= 0)
            draw(used.left, used.top, used.right, used.bottom);
    }
    return true;
}
#endif

void X8DrawingEngine::DrawAllDirtyBlocks()
{
#ifdef __vita__
    if (!_invalidationGrid.isAnyDirty())
        return;
    const bool drawn = DrawDirtyBlocksByWindow();
    if (!drawn)
    {
        _invalidationGrid.traverseDirtyCells([this](int32_t left, int32_t top, int32_t right, int32_t bottom) {
            DrawDirtyBlocks(left, top, right, bottom);
        });
    }
    // Blocks that match the columns of the map are drawn with one column instead of two
    if (const auto* mainWindow = WindowGetMain(); mainWindow != nullptr && mainWindow->viewport != nullptr
        && !_invalidationGrid.isAnyDirty())
    {
        const auto& viewport = *mainWindow->viewport;
        const int32_t blockWidth = _invalidationGrid.getBlockWidth();
        _invalidationGrid.setOffsetX(
            (viewport.zoom.ApplyInversedTo(viewport.viewPos.x) - viewport.pos.x) & (blockWidth - 1));
    }
    return;
#endif
    _invalidationGrid.traverseDirtyCells([this](int32_t left, int32_t top, int32_t right, int32_t bottom) {
        // Draw region
        DrawDirtyBlocks(left, top, right, bottom);
    });
}

void X8DrawingEngine::DrawDirtyBlocks(int32_t left, int32_t top, int32_t right, int32_t bottom)
{
    // Draw region
    OnDrawDirtyBlock(left, top, right, bottom);
    WindowDrawAll(_mainRT, left, top, right, bottom);
}

#ifdef __WARN_SUGGEST_FINAL_METHODS__
    #pragma GCC diagnostic pop
#endif

X8DrawingContext::X8DrawingContext(X8DrawingEngine* engine)
{
    _engine = engine;
}

void X8DrawingContext::Clear(RenderTarget& rt, PaletteIndex paletteIndex)
{
    Guard::Assert(_isDrawing == true);

    int32_t w = rt.width;
    int32_t h = rt.height;
    PaletteIndex* ptr = rt.bits;

    for (int32_t y = 0; y < h; y++)
    {
        std::fill_n(ptr, w, paletteIndex);
        ptr += w + rt.pitch;
    }
}

void X8DrawingContext::FillRect(
    RenderTarget& rt, PaletteIndex paletteIndex, int32_t left, int32_t top, int32_t right, int32_t bottom, bool crossHatch)
{
    Guard::Assert(_isDrawing == true);

    assert(rt.zoom_level == ZoomLevel{ 0 });
    if (left > right)
        return;
    if (top > bottom)
        return;
    if (rt.x > right)
        return;
    if (left >= rt.x + rt.width)
        return;
    if (bottom < rt.y)
        return;
    if (top >= rt.y + rt.height)
        return;

    uint16_t crosskPattern = 0;

    int32_t startX = left - rt.x;
    if (startX < 0)
    {
        crosskPattern ^= startX;
        startX = 0;
    }

    int32_t endX = right - rt.x + 1;
    if (endX > rt.width)
    {
        endX = rt.width;
    }

    int32_t startY = top - rt.y;
    if (startY < 0)
    {
        crosskPattern ^= startY;
        startY = 0;
    }

    int32_t endY = bottom - rt.y + 1;
    if (endY > rt.height)
    {
        endY = rt.height;
    }

    int32_t width = endX - startX;
    int32_t height = endY - startY;

    if (crossHatch)
    {
        // Cross hatching
        PaletteIndex* dst = startY * rt.LineStride() + startX + rt.bits;
        for (int32_t i = 0; i < height; i++)
        {
            PaletteIndex* nextdst = dst + rt.LineStride();
            uint32_t p = Numerics::ror32(crosskPattern, 1);
            p = (p & 0xFFFF0000) | width;

            // Fill every other pixel with the colour
            for (; (p & 0xFFFF) != 0; p--)
            {
                p = p ^ 0x80000000;
                if (p & 0x80000000)
                {
                    *dst = paletteIndex;
                }
                dst++;
            }
            crosskPattern ^= 1;
            dst = nextdst;
        }
    }
    else
    {
        PaletteIndex* dst = startY * rt.LineStride() + startX + rt.bits;
        for (int32_t i = 0; i < height; i++)
        {
            std::fill_n(dst, width, paletteIndex);
            dst += rt.LineStride();
        }
    }
}

void X8DrawingContext::FilterRect(
    RenderTarget& rt, FilterPaletteID palette, int32_t left, int32_t top, int32_t right, int32_t bottom)
{
    Guard::Assert(_isDrawing == true);

    if (left > right)
        return;
    if (top > bottom)
        return;
    if (rt.x > right)
        return;
    if (left >= rt.x + rt.width)
        return;
    if (bottom < rt.y)
        return;
    if (top >= rt.y + rt.height)
        return;

    int32_t startX = left - rt.x;
    if (startX < 0)
    {
        startX = 0;
    }

    int32_t endX = right - rt.x + 1;
    if (endX > rt.width)
    {
        endX = rt.width;
    }

    int32_t startY = top - rt.y;
    if (startY < 0)
    {
        startY = 0;
    }

    int32_t endY = bottom - rt.y + 1;
    if (endY > rt.height)
    {
        endY = rt.height;
    }

    int32_t width = endX - startX;
    int32_t height = endY - startY;

    PaletteIndex* dst = reinterpret_cast<PaletteIndex*>(rt.bits + (startY * rt.LineStride() + startX));

    // Find colour in colour table?
    auto paletteMap = GetPaletteMapForColour(palette);
    if (paletteMap.has_value())
    {
        const auto& paletteEntries = paletteMap.value();
        const int32_t scaled_width = width;
        const int32_t step = rt.LineStride();

        // Fill the rectangle with the colours from the colour table
        auto c = height;
        for (int32_t i = 0; i < c; i++)
        {
            PaletteIndex* nextdst = dst + step * i;
            for (int32_t j = 0; j < scaled_width; j++)
            {
                auto index = *(nextdst + j);
                *(nextdst + j) = paletteEntries[EnumValue(index)];
            }
        }
    }
}

void X8DrawingContext::DrawLine(RenderTarget& rt, PaletteIndex colour, const ScreenLine& line)
{
    Guard::Assert(_isDrawing == true);

    GfxDrawLineSoftware(rt, line, colour);
}

void X8DrawingContext::DrawSprite(RenderTarget& rt, const ImageId imageId, int32_t x, int32_t y)
{
    Guard::Assert(_isDrawing == true);

    GfxDrawSpriteSoftware(rt, imageId, { x, y });
}

void X8DrawingContext::DrawSpriteRawMasked(
    RenderTarget& rt, int32_t x, int32_t y, const ImageId maskImage, const ImageId colourImage)
{
    Guard::Assert(_isDrawing == true);

    GfxDrawSpriteRawMaskedSoftware(rt, { x, y }, maskImage, colourImage);
}

void X8DrawingContext::DrawSpriteSolid(RenderTarget& rt, const ImageId image, int32_t x, int32_t y, PaletteIndex colour)
{
    Guard::Assert(_isDrawing == true);

    PaletteIndex palette[256];
    std::fill_n(palette, sizeof(palette), colour);
    palette[0] = PaletteIndex::transparent;

    const auto spriteCoords = ScreenCoordsXY{ x, y };
    GfxDrawSpritePaletteSetSoftware(rt, ImageId(image.GetIndex(), Colour::black), spriteCoords, PaletteMap(palette));
}

void X8DrawingContext::DrawGlyph(RenderTarget& rt, const ImageId image, int32_t x, int32_t y, const PaletteMap& paletteMap)
{
    Guard::Assert(_isDrawing == true);

    GfxDrawSpritePaletteSetSoftware(rt, image, { x, y }, paletteMap);
}

#ifndef DISABLE_TTF
template<bool TUseHinting>
static void DrawTTFBitmapInternal(
    RenderTarget& rt, PaletteIndex colour, TTFSurface* surface, int32_t x, int32_t y, uint8_t hintingThreshold)
{
    assert(rt.zoom_level == ZoomLevel{ 0 });
    const int32_t surfaceWidth = surface->w;
    int32_t width = surfaceWidth;
    int32_t height = surface->h;

    const int32_t overflowX = (rt.x + rt.width) - (x + width);
    const int32_t overflowY = (rt.y + rt.height) - (y + height);
    if (overflowX < 0)
        width += overflowX;
    if (overflowY < 0)
        height += overflowY;
    int32_t skipX = x - rt.x;
    int32_t skipY = y - rt.y;

    auto src = static_cast<const uint8_t*>(surface->pixels);
    PaletteIndex* dst = reinterpret_cast<PaletteIndex*>(rt.bits);

    if (skipX < 0)
    {
        width += skipX;
        src += -skipX;
        skipX = 0;
    }
    if (skipY < 0)
    {
        height += skipY;
        src += (-skipY * surfaceWidth);
        skipY = 0;
    }

    dst += skipX;
    dst += skipY * rt.LineStride();

    const int32_t srcScanSkip = surfaceWidth - width;
    const int32_t dstScanSkip = rt.LineStride() - width;
    for (int32_t yy = 0; yy < height; yy++)
    {
        for (int32_t xx = 0; xx < width; xx++)
        {
            if (*src != 0)
            {
                if constexpr (TUseHinting)
                {
                    if (*src > 180)
                    {
                        // Centre of the glyph: use full colour.
                        *dst = colour;
                    }
                    else if (*src > hintingThreshold)
                    {
                        *dst = BlendColours(colour, *dst);
                    }
                }
                else
                {
                    *dst = colour;
                }
            }
            src++;
            dst++;
        }
        src += srcScanSkip;
        dst += dstScanSkip;
    }
}
#endif // DISABLE_TTF

void X8DrawingContext::DrawTTFBitmap(
    RenderTarget& rt, const TextDrawInfo& info, TTFSurface* surface, int32_t x, int32_t y, uint8_t hintingThreshold)
{
#ifndef DISABLE_TTF
    const auto fgColor = info.palette.fill;
    const auto bgColor = info.palette.shadowOutline;

    if (info.colourFlags.has(ColourFlag::withOutline))
    {
        DrawTTFBitmapInternal<false>(rt, bgColor, surface, x + 1, y, 0);
        DrawTTFBitmapInternal<false>(rt, bgColor, surface, x - 1, y, 0);
        DrawTTFBitmapInternal<false>(rt, bgColor, surface, x, y + 1, 0);
        DrawTTFBitmapInternal<false>(rt, bgColor, surface, x, y - 1, 0);
    }
    if (info.colourFlags.has(ColourFlag::inset))
    {
        DrawTTFBitmapInternal<false>(rt, bgColor, surface, x + 1, y + 1, 0);
    }

    if (hintingThreshold > 0)
        DrawTTFBitmapInternal<true>(rt, fgColor, surface, x, y, hintingThreshold);
    else
        DrawTTFBitmapInternal<false>(rt, fgColor, surface, x, y, 0);
#endif // DISABLE_TTF
}

void X8DrawingContext::BeginDraw()
{
    Guard::Assert(_isDrawing == false);

    _isDrawing = true;
}

void X8DrawingContext::EndDraw()
{
    Guard::Assert(_isDrawing == true);

    _isDrawing = false;
}
