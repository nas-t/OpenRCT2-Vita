/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "DrawingEngineFactory.hpp"

#include <SDL_hints.h>
#include <SDL_render.h>
#include <SDL_version.h>
#include <cmath>
#include <cstring>
#include <memory>
#include <openrct2/Diagnostic.h>
#include <openrct2/Game.h>
#include <openrct2/config/Config.h>
#include <openrct2/core/Guard.hpp>
#include <openrct2/drawing/IDrawingEngine.h>
#include <openrct2/drawing/LightFX.h>
#include <openrct2/drawing/X8DrawingEngine.h>
#include <openrct2/interface/Window.h>
#include <openrct2/paint/Paint.h>
#include <openrct2/platform/VitaStats.h>
#include <openrct2/ui/UiContext.h>
#include <vector>

#ifdef __vita__
    #include "../../CursorData.h"
    #include "../../input/VitaInput.h"

    #include <openrct2/core/JobPool.h>
    #include <openrct2/interface/Cursors.h>
#endif

using namespace OpenRCT2;
using namespace OpenRCT2::Drawing;
using namespace OpenRCT2::Ui;

#ifdef __vita__
// These two are system cursors on other platforms. '#' is black and '.' is white.
static constexpr const char* kArrowCursor[] = {
    "#               ", "##              ", "#.#             ", "#..#            ", "#...#           ", "#....#          ",
    "#.....#         ", "#......#        ", "#.......#       ", "#........#      ", "#.........#     ", "#..........#    ",
    "#......#####    ", "#...#..#        ", "#..# #..#       ", "#.#  #..#       ", "##    #..#      ", "#     #..#      ",
    "       ##       ",
};
static constexpr const char* kHandCursor[] = {
    "     ##         ", "    #..#        ", "    #..#        ", "    #..#        ", "    #..#        ", "    #..###      ",
    "    #..#..###   ", "    #..#..#..## ", "    #..#..#..#.#", " ## #..#..#..#.#", "#..##........#.#", "#...#..........#",
    " #..#..........#", "  #.#..........#", "  #............#", "   #...........#", "   #..........# ", "    #.........# ",
    "    #........#  ", "    ##########  ",
};
#endif

class HardwareDisplayDrawingEngine final : public X8DrawingEngine
{
private:
    constexpr static uint32_t kDirtyVisualTime = 40;
    constexpr static uint32_t kDirtyRegionAlpha = 100;

    IUiContext& _uiContext;
    SDL_Window* _window = nullptr;
    SDL_Renderer* _sdlRenderer = nullptr;
    SDL_Texture* _screenTexture = nullptr;
    SDL_Texture* _scaledScreenTexture = nullptr;
    SDL_PixelFormat* _screenTextureFormat = nullptr;
    uint32_t _paletteHWMapped[256] = { 0 };
    uint32_t _lightPaletteHWMapped[256] = { 0 };

    bool _useVsync = true;

    std::vector<uint32_t> _dirtyVisualsTime;

    bool smoothNN = false;

#ifdef __vita__
    SDL_Texture* _cursorTextures[EnumValue(CursorID::count)]{};
    SDL_Texture* _textures[2]{};
    int32_t _ready{}; // the texture with the last complete picture
    bool _converting{};
    std::vector<PaletteIndex> _frame;
    uint32_t _framePalette[256];
    JobPool _convertJobs{ 1 };
#endif

public:
    explicit HardwareDisplayDrawingEngine(IUiContext& uiContext)
        : X8DrawingEngine(uiContext)
        , _uiContext(uiContext)
    {
        _window = static_cast<SDL_Window*>(_uiContext.GetWindow());
    }

    ~HardwareDisplayDrawingEngine() override
    {
        if (_screenTexture != nullptr)
        {
            SDL_DestroyTexture(_screenTexture);
        }
        if (_scaledScreenTexture != nullptr)
        {
            SDL_DestroyTexture(_scaledScreenTexture);
        }
#ifdef __vita__
        DestroyTextures();
        for (auto* texture : _cursorTextures)
        {
            if (texture != nullptr)
                SDL_DestroyTexture(texture);
        }
#endif
        SDL_FreeFormat(_screenTextureFormat);
        SDL_DestroyRenderer(_sdlRenderer);
    }

    void Initialise() override
    {
        _sdlRenderer = SDL_CreateRenderer(_window, -1, SDL_RENDERER_ACCELERATED | (_useVsync ? SDL_RENDERER_PRESENTVSYNC : 0));
    }

    void SetVSync(bool vsync) override
    {
        if (_useVsync != vsync)
        {
            _useVsync = vsync;
#if SDL_VERSION_ATLEAST(2, 0, 18)
            SDL_RenderSetVSync(_sdlRenderer, vsync ? 1 : 0);
#else
            SDL_DestroyRenderer(_sdlRenderer);
            _screenTexture = nullptr;
            _scaledScreenTexture = nullptr;
            Initialise();
            Resize(_uiContext->GetWidth(), _uiContext->GetHeight());
#endif
        }
    }

    void Resize(uint32_t width, uint32_t height) override
    {
        if (width == 0 || height == 0)
        {
            return;
        }

        if (_screenTexture != nullptr)
        {
            SDL_DestroyTexture(_screenTexture);
        }
        SDL_FreeFormat(_screenTextureFormat);

        SDL_RendererInfo rendererInfo = {};
        int32_t result = SDL_GetRendererInfo(_sdlRenderer, &rendererInfo);
        if (result < 0)
        {
            LOG_WARNING("HWDisplayDrawingEngine::Resize error: %s", SDL_GetError());
            return;
        }
        uint32_t pixelFormat = SDL_PIXELFORMAT_UNKNOWN;
        for (uint32_t i = 0; i < rendererInfo.num_texture_formats; i++)
        {
            uint32_t format = rendererInfo.texture_formats[i];
            if (!SDL_ISPIXELFORMAT_FOURCC(format) && !SDL_ISPIXELFORMAT_INDEXED(format)
                && (pixelFormat == SDL_PIXELFORMAT_UNKNOWN || SDL_BYTESPERPIXEL(format) < SDL_BYTESPERPIXEL(pixelFormat)))
            {
                pixelFormat = format;
            }
        }

#ifdef __vita__
        // The smallest format would have 16 bits, but the pixels are written with 32.
        pixelFormat = SDL_PIXELFORMAT_ABGR8888;
#endif

        ScaleQuality scaleQuality = GetContext()->GetUiContext().GetScaleQuality();
        if (scaleQuality == ScaleQuality::smoothNearestNeighbour)
        {
            scaleQuality = ScaleQuality::linear;
            smoothNN = true;
        }
        else
        {
            smoothNN = false;
        }

        if (smoothNN)
        {
            if (_scaledScreenTexture != nullptr)
            {
                SDL_DestroyTexture(_scaledScreenTexture);
            }

            char scaleQualityBuffer[4];
            snprintf(scaleQualityBuffer, sizeof(scaleQualityBuffer), "%d", static_cast<int32_t>(scaleQuality));
            SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");

            _screenTexture = SDL_CreateTexture(_sdlRenderer, pixelFormat, SDL_TEXTUREACCESS_STREAMING, width, height);
            Guard::Assert(
                _screenTexture != nullptr, "Failed to create unscaled screen texture (%ux%u, pixelFormat = %u): %s", width,
                height, pixelFormat, SDL_GetError());

            SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, scaleQualityBuffer);

            uint32_t scale = std::ceil(Config::Get().general.windowScale);
            _scaledScreenTexture = SDL_CreateTexture(
                _sdlRenderer, pixelFormat, SDL_TEXTUREACCESS_TARGET, width * scale, height * scale);

            Guard::Assert(
                _scaledScreenTexture != nullptr,
                "Failed to create scaled screen texture (%ux%u, scale = %u, pixelFormat = %u): %s", width, height, scale,
                pixelFormat, SDL_GetError());
        }
        else
        {
            _screenTexture = SDL_CreateTexture(_sdlRenderer, pixelFormat, SDL_TEXTUREACCESS_STREAMING, width, height);
            Guard::Assert(
                _screenTexture != nullptr, "Failed to create screen texture (%ux%u, pixelFormat = %u): %s", width, height,
                pixelFormat, SDL_GetError());
        }

        uint32_t format;
        SDL_QueryTexture(_screenTexture, &format, nullptr, nullptr, nullptr);
        _screenTextureFormat = SDL_AllocFormat(format);

#ifdef __vita__
        DestroyTextures();
        for (auto*& texture : _textures)
        {
            texture = SDL_CreateTexture(_sdlRenderer, pixelFormat, SDL_TEXTUREACCESS_STREAMING, width, height);
            Guard::Assert(texture != nullptr, "Failed to create screen texture: %s", SDL_GetError());
        }
#endif

        X8DrawingEngine::Resize(width, height);
    }

    void SetPalette(const GamePalette& palette) override
    {
        if (_screenTextureFormat != nullptr)
        {
            for (int32_t i = 0; i < 256; i++)
            {
                _paletteHWMapped[i] = SDL_MapRGB(_screenTextureFormat, palette[i].red, palette[i].green, palette[i].blue);
            }

            if (Config::Get().general.enableLightFx)
            {
                auto& lightPalette = LightFx::GetPalette();
                for (int32_t i = 0; i < 256; i++)
                {
                    const auto& src = lightPalette[i];
                    _lightPaletteHWMapped[i] = SDL_MapRGBA(_screenTextureFormat, src.red, src.green, src.blue, src.alpha);
                }
            }
        }
    }

    void BeginDraw() override
    {
        X8DrawingEngine::BeginDraw();
    }

    void EndDraw() override
    {
        X8DrawingEngine::EndDraw();

        Display();
    }

protected:
    void OnDrawDirtyBlock(int32_t left, int32_t top, int32_t right, int32_t bottom) override
    {
        if (gShowDirtyVisuals)
        {
            const auto columns = ((right - left) + (_invalidationGrid.getBlockWidth() - 1)) / _invalidationGrid.getBlockWidth();
            const auto rows = ((bottom - top) + (_invalidationGrid.getBlockHeight() - 1)) / _invalidationGrid.getBlockHeight();
            const auto firstRow = top / _invalidationGrid.getBlockHeight();
            const auto firstColumn = left / _invalidationGrid.getBlockWidth();

            for (uint32_t y = 0; y < rows; y++)
            {
                for (uint32_t x = 0; x < columns; x++)
                {
                    SetDirtyVisualTime(firstColumn + x, firstRow + y, gCurrentRealTimeTicks + kDirtyVisualTime);
                }
            }
        }
    }

private:
    void Display()
    {
        VITA_MEASURE(present);
        auto* viewport = WindowGetViewport(WindowGetMain());
        auto* shownTexture = _screenTexture;

        if (Config::Get().general.enableLightFx && viewport != nullptr)
        {
            void* pixels;
            int32_t pitch;
            if (SDL_LockTexture(_screenTexture, nullptr, &pixels, &pitch) == 0)
            {
                LightFx::RenderToTexture(
                    *viewport, pixels, pitch, _bits, _width, _height, _paletteHWMapped, _lightPaletteHWMapped);
                SDL_UnlockTexture(_screenTexture);
            }
        }
        else
        {
#ifdef __vita__
            FinishConversion();
            shownTexture = _textures[_ready];
#else
            CopyBitsToTexture(
                _screenTexture, _bits, static_cast<int32_t>(_width), static_cast<int32_t>(_height), _paletteHWMapped);
#endif
        }
        if (smoothNN)
        {
            SDL_SetRenderTarget(_sdlRenderer, _scaledScreenTexture);
            SDL_RenderCopy(_sdlRenderer, _screenTexture, nullptr, nullptr);

            SDL_SetRenderTarget(_sdlRenderer, nullptr);
            SDL_RenderCopy(_sdlRenderer, _scaledScreenTexture, nullptr, nullptr);
        }
        else
        {
            SDL_RenderCopy(_sdlRenderer, shownTexture, nullptr, nullptr);
        }

        if (gShowDirtyVisuals)
        {
            RenderDirtyVisuals();
        }

#ifdef __vita__
        DrawCursor();
#endif

        SDL_RenderPresent(_sdlRenderer);

#ifdef __vita__
        if (shownTexture != _screenTexture)
            StartConversion();
#endif
    }

#ifdef __vita__
    // Drawn as a separate layer, so moving it does not redraw anything of the game.
    void DrawCursor()
    {
        if (!VitaInput::ShouldDrawCursor())
            return;

        const auto id = _uiContext.GetCursor();
        const bool isArrow = id == CursorID::arrow;
        const bool isHand = id == CursorID::handPoint;
        const auto* cursor = id < CursorID::count ? getCursorData(id) : nullptr;
        if (cursor == nullptr && !isArrow && !isHand)
            return;

        constexpr int32_t kSize = kCursorBitWidth;
        auto*& texture = _cursorTextures[EnumValue(id)];
        if (texture == nullptr)
        {
            uint32_t pixels[kSize * kSize]{};
            const auto drawText = [&pixels](const auto& lines) {
                int32_t y = 0;
                for (const char* line : lines)
                {
                    for (int32_t x = 0; line[x] != '\0'; x++)
                        pixels[y * kSize + x] = line[x] == '#' ? 0xFF000000 : (line[x] == '.' ? 0xFFFFFFFF : 0);
                    y++;
                }
            };
            if (isArrow)
                drawText(kArrowCursor);
            else if (isHand)
                drawText(kHandCursor);
            else
            {
                for (int32_t i = 0; i < kSize * kSize; i++)
                {
                    const auto bit = 0x80 >> (i % 8);
                    const bool black = cursor->Data[i / 8] & bit;
                    const bool opaque = cursor->Mask[i / 8] & bit;
                    pixels[i] = black ? 0xFF000000 : (opaque ? 0xFFFFFFFF : 0);
                }
            }
            texture = SDL_CreateTexture(_sdlRenderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, kSize, kSize);
            if (texture == nullptr)
                return;
            SDL_UpdateTexture(texture, nullptr, pixels, kSize * 4);
            SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
        }

        const auto position = _uiContext.GetCursorPosition();
        const ScreenCoordsXY hotSpot = isArrow ? ScreenCoordsXY{ 0, 0 }
            : isHand                           ? ScreenCoordsXY{ 5, 0 }
                                               : ScreenCoordsXY{ cursor->HotSpot.X, cursor->HotSpot.Y };
        const SDL_Rect target{ position.x - hotSpot.x, position.y - hotSpot.y, kSize, kSize };
        SDL_RenderCopy(_sdlRenderer, texture, nullptr, &target);
    }
#endif

#ifdef __vita__
    // Converting the pixels takes 8 ms, because writing to a texture is slow. Another core does that while
    // the game calculates the next frame, so the picture is shown one frame later.
    void StartConversion()
    {
        const size_t size = static_cast<size_t>(_width) * _height;
        _frame.resize(size);
        std::memcpy(_frame.data(), _bits, size);
        std::memcpy(_framePalette, _paletteHWMapped, sizeof(_framePalette));

        const int32_t next = 1 - _ready;
        void* pixels;
        int32_t pitch;
        if (SDL_LockTexture(_textures[next], nullptr, &pixels, &pitch) != 0)
            return;
        _converting = true;
        _convertJobs.AddTask([this, pixels, pitch]() {
            VITA_MEASURE(convert);
            ConvertLines(
                pixels, pitch, _frame.data(), static_cast<int32_t>(_width), 0, static_cast<int32_t>(_height), _framePalette);
        });
    }

    void FinishConversion()
    {
        if (!_converting)
            return;
        _convertJobs.Join();
        _converting = false;
        _ready = 1 - _ready;
        SDL_UnlockTexture(_textures[_ready]);
    }

    void DestroyTextures()
    {
        FinishConversion();
        for (auto*& texture : _textures)
        {
            if (texture != nullptr)
                SDL_DestroyTexture(texture);
            texture = nullptr;
        }
    }

    static void ConvertLines(
        void* pixels, int32_t pitch, const PaletteIndex* src, int32_t width, int32_t top, int32_t bottom, const uint32_t* palette)
    {
        for (int32_t y = top; y < bottom; y++)
        {
            const auto* line = reinterpret_cast<const uint8_t*>(src) + y * width;
            auto* target = reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(pixels) + y * pitch);
            int32_t x = 0;
            for (; x + 4 <= width; x += 4)
            {
                uint32_t four;
                std::memcpy(&four, line + x, 4);
                target[x] = palette[four & 0xFF];
                target[x + 1] = palette[(four >> 8) & 0xFF];
                target[x + 2] = palette[(four >> 16) & 0xFF];
                target[x + 3] = palette[four >> 24];
            }
            for (; x < width; x++)
                target[x] = palette[line[x]];
        }
    }
#endif

    void CopyBitsToTexture(SDL_Texture* texture, PaletteIndex* src, int32_t width, int32_t height, const uint32_t* palette)
    {
        void* pixels;
        int32_t pitch;
        if (SDL_LockTexture(texture, nullptr, &pixels, &pitch) == 0)
        {
            assert(pitch == width * 4);

            uint32_t* dst = static_cast<uint32_t*>(pixels);
            for (int32_t i = width * height; i > 0; i--)
            {
                *dst++ = palette[EnumValue(*src++)];
            }

            SDL_UnlockTexture(texture);
        }
    }

    uint32_t GetDirtyVisualTime(uint32_t x, uint32_t y)
    {
        uint32_t result = 0;
        uint32_t i = y * _invalidationGrid.getColumnCount() + x;
        if (_dirtyVisualsTime.size() > i)
        {
            result = _dirtyVisualsTime[i];
        }
        return result;
    }

    void SetDirtyVisualTime(uint32_t x, uint32_t y, uint32_t value)
    {
        const auto rows = _invalidationGrid.getRowCount();
        const auto columns = _invalidationGrid.getColumnCount();

        _dirtyVisualsTime.resize(rows * columns);

        uint32_t i = y * _invalidationGrid.getColumnCount() + x;
        if (_dirtyVisualsTime.size() > i)
        {
            _dirtyVisualsTime[i] = value;
        }
    }

    void RenderDirtyVisuals()
    {
        int windowX, windowY, renderX, renderY;
        SDL_GetWindowSize(_window, &windowX, &windowY);
        SDL_GetRendererOutputSize(_sdlRenderer, &renderX, &renderY);

        float scaleX = Config::Get().general.windowScale * renderX / static_cast<float>(windowX);
        float scaleY = Config::Get().general.windowScale * renderY / static_cast<float>(windowY);

        SDL_SetRenderDrawBlendMode(_sdlRenderer, SDL_BLENDMODE_BLEND);
        for (uint32_t y = 0; y < _invalidationGrid.getRowCount(); y++)
        {
            for (uint32_t x = 0; x < _invalidationGrid.getColumnCount(); x++)
            {
                const auto timeEnd = GetDirtyVisualTime(x, y);
                const auto timeLeft = gCurrentRealTimeTicks < timeEnd ? timeEnd - gCurrentRealTimeTicks : 0;
                if (timeLeft > 0)
                {
                    uint8_t alpha = timeLeft * kDirtyRegionAlpha / kDirtyVisualTime;
                    SDL_Rect ddRect;
                    ddRect.x = static_cast<int32_t>(x * _invalidationGrid.getBlockWidth() * scaleX);
                    ddRect.y = static_cast<int32_t>(y * _invalidationGrid.getBlockHeight() * scaleY);
                    ddRect.w = static_cast<int32_t>(_invalidationGrid.getBlockWidth() * scaleX);
                    ddRect.h = static_cast<int32_t>(_invalidationGrid.getBlockHeight() * scaleY);

                    SDL_SetRenderDrawColor(_sdlRenderer, 255, 255, 255, alpha);
                    SDL_RenderFillRect(_sdlRenderer, &ddRect);
                }
            }
        }
    }
};

std::unique_ptr<IDrawingEngine> Ui::CreateHardwareDisplayDrawingEngine(IUiContext& uiContext)
{
    return std::make_unique<HardwareDisplayDrawingEngine>(uiContext);
}
