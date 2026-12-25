/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#ifdef __vita__

    #include "../../input/VitaInput.h"
    #include "DrawingEngineFactory.hpp"
    #include "VitaCursor.h"

    #include <algorithm>
    #include <array>
    #include <atomic>
    #include <cstdlib>
    #include <cstring>
    #include <memory>
    #include <mutex>
    #include <openrct2/Diagnostic.h>
    #include <openrct2/SpriteIds.h>
    #include <openrct2/config/Config.h>
    #include <openrct2/core/File.h>
    #include <openrct2/drawing/BlendColourMap.h>
    #include <openrct2/drawing/Drawing.Screen.h>
    #include <openrct2/drawing/Drawing.Sprite.h>
    #include <openrct2/drawing/Drawing.String.h>
    #include <openrct2/drawing/Drawing.h>
    #include <openrct2/drawing/FilterPaletteIds.h>
    #include <openrct2/drawing/LightFX.h>
    #include <openrct2/drawing/PaletteMap.h>
    #include <openrct2/drawing/TTF.h>
    #include <openrct2/drawing/X8DrawingEngine.h>
    #include <openrct2/interface/ColourWithFlags.h>
    #include <openrct2/interface/Screenshot.h>
    #include <openrct2/interface/Viewport.h>
    #include <openrct2/interface/Window.h>
    #include <openrct2/platform/VitaStats.h>
    #include <openrct2/ui/UiContext.h>
    #include <openrct2/world/Weather.h>
    #include <psp2/appmgr.h>
    #include <psp2/io/stat.h>
    #include <psp2/kernel/processmgr.h>
    #include <stdexcept>
    #include <string>
    #include <unordered_map>
    #include <vector>

    // Its names of types and macros must not reach the headers of the game.
    #include <vitaGL.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Drawing;
using namespace OpenRCT2::Ui;

/**
 * The OpenGL renderer for vitaGL. The one for PCs needs OpenGL 3.3: texture arrays, integer textures and
 * several passes for everything transparent. The GPU of the Vita can do something better for the last one:
 * a shader can read the pixel that it replaces.
 *
 * The picture consists of palette indices, like that of the software renderer, and stays in a texture
 * between the frames, so that only the changed parts have to be drawn. The drawing functions, which may run
 * on several threads, only collect commands. Flush() draws them:
 *  - Everything opaque, sorted by shader, the front first. The depth buffer keeps the order.
 *  - Then everything transparent, from back to front.
 */
namespace
{
    constexpr int32_t kAtlasSize = 4096; // 16 MB of video memory for each
    constexpr int32_t kMaxAtlases = 4;
    constexpr int32_t kPaletteRows = 512; // 256 for remapping and glass, 256 for blending two colours
    constexpr int32_t kBlendRow = 256;
    constexpr int32_t kUnits = 8;     // texture coordinates are stored in 1/8 pixel
    constexpr int32_t kUnitBias = 64; // so that they are never negative
    constexpr size_t kMaxCommands = 32000;
    constexpr size_t kQuadsPerDraw = 16383; // 16 bit indices
    constexpr int32_t kMaxThreads = 8;

    enum class Kind : uint8_t
    {
        // opaque
        plain,
        remap,
        mask,
        hatch,
        // transparent
        filter,
        blendText,
        count,
    };
    constexpr bool IsOpaque(Kind kind)
    {
        return kind < Kind::filter;
    }

    struct TexturePosition
    {
        uint16_t x = 0, y = 0;
        uint8_t atlas = 0;
    };

    struct Command
    {
        int16_t left, top, right, bottom;
        uint16_t u, v;         // of the left top corner, in units
        uint16_t maskU, maskV; // the same for the mask
        uint16_t uvWidth, uvHeight;
        uint8_t values[4];
        Kind kind;
        uint8_t atlas, maskAtlas;
    };

    // The position (attribute 0) has to lie behind the texture coordinates (attribute 1): otherwise vitaGL reads
    // all of them from one stream, and the offsets in the buffer only have 16 bits there.
    struct Vertex
    {
        uint16_t u, v;
        uint16_t maskU, maskV;
        uint8_t values[4];
        int16_t x, y, order, unused;
    };
    static_assert(sizeof(Vertex) == 20 && offsetof(Vertex, x) > offsetof(Vertex, u));

    constexpr uint32_t kScreenWidth = 960;
    constexpr uint32_t kScreenHeight = 544;

    struct ScreenVertex
    {
        float x, y, u, v;
    };

    // clang-format off
    constexpr const char* kQuadVertexShader = R"(
void main(float4 aPosition, float2 aUv, float2 aMaskUv, float4 aValues, uniform float4 uScale,
    out float4 vPosition : POSITION, out float2 vUv : TEXCOORD0, out float2 vMaskUv : TEXCOORD1, out float4 vValues : TEXCOORD2)
{
    vPosition = float4(aPosition.x * uScale.x - 1.0, 1.0 - aPosition.y * uScale.y, 1.0 - (aPosition.z + 1.0) * uScale.z, 1.0);
    vUv = (aUv - 64.0) * uScale.w;
    vMaskUv = (aMaskUv - 64.0) * uScale.w;
    vValues = aValues;
}
)";

    constexpr const char* kPlainShader = R"(
float4 main(float2 vUv : TEXCOORD0, uniform sampler2D uAtlas) : COLOR
{
    float c = tex2D(uAtlas, vUv).r;
    if (c == 0.0) discard;
    return float4(c, c, c, 1.0);
}
)";

    constexpr const char* kRemapShader = R"(
float4 main(float2 vUv : TEXCOORD0, float4 vValues : TEXCOORD2, uniform sampler2D uAtlas, uniform sampler2D uPalettes) : COLOR
{
    float c = tex2D(uAtlas, vUv).r;
    if (c == 0.0) discard;
    float i = floor(c * 255.0 + 0.5);
    float4 values = floor(vValues + 0.5);
    float2 at = float2(i, values.x);
    if (values.w > 1.5 && i > 201.5 && i < 213.5) at = float2(i + 41.0, values.y);
    if (values.w > 2.5 && i > 45.5 && i < 57.5) at = float2(i + 197.0, values.z);
    c = tex2D(uPalettes, (at + 0.5) * float2(1.0 / 256.0, 1.0 / 512.0)).r;
    if (c == 0.0) discard;
    return float4(c, c, c, 1.0);
}
)";

    constexpr const char* kMaskShader = R"(
float4 main(float2 vUv : TEXCOORD0, float2 vMaskUv : TEXCOORD1, uniform sampler2D uAtlas, uniform sampler2D uMask) : COLOR
{
    float c = tex2D(uAtlas, vUv).r;
    float m = tex2D(uMask, vMaskUv).r;
    if (c == 0.0 || m == 0.0) discard;
    return float4(c, c, c, 1.0);
}
)";

    // The position in the rectangle is in the mask coordinates, as pixels of the atlas
    constexpr const char* kHatchShader = R"(
float4 main(float2 vMaskUv : TEXCOORD1, float4 vValues : TEXCOORD2) : COLOR
{
    float2 p = floor(vMaskUv * 4096.0);
    if (frac((p.x + p.y) * 0.5) > 0.25) discard;
    float c = vValues.x / 255.0;
    return float4(c, c, c, 1.0);
}
)";

    // values: row of the palette, 1 if the pixel of the sprite chooses one of the rows after it (water)
    constexpr const char* kFilterShader = R"(
__nativecolor void main(float2 vUv : TEXCOORD0, float4 vValues : TEXCOORD2,
    __regformat unsigned char4 below : FRAGCOLOR, out __regformat unsigned char4 colour : COLOR,
    uniform sampler2D uAtlas, uniform sampler2D uPalettes)
{
    float m = tex2D(uAtlas, vUv).r;
    if (m == 0.0) discard;
    float paletteRow = floor(vValues.x + floor(m * 255.0 + 0.5) * vValues.y + 0.5);
    float i = float(below.r);
    float c = tex2D(uPalettes, float2((i + 0.5) / 256.0, (paletteRow + 0.5) / 512.0)).r;
    unsigned char o = (unsigned char)floor(c * 255.0 + 0.5);
    colour = unsigned char4(o, o, o, 255);
}
)";

    // values: colour, threshold
    constexpr const char* kBlendTextShader = R"(
__nativecolor void main(float2 vUv : TEXCOORD0, float4 vValues : TEXCOORD2,
    __regformat unsigned char4 below : FRAGCOLOR, out __regformat unsigned char4 colour : COLOR,
    uniform sampler2D uAtlas, uniform sampler2D uPalettes)
{
    float m = tex2D(uAtlas, vUv).r * 255.0;
    if (m < vValues.y + 0.5) discard;
    float fill = floor(vValues.x + 0.5);
    float i = float(below.r);
    float c = tex2D(uPalettes, float2((i + 0.5) / 256.0, (fill + 256.5) / 512.0)).r;
    if (m > 180.5) c = fill / 255.0;
    unsigned char o = (unsigned char)floor(c * 255.0 + 0.5);
    colour = unsigned char4(o, o, o, 255);
}
)";

    constexpr const char* kScreenVertexShader = R"(
void main(float2 aPosition, float2 aUv, out float4 vPosition : POSITION, out float2 vUv : TEXCOORD0)
{
    vPosition = float4(aPosition, 0.0, 1.0);
    vUv = aUv;
}
)";

    constexpr const char* kCopyShader = R"(
float4 main(float2 vUv : TEXCOORD0, uniform sampler2D uTexture) : COLOR
{
    return tex2D(uTexture, vUv);
}
)";

    constexpr const char* kShowShader = R"(
float4 main(float2 vUv : TEXCOORD0, uniform sampler2D uTexture, uniform sampler2D uColours) : COLOR
{
    float i = floor(tex2D(uTexture, vUv).r * 255.0 + 0.5);
    return float4(tex2D(uColours, float2((i + 0.5) / 256.0, 0.5)).rgb, 1.0);
}
)";

    // Enlarges without blur and without some pixels being larger than others. uSize: size of the texture, 0.5 / scale, scale
    constexpr const char* kEnlargeShader = R"(
float4 main(float2 vUv : TEXCOORD0, uniform sampler2D uTexture, uniform float4 uSize) : COLOR
{
    float2 p = vUv * uSize.xy;
    float2 pixel = floor(p);
    float2 d = p - pixel - 0.5;
    float edge = 0.5 - uSize.z;
    float2 inside = (d - clamp(d, -edge, edge)) * uSize.w + 0.5;
    return tex2D(uTexture, (pixel + inside) / uSize.xy);
}
)";

    constexpr const char* kWeatherShader = R"(
float4 main(float2 vUv : TEXCOORD0, uniform sampler2D uTexture, uniform sampler2D uColours) : COLOR
{
    float c = tex2D(uTexture, frac(vUv)).r;
    if (c == 0.0) discard;
    return float4(tex2D(uColours, float2((floor(c * 255.0 + 0.5) + 0.5) / 256.0, 0.5)).rgb, 1.0);
}
)";
    // clang-format on

    /**
     * Compiled shaders come from the app or from the last start. Only without them, the shader compiler
     * of the system is needed, which has to be installed separately.
     */
    class ShaderFiles
    {
    public:
        static constexpr const char* kCompilers[] = { "ur0:data/libshacccg.suprx", "ur0:data/external/libshacccg.suprx" };
        static constexpr const char* kFolder = "ux0:data/OpenRCT2/shaders";

        static bool HasCompiler()
        {
            return std::any_of(std::begin(kCompilers), std::end(kCompilers), Exists);
        }

        /** The name contains a hash of the source, so a changed shader is never taken from an old file. */
        static std::string GetName(const char* name, const char* source)
        {
            uint32_t hash = 2166136261u;
            for (const char* c = source; *c != '\0'; c++)
                hash = (hash ^ static_cast<uint8_t>(*c)) * 16777619u;
            char text[64];
            snprintf(text, sizeof(text), "%s-%08x.bin", name, static_cast<unsigned>(hash));
            return text;
        }

        static std::string Find(const std::string& name)
        {
            for (const auto* folder : { "app0:data/shaders", kFolder })
            {
                auto path = std::string(folder) + "/" + name;
                if (Exists(path.c_str()))
                    return path;
            }
            return {};
        }

    private:
        static bool Exists(const char* path)
        {
            SceIoStat stat;
            return sceIoGetstat(path, &stat) >= 0;
        }
    };

    struct ShaderSource
    {
        const char* name;
        const char* source;
    };
    constexpr ShaderSource kVertexSources[] = { { "quad", kQuadVertexShader }, { "screen", kScreenVertexShader } };
    constexpr ShaderSource kFragmentSources[] = {
        { "plain", kPlainShader },   { "remap", kRemapShader },         { "mask", kMaskShader },
        { "hatch", kHatchShader },   { "filter", kFilterShader },       { "blendtext", kBlendTextShader },
        { "copy", kCopyShader },     { "show", kShowShader },           { "weather", kWeatherShader },
        { "enlarge", kEnlargeShader },
    };

    class Program
    {
        GLuint _program = 0;

    public:
        void Create(const ShaderSource& vertex, const ShaderSource& fragment, std::initializer_list<const char*> attributes)
        {
            _program = glCreateProgram();
            glAttachShader(_program, Load(GL_CG_VERTEX_SHADER_EXT, vertex));
            glAttachShader(_program, Load(GL_CG_FRAGMENT_SHADER_EXT, fragment));
            GLuint index = 0;
            for (const auto* attribute : attributes)
                glBindAttribLocation(_program, index++, attribute);
            glLinkProgram(_program);
            GLint linked = GL_FALSE;
            glGetProgramiv(_program, GL_LINK_STATUS, &linked);
            if (linked != GL_TRUE)
                throw std::runtime_error(std::string("Unable to link shader ") + fragment.name);
            glUseProgram(_program);
            SetTexture("uAtlas", 0);
            SetTexture("uTexture", 0);
            SetTexture("uPalettes", 1);
            SetTexture("uColours", 1);
            SetTexture("uMask", 2);
        }

        void Use() const
        {
            glUseProgram(_program);
        }

        GLint GetUniform(const char* name) const
        {
            return glGetUniformLocation(_program, name);
        }

    private:
        void SetTexture(const char* name, GLint unit) const
        {
            const auto location = GetUniform(name);
            if (location != -1)
                glUniform1i(location, unit);
        }

        static GLuint Load(GLenum type, const ShaderSource& source)
        {
            const auto shader = glCreateShader(type);
            const auto name = ShaderFiles::GetName(source.name, source.source);
            const auto path = ShaderFiles::Find(name);
            if (!path.empty())
            {
                const auto data = File::ReadAllBytes(path);
                glShaderBinary(1, &shader, 0, data.data(), static_cast<GLsizei>(data.size()));
                return shader;
            }

            glShaderSource(shader, 1, &source.source, nullptr);
            glCompileShader(shader);
            GLint compiled = GL_FALSE;
            glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
            if (compiled != GL_TRUE)
            {
                char log[1024] = "";
                glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
                throw std::runtime_error(std::string("Unable to compile shader ") + source.name + ": " + log);
            }
            std::vector<uint8_t> data(256 * 1024);
            GLsizei length = 0;
            vglGetShaderBinary(shader, static_cast<GLsizei>(data.size()), &length, data.data());
            if (length > 0)
            {
                sceIoMkdir(ShaderFiles::kFolder, 0777);
                File::WriteAllBytes(std::string(ShaderFiles::kFolder) + "/" + name, data.data(), length);
            }
            return shader;
        }
    };

    GLuint CreateTexture(GLenum format, int32_t width, int32_t height, const void* pixels)
    {
        GLuint texture = 0;
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexImage2D(GL_TEXTURE_2D, 0, format, width, height, 0, format, GL_UNSIGNED_BYTE, pixels);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        return texture;
    }

    /** Pictures of the game in large textures. Can be used by several threads. */
    class Atlases
    {
        struct Shelf
        {
            uint8_t atlas;
            uint16_t y, height, used;
        };
        struct GlyphId
        {
            ImageIndex image;
            uint64_t colours;
            bool operator==(const GlyphId&) const = default;
        };
        struct GlyphHash
        {
            size_t operator()(const GlyphId& id) const
            {
                return id.image * 31 + static_cast<size_t>(id.colours ^ (id.colours >> 32)) * 2654435761u;
            }
        };
        struct OldPlace
        {
            uint32_t frame;
            uint32_t size;
            TexturePosition position;
        };

        static constexpr uint32_t kUnknown = 0;

        std::array<GLuint, kMaxAtlases> _textures{};
        std::array<uint8_t*, kMaxAtlases> _pixels{};
        int32_t _numAtlases = 0;
        uint16_t _nextY = 0; // in the last atlas
        std::vector<Shelf> _shelves;
        std::unordered_map<uint32_t, std::vector<TexturePosition>> _free;
        std::vector<OldPlace> _old; // still used by the GPU
        std::unique_ptr<std::atomic<uint32_t>[]> _positions = std::make_unique<std::atomic<uint32_t>[]>(SPR_IMAGE_LIST_END);
        std::unordered_map<ImageIndex, uint32_t> _sizes;
        std::unordered_map<GlyphId, TexturePosition, GlyphHash> _glyphs;
        std::mutex _mutex;
        std::atomic<bool> _isFull = false;
        uint32_t _frame = 0;

    public:
        void Initialise()
        {
            // One is enough for most parks, the others are only created when needed, but that has to
            // happen on the thread of OpenGL.
            if (!AddAtlas())
                throw std::runtime_error("No video memory for the first texture");
        }

        GLuint GetTexture(int32_t atlas) const
        {
            return _textures[atlas];
        }

        bool IsFull() const
        {
            return _isFull;
        }

        void BeginFrame()
        {
            _frame++;
            std::erase_if(_old, [this](const OldPlace& old) {
                if (_frame - old.frame < 4)
                    return false;
                _free[old.size].push_back(old.position);
                return true;
            });
        }

        /** Makes room when something did not fit. The caller has to draw everything again if this returns true. */
        bool MakeRoom()
        {
            if (!_isFull)
                return false;
            _isFull = false;
            if (_numAtlases < kMaxAtlases && AddAtlas())
                return true;
            LOG_VERBOSE("Starting again with empty texture atlases");
            glFinish();
            _shelves.clear();
            _free.clear();
            _old.clear();
            _glyphs.clear();
            _sizes.clear();
            for (size_t i = 0; i < SPR_IMAGE_LIST_END; i++)
                _positions[i].store(kUnknown, std::memory_order_relaxed);
            _firstAtlas = 0;
            _nextY = kFirstY;
            return true;
        }

        void Invalidate(ImageIndex image)
        {
            if (image >= SPR_IMAGE_LIST_END)
                return;
            std::lock_guard lock(_mutex);
            const auto packed = _positions[image].exchange(kUnknown);
            if (packed != kUnknown)
                _old.push_back({ _frame, _sizes[image], Unpack(packed) });
            // Moving texts change with every picture and are never used as glyphs
            if (image < SPR_SCROLLING_TEXT_START || image >= SPR_SCROLLING_TEXT_END)
                std::erase_if(_glyphs, [image](const auto& glyph) { return glyph.first.image == image; });
        }

        /** Every colour has a small area with it, so that filling something needs no other shader. */
        static TexturePosition GetColour(uint8_t colour)
        {
            return { static_cast<uint16_t>(colour * 4 + 1), 1, 0 };
        }

        bool GetImage(ImageId imageId, const G1Element& element, TexturePosition& position)
        {
            const auto image = imageId.GetIndex();
            if (image >= SPR_IMAGE_LIST_END)
                return false;
            const auto packed = _positions[image].load(std::memory_order_acquire);
            if (packed != kUnknown)
            {
                position = Unpack(packed);
                return true;
            }

            std::vector<PaletteIndex> pixels;
            auto rt = CreateTarget(pixels, element);
            GfxDrawSpriteSoftware(rt, ImageId(image), { -element.xOffset, -element.yOffset });

            std::lock_guard lock(_mutex);
            if (const auto now = _positions[image].load(); now != kUnknown)
            {
                position = Unpack(now); // another thread was faster
                return true;
            }
            uint32_t size;
            if (!Store(pixels.data(), element.width, element.height, position, size))
                return false;
            _sizes[image] = size;
            _positions[image].store(Pack(position), std::memory_order_release);
            return true;
        }

        bool GetGlyph(ImageId imageId, const G1Element& element, const PaletteMap& palette, TexturePosition& position)
        {
            GlyphId id{ imageId.GetIndex(), 0 };
            for (int32_t i = 0; i < 8; i++)
                id.colours |= static_cast<uint64_t>(EnumValue(palette[i])) << (i * 8);

            std::lock_guard lock(_mutex);
            if (const auto found = _glyphs.find(id); found != _glyphs.end())
            {
                position = found->second;
                return true;
            }
            std::vector<PaletteIndex> pixels;
            auto rt = CreateTarget(pixels, element);
            GfxDrawSpritePaletteSetSoftware(rt, imageId, { -element.xOffset, -element.yOffset }, palette);
            uint32_t size;
            if (!Store(pixels.data(), element.width, element.height, position, size))
                return false;
            _glyphs.emplace(id, position);
            return true;
        }

        /** For this frame only */
        bool GetBitmap(const void* pixels, int32_t width, int32_t height, TexturePosition& position)
        {
            std::lock_guard lock(_mutex);
            uint32_t size;
            if (!Store(static_cast<const PaletteIndex*>(pixels), width, height, position, size))
                return false;
            _old.push_back({ _frame, size, position });
            return true;
        }

    private:
        static constexpr uint16_t kFirstY = 8; // below the colours
        int32_t _firstAtlas = 0;

        static uint32_t Pack(const TexturePosition& p)
        {
            return 0x80000000u | (p.atlas << 24) | (p.y << 12) | p.x;
        }
        static TexturePosition Unpack(uint32_t packed)
        {
            return { static_cast<uint16_t>(packed & 0xFFF), static_cast<uint16_t>((packed >> 12) & 0xFFF),
                     static_cast<uint8_t>((packed >> 24) & 0x7F) };
        }

        static RenderTarget CreateTarget(std::vector<PaletteIndex>& pixels, const G1Element& element)
        {
            pixels.assign(static_cast<size_t>(element.width) * element.height, PaletteIndex::transparent);
            RenderTarget rt;
            rt.bits = pixels.data();
            rt.width = element.width;
            rt.height = element.height;
            return rt;
        }

        bool AddAtlas()
        {
            while (glGetError() != GL_NO_ERROR)
                ; // older ones
            const auto texture = CreateTexture(GL_RED, kAtlasSize, kAtlasSize, nullptr);
            auto* pixels = static_cast<uint8_t*>(vglGetTexDataPointer(GL_TEXTURE_2D));
            if (const auto error = glGetError(); pixels == nullptr || error != GL_NO_ERROR)
            {
                LOG_WARNING("No further texture atlas, OpenGL error 0x%x", error);
                glDeleteTextures(1, &texture);
                return false;
            }
            for (int32_t y = 0; y < 4; y++)
            {
                for (int32_t colour = 0; colour < 256; colour++)
                    std::memset(pixels + y * kAtlasSize + colour * 4, colour, 4);
            }
            _textures[_numAtlases] = texture;
            _pixels[_numAtlases] = pixels;
            _firstAtlas = _numAtlases++;
            _nextY = kFirstY;
            return true;
        }

        /** Finds a place. They have a few heights only, so that one which gets free fits something else. */
        bool Allocate(int32_t width, int32_t height, TexturePosition& position, uint32_t& size)
        {
            const uint32_t slotWidth = (width + 7) & ~7;
            uint32_t slotHeight = (height + 3) & ~3;
            if (slotHeight > 32)
                slotHeight = (slotHeight + 15) & ~15;
            if (slotHeight > 128)
                slotHeight = (slotHeight + 63) & ~63;
            size = (slotWidth << 16) | slotHeight;
            if (const auto found = _free.find(size); found != _free.end() && !found->second.empty())
            {
                position = found->second.back();
                found->second.pop_back();
                return true;
            }
            for (auto shelf = _shelves.rbegin(); shelf != _shelves.rend(); ++shelf)
            {
                if (shelf->height == slotHeight && shelf->used + slotWidth <= kAtlasSize)
                {
                    position = { shelf->used, shelf->y, shelf->atlas };
                    shelf->used += slotWidth;
                    return true;
                }
            }
            if (_nextY + slotHeight > kAtlasSize)
            {
                if (_firstAtlas + 1 >= _numAtlases)
                    return false;
                _firstAtlas++;
                _nextY = kFirstY;
            }
            position = { 0, _nextY, static_cast<uint8_t>(_firstAtlas) };
            _shelves.push_back(
                { position.atlas, position.y, static_cast<uint16_t>(slotHeight), static_cast<uint16_t>(slotWidth) });
            _nextY += slotHeight;
            return true;
        }

        bool Store(const PaletteIndex* pixels, int32_t width, int32_t height, TexturePosition& position, uint32_t& size)
        {
            if (width <= 0 || height <= 0 || width > kAtlasSize || height > kAtlasSize - kFirstY)
                return false;
            if (!Allocate(width, height, position, size))
            {
                _isFull = true;
                return false;
            }
            // Not with glTexSubImage2D: it would copy the whole texture if the GPU uses other parts of it.
            auto* target = _pixels[position.atlas] + position.y * kAtlasSize + position.x;
            for (int32_t y = 0; y < height; y++)
                std::memcpy(target + y * kAtlasSize, pixels + y * width, width);
            return true;
        }
    };

    int32_t PaletteToRow(FilterPaletteID palette)
    {
        // Water has several rows
        return palette > FilterPaletteID::paletteWater ? EnumValue(palette) + 5 : EnumValue(palette) + 1;
    }

    class CommandList
    {
    public:
        std::vector<Command> commands;
        const PaletteIndex* lastBits = nullptr;
        int32_t lastLeft = 0;
        int32_t lastTop = 0;
    };

    class VitaGLDrawingContext final : public IDrawingContext
    {
        const RenderTarget& _mainRT;
        Atlases& _atlases;
        // The first one belongs to the main thread. The others draw columns of the map, which do not overlap.
        std::array<CommandList, kMaxThreads> _lists;
        std::atomic<bool> _othersUsed = false;

        static inline std::atomic<int32_t> _numThreads = 1;
        static inline thread_local int32_t _threadIndex = -1;

        struct Clip
        {
            int32_t left, top, right, bottom;
        };

    public:
        VitaGLDrawingContext(const RenderTarget& mainRT, Atlases& atlases)
            : _mainRT(mainRT)
            , _atlases(atlases)
        {
            for (auto& list : _lists)
                list.commands.reserve(4096);
        }

        void BeginDraw()
        {
            _threadIndex = 0;
            for (auto& list : _lists)
                list.lastBits = nullptr;
        }

        /** Only while no other thread draws */
        std::vector<Command>& GetCommands()
        {
            CollectOthers();
            return _lists[0].commands;
        }

        void Clear(RenderTarget& rt, PaletteIndex colour) override
        {
            Fill(rt, colour, rt.x, rt.y, rt.x + rt.width, rt.y + rt.height);
        }

        void FillRect(
            RenderTarget& rt, PaletteIndex colour, int32_t left, int32_t top, int32_t right, int32_t bottom,
            bool crossHatch) override
        {
            if (!crossHatch)
            {
                Fill(rt, colour, left, top, right + 1, bottom + 1);
                return;
            }
            auto& list = GetList();
            const auto clip = ToScreen(list, rt, left, top, right, bottom);
            Command command{ .kind = Kind::hatch };
            command.values[0] = EnumValue(colour);
            AddSprite(list, command, clip, left, top, right + 1, bottom + 1, 8, {}, {});
        }

        void FilterRect(
            RenderTarget& rt, FilterPaletteID palette, int32_t left, int32_t top, int32_t right, int32_t bottom) override
        {
            auto& list = GetList();
            const auto clip = ToScreen(list, rt, left, top, right, bottom);
            Command command{ .kind = Kind::filter };
            command.values[0] = PaletteToRow(palette);
            AddSolid(list, command, clip, left, top, right + 1, bottom + 1, 1);
        }

        void DrawLine(RenderTarget& rt, PaletteIndex colour, const ScreenLine& line) override
        {
            // The same as GfxDrawLineSoftware, but horizontal and vertical parts are one rectangle
            const auto zoom = rt.zoom_level;
            int32_t x1 = zoom.ApplyInversedTo(line.getX1());
            int32_t x2 = zoom.ApplyInversedTo(line.getX2());
            int32_t y1 = zoom.ApplyInversedTo(line.getY1());
            int32_t y2 = zoom.ApplyInversedTo(line.getY2());
            if (std::max(x1, x2) < rt.x || std::max(y1, y2) < rt.y || std::min(x1, x2) > rt.x + rt.width
                || std::min(y1, y2) > rt.y + rt.height)
                return;

            const bool steep = std::abs(y2 - y1) > std::abs(x2 - x1);
            if (steep)
            {
                std::swap(x1, y1);
                std::swap(x2, y2);
            }
            if (x1 > x2)
            {
                std::swap(x1, x2);
                std::swap(y1, y2);
            }
            const int32_t deltaX = x2 - x1;
            const int32_t deltaY = std::abs(y2 - y1);
            const int32_t step = y1 < y2 ? 1 : -1;
            int32_t error = deltaX / 2;
            int32_t y = y1;
            int32_t start = x1;
            const auto drawPart = [&](int32_t end) {
                if (steep)
                    Fill(rt, colour, y, start, y + 1, end);
                else
                    Fill(rt, colour, start, y, end, y + 1);
                start = end;
            };
            for (int32_t x = x1; x < x2; x++)
            {
                error -= deltaY;
                if (error < 0)
                {
                    drawPart(x + 1);
                    y += step;
                    error += deltaX;
                }
            }
            if (start < x2)
                drawPart(x2);
        }

        void DrawSprite(RenderTarget& rt, const ImageId imageId, const int32_t x, const int32_t y) override
        {
            DrawSprite(rt, rt.zoom_level, imageId, x, y);
        }

        void DrawSpriteRawMasked(
            RenderTarget& rt, int32_t x, int32_t y, const ImageId maskImage, const ImageId colourImage) override
        {
            const auto* mask = GfxGetG1Element(maskImage);
            const auto* colour = GfxGetG1Element(colourImage);
            if (mask == nullptr || colour == nullptr)
                return;

            const auto zoom = rt.zoom_level;
            const int32_t width = std::min(mask->width, colour->width);
            const int32_t height = std::min(mask->height, colour->height);
            int32_t left = zoom.ApplyInversedTo(x + mask->xOffset);
            int32_t top = zoom.ApplyInversedTo(y + mask->yOffset);
            int32_t right = zoom.ApplyInversedTo(x + mask->xOffset + width);
            int32_t bottom = zoom.ApplyInversedTo(y + mask->yOffset + height);
            auto& list = GetList();
            const auto clip = ToScreen(list, rt, left, top, right, bottom);
            if (IsOutside(clip, left, top, right, bottom))
                return;

            TexturePosition colourPosition, maskPosition;
            if (!_atlases.GetImage(colourImage, *colour, colourPosition) || !_atlases.GetImage(maskImage, *mask, maskPosition))
                return;
            Command command{ .kind = Kind::mask };
            AddSprite(list, command, clip, left, top, right, bottom, GetStep(zoom), colourPosition, maskPosition);
        }

        void DrawSpriteSolid(RenderTarget& rt, const ImageId imageId, int32_t x, int32_t y, PaletteIndex colour) override
        {
            const auto* element = GfxGetG1Element(imageId);
            if (element == nullptr)
                return;
            TexturePosition position;
            int32_t left = x + element->xOffset;
            int32_t top = y + element->yOffset;
            int32_t right = left + element->width;
            int32_t bottom = top + element->height;
            auto& list = GetList();
            const auto clip = ToScreen(list, rt, left, top, right, bottom);
            if (IsOutside(clip, left, top, right, bottom) || !_atlases.GetImage(imageId, *element, position))
                return;
            AddInColour(list, clip, left, top, right, bottom, position, colour);
        }

        void DrawGlyph(RenderTarget& rt, const ImageId imageId, int32_t x, int32_t y, const PaletteMap& palette) override
        {
            const auto* element = GfxGetG1Element(imageId);
            if (element == nullptr)
                return;
            const auto zoom = rt.zoom_level;
            int32_t left = zoom.ApplyInversedTo(x + element->xOffset);
            int32_t top = zoom.ApplyInversedTo(y + element->yOffset);
            int32_t right = zoom.ApplyInversedTo(x + element->xOffset + element->width);
            int32_t bottom = zoom.ApplyInversedTo(y + element->yOffset + element->height);
            auto& list = GetList();
            const auto clip = ToScreen(list, rt, left, top, right, bottom);
            TexturePosition position;
            if (IsOutside(clip, left, top, right, bottom) || !_atlases.GetGlyph(imageId, *element, palette, position))
                return;
            Command command{ .kind = Kind::plain };
            AddSprite(list, command, clip, left, top, right, bottom, GetStep(zoom), position, position);
        }

        void DrawTTFBitmap(
            RenderTarget& rt, const TextDrawInfo& info, TTFSurface* surface, int32_t x, int32_t y,
            uint8_t hintingThreshold) override
        {
            int32_t left = x;
            int32_t top = y;
            int32_t right = x + surface->w;
            int32_t bottom = y + surface->h;
            auto& list = GetList();
            const auto clip = ToScreen(list, rt, left, top, right, bottom);
            TexturePosition position;
            if (IsOutside(clip, left - 1, top - 1, right + 1, bottom + 1)
                || !_atlases.GetBitmap(surface->pixels, surface->w, surface->h, position))
                return;

            const auto add = [&](int32_t offsetX, int32_t offsetY, PaletteIndex colour) {
                AddInColour(
                    list, clip, left + offsetX, top + offsetY, right + offsetX, bottom + offsetY, position, colour);
            };
            if (info.colourFlags.has(ColourFlag::withOutline))
            {
                add(1, 0, info.palette.shadowOutline);
                add(-1, 0, info.palette.shadowOutline);
                add(0, 1, info.palette.shadowOutline);
                add(0, -1, info.palette.shadowOutline);
            }
            if (info.colourFlags.has(ColourFlag::inset))
                add(1, 1, info.palette.shadowOutline);
            if (hintingThreshold == 0)
            {
                add(0, 0, info.palette.fill);
                return;
            }
            Command command{ .kind = Kind::blendText };
            command.values[0] = EnumValue(info.palette.fill);
            command.values[1] = hintingThreshold;
            AddSprite(list, command, clip, left, top, right, bottom, kUnits, position, position);
        }

    private:
        CommandList& GetList()
        {
            if (_threadIndex == 0)
            {
                // What the others drew lies below, but their lists can only be taken when they are ready.
                if (_othersUsed.load(std::memory_order_acquire) && !ViewportIsBatchOpen())
                    CollectOthers();
                return _lists[0];
            }
            if (_threadIndex < 0)
            {
                _threadIndex = _numThreads++;
                if (_threadIndex >= kMaxThreads)
                    std::abort();
            }
            if (!_othersUsed.load(std::memory_order_relaxed))
                _othersUsed.store(true, std::memory_order_release);
            return _lists[_threadIndex];
        }

        void CollectOthers()
        {
            _othersUsed = false;
            auto& all = _lists[0].commands;
            for (int32_t i = 1; i < kMaxThreads; i++)
            {
                auto& commands = _lists[i].commands;
                all.insert(all.end(), commands.begin(), commands.end());
                commands.clear();
            }
        }

        /** Moves the coordinates from the render target to the screen and returns the part that may be drawn. */
        Clip ToScreen(
            CommandList& list, const RenderTarget& rt, int32_t& left, int32_t& top, int32_t& right, int32_t& bottom) const
        {
            if (rt.bits != list.lastBits)
            {
                // A render target only knows its position by the address of its pixels
                const int32_t offset = static_cast<int32_t>(rt.bits - _mainRT.bits);
                const int32_t pitch = _mainRT.LineStride();
                list.lastBits = rt.bits;
                list.lastTop = offset / pitch;
                list.lastLeft = offset - list.lastTop * pitch;
            }
            const int32_t x = list.lastLeft - rt.x;
            const int32_t y = list.lastTop - rt.y;
            left += x;
            right += x;
            top += y;
            bottom += y;
            return { list.lastLeft, list.lastTop, std::min(list.lastLeft + rt.width, _mainRT.width),
                     std::min(list.lastTop + rt.height, _mainRT.height) };
        }

        static bool IsOutside(const Clip& clip, int32_t left, int32_t top, int32_t right, int32_t bottom)
        {
            return left >= clip.right || right <= clip.left || top >= clip.bottom || bottom <= clip.top || left >= right
                || top >= bottom;
        }

        /** Pixels of the picture per pixel of the screen, in units */
        static int32_t GetStep(ZoomLevel zoom)
        {
            const auto level = static_cast<int8_t>(zoom);
            return level >= 0 ? kUnits << level : std::max(1, kUnits >> -level);
        }

        void Fill(RenderTarget& rt, PaletteIndex colour, int32_t left, int32_t top, int32_t right, int32_t bottom)
        {
            auto& list = GetList();
            const auto clip = ToScreen(list, rt, left, top, right, bottom);
            Command command{ .kind = Kind::plain };
            AddSolid(list, command, clip, left, top, right, bottom, EnumValue(colour));
        }

        /** The same colour or value everywhere */
        static void AddSolid(
            CommandList& list, Command& command, const Clip& clip, int32_t left, int32_t top, int32_t right, int32_t bottom,
            uint8_t colour)
        {
            if (IsOutside(clip, left, top, right, bottom))
                return;
            const auto position = Atlases::GetColour(colour);
            command.left = std::max(left, clip.left);
            command.top = std::max(top, clip.top);
            command.right = std::min(right, clip.right);
            command.bottom = std::min(bottom, clip.bottom);
            command.u = command.maskU = position.x * kUnits + kUnits + kUnitBias;
            command.v = command.maskV = position.y * kUnits + kUnits + kUnitBias;
            list.commands.push_back(command);
        }

        static void AddSprite(
            CommandList& list, Command& command, const Clip& clip, int32_t left, int32_t top, int32_t right, int32_t bottom,
            int32_t step, const TexturePosition& position, const TexturePosition& mask)
        {
            if (IsOutside(clip, left, top, right, bottom))
                return;
            command.left = std::max(left, clip.left);
            command.top = std::max(top, clip.top);
            command.right = std::min(right, clip.right);
            command.bottom = std::min(bottom, clip.bottom);
            // The middle of a pixel of the screen has to hit the middle of the first pixel that it stands for.
            const int32_t shift = std::min(0, (kUnits - step) / 2) + kUnitBias;
            const int32_t u = (command.left - left) * step + shift;
            const int32_t v = (command.top - top) * step + shift;
            command.u = position.x * kUnits + u;
            command.v = position.y * kUnits + v;
            command.maskU = mask.x * kUnits + u;
            command.maskV = mask.y * kUnits + v;
            command.uvWidth = (command.right - command.left) * step;
            command.uvHeight = (command.bottom - command.top) * step;
            command.atlas = position.atlas;
            command.maskAtlas = mask.atlas;
            list.commands.push_back(command);
        }

        static void AddInColour(
            CommandList& list, const Clip& clip, int32_t left, int32_t top, int32_t right, int32_t bottom,
            const TexturePosition& mask, PaletteIndex colour)
        {
            // Remapping with a palette that is the same colour everywhere: the rows for blending do not have that,
            // so the shader for masks gets one pixel of the colour. Its coordinates have no size then.
            const auto oldSize = list.commands.size();
            Command command{ .kind = Kind::mask };
            AddSprite(list, command, clip, left, top, right, bottom, kUnits, mask, mask);
            if (list.commands.size() == oldSize)
                return;
            auto& added = list.commands.back();
            added.values[3] = 1;
            added.atlas = 0;
            const auto position = Atlases::GetColour(EnumValue(colour));
            added.u = position.x * kUnits + kUnits + kUnitBias;
            added.v = position.y * kUnits + kUnits + kUnitBias;
        }

        static int32_t GetRemainder(int32_t a, int32_t b) // b is a power of two
        {
            return a & (b - 1);
        }

        void DrawSprite(RenderTarget& rt, ZoomLevel zoom, const ImageId imageId, const int32_t x, const int32_t y)
        {
            const auto* element = GfxGetG1Element(imageId);
            if (element == nullptr)
                return;

            int32_t left = x + element->xOffset;
            int32_t top = y + element->yOffset;
            int32_t right, bottom;
            int32_t skipY = 0;
            if (zoom > ZoomLevel{ 0 })
            {
                if (element->flags.has(G1Flag::hasZoomSprite))
                {
                    DrawSprite(rt, zoom - 1, imageId.WithIndex(imageId.GetIndex() - element->zoomedOffset), x / 2, y / 2);
                    return;
                }
                if (element->flags.has(G1Flag::noZoomDraw))
                    return;

                // Only every second, fourth or eighth pixel is visible. The software renderer starts with other ones
                // in compressed pictures.
                const int32_t interval = zoom.ApplyTo(1);
                const bool isCompressed = element->flags.has(G1Flag::hasRLECompression);
                if (isCompressed)
                    skipY = interval - 1 - GetRemainder(top, interval);
                left = zoom.ApplyInversedTo(isCompressed ? left : left + interval - 1);
                top = zoom.ApplyInversedTo(top);
                right = left + zoom.ApplyInversedTo(element->width + interval - 1);
                bottom = top + zoom.ApplyInversedTo(element->height - skipY + interval - 1);
            }
            else
            {
                right = zoom.ApplyInversedTo(left + element->width);
                bottom = zoom.ApplyInversedTo(top + element->height);
                left = zoom.ApplyInversedTo(left);
                top = zoom.ApplyInversedTo(top);
            }

            auto& list = GetList();
            const auto clip = ToScreen(list, rt, left, top, right, bottom);
            if (IsOutside(clip, left, top, right, bottom))
                return;
            const auto step = GetStep(zoom);

            Command command{ .kind = Kind::plain };
            const bool isWater = !imageId.HasSecondary() && (imageId.IsRemap() || imageId.IsBlended())
                && static_cast<FilterPaletteID>(imageId.GetRemap()) == FilterPaletteID::paletteWater;
            if (imageId.HasSecondary())
            {
                command.kind = Kind::remap;
                command.values[0] = PaletteToRow(static_cast<FilterPaletteID>(imageId.GetPrimary()));
                command.values[1] = PaletteToRow(static_cast<FilterPaletteID>(imageId.GetSecondary()));
                command.values[3] = 2;
                if (imageId.HasTertiary())
                {
                    command.values[2] = PaletteToRow(static_cast<FilterPaletteID>(imageId.GetTertiary()));
                    command.values[3] = 3;
                }
            }
            else if (imageId.IsRemap() || imageId.IsBlended())
            {
                command.kind = Kind::remap;
                command.values[0] = PaletteToRow(static_cast<FilterPaletteID>(imageId.GetRemap()));
                command.values[3] = 1;
            }
            if (isWater || imageId.IsBlended())
            {
                command.kind = Kind::filter;
                command.values[0] -= isWater ? 1 : 0;
                command.values[1] = isWater ? 1 : 0;
                command.values[2] = command.values[3] = 0;
            }

            TexturePosition position;
            if (!_atlases.GetImage(imageId, *element, position))
                return;
            position.y += skipY;
            AddSprite(list, command, clip, left, top, right, bottom, step, position, position);
        }
    };

    /** Weather lies above the finished picture, so nothing has to be restored in the next frame. */
    class VitaGLWeatherDrawer final : public IWeatherDrawer
    {
    public:
        struct Area
        {
            int32_t x, y, width, height, xStart, yStart;
            const uint8_t* pattern;
        };
        std::vector<Area> areas;

        void Draw(
            RenderTarget& rt, int32_t x, int32_t y, int32_t width, int32_t height, int32_t xStart, int32_t yStart,
            const uint8_t* pattern) override
        {
            areas.push_back({ x, y, width, height, xStart, yStart, pattern });
        }
    };
} // namespace

class VitaGLDrawingEngine final : public X8DrawingEngine
{
    static constexpr int32_t kWeatherSize = 32;

    IUiContext& _uiContext;
    Atlases _atlases;
    VitaGLDrawingContext _context;
    VitaGLWeatherDrawer _weather;
    bool _isDrawing = false;
    bool _isComparing = false;
    bool _canCompare = File::Exists("ux0:data/OpenRCT2/debug.txt");
    int32_t _framesSinceCheck = 0;

    std::array<Program, EnumValue(Kind::count)> _programs;
    std::array<GLint, EnumValue(Kind::count)> _scaleUniforms{};
    Program _copyProgram;
    Program _showProgram;
    Program _weatherProgram;
    Program _enlargeProgram;
    GLint _enlargeSize = -1;

    GLuint _pictures[2]{}; // the current one and one to copy it to, when it moves
    GLuint _framebuffers[2]{};
    int32_t _current = 0;
    GLuint _shownPicture = 0; // with colours, only if the picture has to be enlarged
    GLuint _shownFramebuffer = 0;
    GLuint _paletteTexture = 0;
    GLuint _colourTexture = 0;
    GLuint _vertexBuffer = 0;
    GLuint _indexBuffer = 0;
    std::unordered_map<const uint8_t*, GLuint> _weatherTextures;
    GLuint _cursorTextures[EnumValue(CursorID::count)]{};

    std::array<uint32_t, 256> _colours{};
    bool _coloursChanged = true;
    bool _palettesLoaded = false;
    std::vector<Vertex> _vertices;

public:
    explicit VitaGLDrawingEngine(IUiContext& uiContext)
        : X8DrawingEngine(uiContext)
        , _uiContext(uiContext)
        , _context(_mainRT, _atlases)
    {
        LightFx::SetAvailable(false);
    }

    void Initialise() override
    {
        if (!ShaderFiles::HasCompiler())
        {
            const auto isMissing = [](const ShaderSource& s) {
                return ShaderFiles::Find(ShaderFiles::GetName(s.name, s.source)).empty();
            };
            if (std::any_of(std::begin(kVertexSources), std::end(kVertexSources), isMissing)
                || std::any_of(std::begin(kFragmentSources), std::end(kFragmentSources), isMissing))
                throw std::runtime_error("OpenGL needs ur0:data/libshacccg.suprx.");
        }

        // The keyboard of the system can only open if its memory (0x8C6000 bytes at most) stays free.
        constexpr int kDialogMemory = 16 * 1024 * 1024;
        // The heap of the game already has nearly all of the normal memory, but the video memory is unused.
        vglSetParamBufferSize(6 * 1024 * 1024);
        vglUseTripleBuffering(GL_FALSE);
        vglInitWithCustomThreshold(0, kScreenWidth, kScreenHeight, 12 * 1024 * 1024, 0, 0, kDialogMemory, SCE_GXM_MULTISAMPLE_NONE);

        // vitaGL can not be ended, so SDL can not draw any more from here on.
        try
        {
            CreateObjects();
        }
        catch (const std::exception& e)
        {
            // The restart empties the log file
            LOG_ERROR("%s. Starting again with the software renderer.", e.what());
            File::WriteAllBytes("ux0:data/OpenRCT2/opengl-error.txt", e.what(), std::strlen(e.what()));
            Config::Get().general.drawingEngine = DrawingEngine::softwareWithHardwareDisplay;
            Config::Save();
            sceAppMgrLoadExec("app0:eboot.bin", nullptr, nullptr);
            sceKernelExitProcess(0);
        }
    }

    void CreateObjects()
    {
        for (size_t i = 0; i < _programs.size(); i++)
        {
            _programs[i].Create(kVertexSources[0], kFragmentSources[i], { "aPosition", "aUv", "aMaskUv", "aValues" });
            _scaleUniforms[i] = _programs[i].GetUniform("uScale");
        }
        _copyProgram.Create(kVertexSources[1], kFragmentSources[6], { "aPosition", "aUv" });
        _showProgram.Create(kVertexSources[1], kFragmentSources[7], { "aPosition", "aUv" });
        _weatherProgram.Create(kVertexSources[1], kFragmentSources[8], { "aPosition", "aUv" });
        _enlargeProgram.Create(kVertexSources[1], kFragmentSources[9], { "aPosition", "aUv" });
        _enlargeSize = _enlargeProgram.GetUniform("uSize");

        glGenBuffers(1, &_vertexBuffer);
        glGenBuffers(1, &_indexBuffer);
        std::vector<uint16_t> indices(kQuadsPerDraw * 6);
        for (size_t i = 0; i < kQuadsPerDraw; i++)
        {
            const uint16_t first = static_cast<uint16_t>(i * 4);
            const uint16_t quad[] = { first, static_cast<uint16_t>(first + 1), static_cast<uint16_t>(first + 2),
                                      static_cast<uint16_t>(first + 2), static_cast<uint16_t>(first + 1),
                                      static_cast<uint16_t>(first + 3) };
            std::copy_n(quad, 6, indices.begin() + i * 6);
        }
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, _indexBuffer);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(uint16_t), indices.data(), GL_STATIC_DRAW);

        glActiveTexture(GL_TEXTURE0);
        _atlases.Initialise();
        _colourTexture = CreateTexture(GL_RGBA, 256, 1, _colours.data());
        glDisable(GL_CULL_FACE);
        glDisable(GL_BLEND);
        if (const auto error = glGetError(); error != GL_NO_ERROR)
            LOG_ERROR("OpenGL error 0x%x during the start", error);
        LOG_INFO("OpenGL is ready, %u MB of video memory free", static_cast<unsigned>(vglMemFree(VGL_MEM_VRAM) >> 20));
    }

    void Resize(uint32_t width, uint32_t height) override
    {
        if (width == 0 || height == 0)
            return;
        X8DrawingEngine::Resize(width, height);

        if (_pictures[0] != 0)
        {
            glFinish();
            glDeleteFramebuffers(2, _framebuffers);
            glDeleteTextures(2, _pictures);
        }
        if (_shownPicture != 0)
        {
            glDeleteFramebuffers(1, &_shownFramebuffer);
            glDeleteTextures(1, &_shownPicture);
            _shownPicture = 0;
        }
        glActiveTexture(GL_TEXTURE0);
        glGenFramebuffers(2, _framebuffers);
        for (int32_t i = 0; i < 2; i++)
        {
            _pictures[i] = CreateTexture(GL_RED, width, height, nullptr);
            glBindFramebuffer(GL_FRAMEBUFFER, _framebuffers[i]);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, _pictures[i], 0);
            if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
                LOG_ERROR("OpenGL can not draw to the picture");
        }
        if (width != kScreenWidth)
        {
            _shownPicture = CreateTexture(GL_RGBA, width, height, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glGenFramebuffers(1, &_shownFramebuffer);
            glBindFramebuffer(GL_FRAMEBUFFER, _shownFramebuffer);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, _shownPicture, 0);
            if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
                LOG_ERROR("OpenGL can not draw to the enlarged picture");
        }
        _context.BeginDraw();
        _context.GetCommands().clear();
        _context.Clear(_mainRT, PaletteIndex::pi10);
        Flush();
        _invalidationGrid.invalidate(0, 0, width, height);
    }

    void SetPalette(const GamePalette& palette) override
    {
        for (int32_t i = 0; i < 256; i++)
            _colours[i] = 0xFF000000u | (palette[i].blue << 16) | (palette[i].green << 8) | palette[i].red;
        _coloursChanged = true;
    }

    void SetVSync(bool vsync) override
    {
        vglWaitVblankStart(vsync ? GL_TRUE : GL_FALSE);
    }

    void BeginDraw() override
    {
        _isDrawing = true;
        _weather.areas.clear();
        _atlases.BeginFrame();
        _context.BeginDraw();
    }

    void EndDraw() override
    {
        {
            VITA_MEASURE(palette);
            Flush();
        }
        _isDrawing = false;
        Show();
        CompareIfWanted();
        if (_atlases.MakeRoom())
            _invalidationGrid.invalidate(0, 0, _width, _height);
    }

    void PaintWeather() override
    {
        DrawWeather(_mainRT, &_weather);
    }

    void CopyRect(int32_t x, int32_t y, int32_t width, int32_t height, int32_t dx, int32_t dy) override
    {
        if (dx == 0 && dy == 0)
            return;
        Flush();

        const int32_t left = std::max({ x, 0, dx });
        const int32_t top = std::max({ y, 0, dy });
        const int32_t right = std::min({ x + width, static_cast<int32_t>(_width), static_cast<int32_t>(_width) + dx });
        const int32_t bottom = std::min({ y + height, static_cast<int32_t>(_height), static_cast<int32_t>(_height) + dy });
        if (left >= right || top >= bottom)
            return;

        // The GPU can not read the picture that it draws to, so the whole one moves to the other texture.
        const int32_t next = 1 - _current;
        glBindFramebuffer(GL_FRAMEBUFFER, _framebuffers[next]);
        glViewport(0, 0, _width, _height);
        glDisable(GL_DEPTH_TEST);
        _copyProgram.Use();
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, _pictures[_current]);
        const float w = static_cast<float>(_width);
        const float h = static_cast<float>(_height);
        DrawArea(0, 0, _width, _height, 0, 1, 1, 0);
        DrawArea(
            left, top, right, bottom, (left - dx) / w, 1 - (top - dy) / h, (right - dx) / w, 1 - (bottom - dy) / h);
        _current = next;
    }

    std::string Screenshot() override
    {
        ReadPicture();
        return ScreenshotDumpPNG(_mainRT);
    }

    IDrawingContext* GetDrawingContext() override
    {
        return _isComparing ? X8DrawingEngine::GetDrawingContext() : &_context;
    }

    void InvalidateImage(uint32_t image) override
    {
        _atlases.Invalidate(image);
    }

private:
    /** Copies the picture from the video memory to where the software renderer has it. */
    void ReadPicture()
    {
        std::vector<uint8_t> pixels(static_cast<size_t>(_width) * _height);
        glBindFramebuffer(GL_FRAMEBUFFER, _framebuffers[_current]);
        glFinish();
        glReadPixels(0, 0, _width, _height, GL_RED, GL_UNSIGNED_BYTE, pixels.data());
        for (uint32_t y = 0; y < _height; y++)
            std::memcpy(_bits + y * _pitch, pixels.data() + (_height - 1 - y) * _width, _width);
    }

    /**
     * For tests: if compare.txt exists, the same moment is drawn by both renderers. The files get the picture as it
     * was on the screen, the one of the software renderer, a new one of this renderer, the colours and the size.
     */
    void CompareIfWanted()
    {
        constexpr const char* kRequest = "ux0:data/OpenRCT2/compare.txt";
        if (!_canCompare || ++_framesSinceCheck < 15)
            return;
        _framesSinceCheck = 0;
        if (!File::Exists(kRequest))
            return;
        // It may hold the number of a weather
        if (const auto weather = File::ReadAllBytes(kRequest); !weather.empty() && weather[0] >= '0' && weather[0] <= '9')
            Weather::forceWeather(static_cast<Weather::Type>(weather[0] - '0'));

        std::vector<uint8_t> result;
        const auto add = [&]() {
            for (uint32_t y = 0; y < _height; y++)
            {
                const auto* line = reinterpret_cast<const uint8_t*>(_bits + y * _pitch);
                result.insert(result.end(), line, line + _width);
            }
        };
        ReadPicture();
        add();

        _isComparing = true;
        X8DrawingEngine::BeginDraw();
        WindowDrawAll(_mainRT, 0, 0, _width, _height);
        X8DrawingEngine::EndDraw();
        _isComparing = false;
        add();

        _context.BeginDraw();
        WindowDrawAll(_mainRT, 0, 0, _width, _height);
        Flush();
        ReadPicture();
        add();

        const auto* colours = reinterpret_cast<const uint8_t*>(_colours.data());
        result.insert(result.end(), colours, colours + sizeof(_colours));
        const uint32_t size[] = { _width, _height };
        const auto* sizeBytes = reinterpret_cast<const uint8_t*>(size);
        result.insert(result.end(), sizeBytes, sizeBytes + sizeof(size));
        File::WriteAllBytes("ux0:data/OpenRCT2/compare.bin", result.data(), result.size());
        File::Delete(kRequest);
    }

    /** Rows of the texture: nothing, the palettes for remapping and glass, then the table for blending. */
    void LoadPalettes()
    {
        std::vector<PaletteIndex> pixels(256 * kPaletteRows, PaletteIndex::transparent);
        RenderTarget rt;
        rt.bits = pixels.data();
        rt.width = 256;
        rt.height = kBlendRow;
        for (int32_t i = 0; i < 256; i++)
            pixels[i] = static_cast<PaletteIndex>(i);
        for (int32_t i = 0; i < kPaletteTotalOffsets; i++)
        {
            const auto palette = static_cast<FilterPaletteID>(i);
            const auto image = GetPaletteG1Index(palette);
            const auto* element = image.has_value() ? GfxGetG1Element(*image) : nullptr;
            if (element != nullptr)
                GfxDrawSpriteSoftware(rt, ImageId(*image), { -element->xOffset, PaletteToRow(palette) - element->yOffset });
        }
        if (const auto* blend = GetBlendColourMap(); blend != nullptr)
            std::memcpy(pixels.data() + kBlendRow * 256, blend, 256 * 256);
        glActiveTexture(GL_TEXTURE1);
        _paletteTexture = CreateTexture(GL_RED, 256, kPaletteRows, pixels.data());
        _palettesLoaded = true;
    }

    /** Coordinates of the screen, y goes down. The texture coordinates go up, as usual in OpenGL. */
    void DrawArea(int32_t left, int32_t top, int32_t right, int32_t bottom, float u1, float v1, float u2, float v2)
    {
        const float x1 = left * 2.0f / _width - 1;
        const float x2 = right * 2.0f / _width - 1;
        const float y1 = 1 - top * 2.0f / _height;
        const float y2 = 1 - bottom * 2.0f / _height;
        const ScreenVertex vertices[] = { { x1, y1, u1, v1 }, { x2, y1, u2, v1 }, { x1, y2, u1, v2 }, { x2, y2, u2, v2 } };
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glDisableVertexAttribArray(2);
        glDisableVertexAttribArray(3);
        glEnableVertexAttribArray(0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(ScreenVertex), &vertices[0].x);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(ScreenVertex), &vertices[0].u);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }

    static void WriteQuad(Vertex* v, const Command& c, int16_t order)
    {
        const bool fixedColour = c.kind == Kind::mask && c.values[3] == 1;
        const uint16_t u2 = c.u + (fixedColour ? 0 : c.uvWidth);
        const uint16_t v2 = c.v + (fixedColour ? 0 : c.uvHeight);
        const uint16_t maskU2 = c.maskU + c.uvWidth;
        const uint16_t maskV2 = c.maskV + c.uvHeight;
        const auto set = [&](Vertex& target, int16_t x, int16_t y, uint16_t u, uint16_t w, uint16_t mu, uint16_t mv) {
            target.x = x;
            target.y = y;
            target.order = order;
            target.unused = 0;
            target.u = u;
            target.v = w;
            target.maskU = mu;
            target.maskV = mv;
            std::memcpy(target.values, c.values, 4);
        };
        set(v[0], c.left, c.top, c.u, c.v, c.maskU, c.maskV);
        set(v[1], c.right, c.top, u2, c.v, maskU2, c.maskV);
        set(v[2], c.left, c.bottom, c.u, v2, c.maskU, maskV2);
        set(v[3], c.right, c.bottom, u2, v2, maskU2, maskV2);
    }

    void Flush()
    {
        auto& commands = _context.GetCommands();
        for (size_t first = 0; first < commands.size(); first += kMaxCommands)
            Flush(commands.data() + first, std::min(kMaxCommands, commands.size() - first));
        commands.clear();
    }

    void Flush(const Command* commands, size_t count)
    {
        // The first picture is empty and older than the files of the game
        if (!_palettesLoaded && GfxGetG1Element(ImageIndex{ SPR_PALETTE_BLACK }) != nullptr)
            LoadPalettes();

        struct Group
        {
            uint32_t key;
            size_t first, count;
        };
        const auto getKey = [](const Command& c) {
            return (static_cast<uint32_t>(c.kind) << 16) | (c.atlas << 8) | (c.kind == Kind::mask ? c.maskAtlas : 0);
        };
        std::vector<Group> groups;
        for (size_t i = 0; i < count; i++)
        {
            const auto key = getKey(commands[i]);
            if (!IsOpaque(commands[i].kind))
                continue;
            auto group = std::find_if(groups.begin(), groups.end(), [key](const Group& g) { return g.key == key; });
            if (group == groups.end())
                group = groups.insert(groups.end(), { key, 0, 0 });
            group->count++;
        }
        size_t next = 0;
        for (auto& group : groups)
        {
            group.first = next;
            next += group.count;
            group.count = 0;
        }

        _vertices.resize(count * 4);
        for (size_t i = count; i-- > 0;)
        {
            const auto& command = commands[i];
            if (!IsOpaque(command.kind))
                continue;
            const auto key = getKey(command);
            auto group = std::find_if(groups.begin(), groups.end(), [key](const Group& g) { return g.key == key; });
            WriteQuad(&_vertices[(group->first + group->count++) * 4], command, static_cast<int16_t>(i));
        }
        const size_t numOpaque = groups.size();
        for (size_t i = 0; i < count; i++)
        {
            const auto& command = commands[i];
            if (IsOpaque(command.kind))
                continue;
            const auto key = getKey(command);
            if (groups.size() == numOpaque || groups.back().key != key)
                groups.push_back({ key, next, 0 });
            WriteQuad(&_vertices[next++ * 4], command, static_cast<int16_t>(i));
            groups.back().count++;
        }

        glBindFramebuffer(GL_FRAMEBUFFER, _framebuffers[_current]);
        glViewport(0, 0, _width, _height);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_TRUE);
        glClear(GL_DEPTH_BUFFER_BIT);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, _paletteTexture);

        glBindBuffer(GL_ARRAY_BUFFER, _vertexBuffer);
        glBufferData(GL_ARRAY_BUFFER, count * 4 * sizeof(Vertex), _vertices.data(), GL_STREAM_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, _indexBuffer);
        for (GLuint i = 0; i < 4; i++)
            glEnableVertexAttribArray(i);

        for (const auto& group : groups)
        {
            const auto kind = group.key >> 16;
            if (!IsOpaque(static_cast<Kind>(kind)))
                glDepthMask(GL_FALSE);
            _programs[kind].Use();
            glUniform4f(
                _scaleUniforms[kind], 2.0f / _width, 2.0f / _height, 2.0f / 32768.0f,
                1.0f / (static_cast<float>(kUnits) * kAtlasSize));
            glActiveTexture(GL_TEXTURE2);
            glBindTexture(GL_TEXTURE_2D, _atlases.GetTexture(group.key & 0xFF));
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, _atlases.GetTexture((group.key >> 8) & 0xFF));
            for (size_t done = 0; done < group.count; done += kQuadsPerDraw)
            {
                const auto* base = reinterpret_cast<const uint8_t*>((group.first + done) * 4 * sizeof(Vertex));
                glVertexAttribPointer(0, 4, GL_SHORT, GL_FALSE, sizeof(Vertex), base + offsetof(Vertex, x));
                glVertexAttribPointer(1, 2, GL_UNSIGNED_SHORT, GL_FALSE, sizeof(Vertex), base + offsetof(Vertex, u));
                glVertexAttribPointer(2, 2, GL_UNSIGNED_SHORT, GL_FALSE, sizeof(Vertex), base + offsetof(Vertex, maskU));
                glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_FALSE, sizeof(Vertex), base + offsetof(Vertex, values));
                const auto quads = std::min(kQuadsPerDraw, group.count - done);
                glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(quads * 6), GL_UNSIGNED_SHORT, nullptr);
            }
        }
        glDepthMask(GL_TRUE);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    }

    void Show()
    {
        VITA_MEASURE(present);
        const bool isEnlarged = _shownPicture != 0;
        if (isEnlarged)
        {
            glBindFramebuffer(GL_FRAMEBUFFER, _shownFramebuffer);
            glViewport(0, 0, _width, _height);
        }
        else
        {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(0, 0, kScreenWidth, kScreenHeight);
        }
        glDisable(GL_DEPTH_TEST);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, _colourTexture);
        if (_coloursChanged)
        {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 1, GL_RGBA, GL_UNSIGNED_BYTE, _colours.data());
            _coloursChanged = false;
        }
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, _pictures[_current]);
        _showProgram.Use();
        DrawArea(0, 0, _width, _height, 0, 1, 1, 0);

        ShowWeather();
        ShowCursor();
        if (isEnlarged)
        {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(0, 0, kScreenWidth, kScreenHeight);
            glBindTexture(GL_TEXTURE_2D, _shownPicture);
            _enlargeProgram.Use();
            const float scale = static_cast<float>(kScreenWidth) / _width;
            glUniform4f(_enlargeSize, static_cast<float>(_width), static_cast<float>(_height), 0.5f / scale, scale);
            DrawArea(0, 0, _width, _height, 0, 1, 1, 0);
        }
        vglSwapBuffers(GL_TRUE); // with the keyboard of the system, if it is open
    }

    void ShowWeather()
    {
        if (_weather.areas.empty())
            return;
        _weatherProgram.Use();
        for (const auto& area : _weather.areas)
        {
            auto& texture = _weatherTextures[area.pattern];
            if (texture == 0)
            {
                // Two bytes for the size, then the position and the colour of the only pixel in each line
                uint8_t pixels[kWeatherSize * kWeatherSize]{};
                for (int32_t y = 0; y < std::min<int32_t>(area.pattern[1], kWeatherSize); y++)
                {
                    const auto x = area.pattern[2 + y * 2];
                    if (x < kWeatherSize)
                        pixels[y * kWeatherSize + x] = area.pattern[3 + y * 2];
                }
                texture = CreateTexture(GL_RED, kWeatherSize, kWeatherSize, pixels);
            }
            glBindTexture(GL_TEXTURE_2D, texture);
            constexpr float kScale = 1.0f / kWeatherSize;
            const float u = (area.xStart & (kWeatherSize - 1)) * kScale;
            const float v = (area.yStart & (kWeatherSize - 1)) * kScale;
            DrawArea(
                area.x, area.y, area.x + area.width, area.y + area.height, u, v, u + area.width * kScale,
                v + area.height * kScale);
        }
    }

    void ShowCursor()
    {
        const auto id = _uiContext.GetCursor();
        if (!VitaInput::ShouldDrawCursor() || id >= CursorID::count)
            return;
        constexpr int32_t kSize = VitaCursor::kSize;
        auto& texture = _cursorTextures[EnumValue(id)];
        if (texture == 0)
        {
            uint32_t pixels[kSize * kSize];
            if (!VitaCursor::GetPixels(id, pixels))
                return;
            texture = CreateTexture(GL_RGBA, kSize, kSize, pixels);
        }
        glBindTexture(GL_TEXTURE_2D, texture);
        const auto position = ContextGetCursorPositionScaled() - VitaCursor::GetHotSpot(id);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        _copyProgram.Use();
        DrawArea(position.x, position.y, position.x + kSize, position.y + kSize, 0, 0, 1, 1);
        glDisable(GL_BLEND);
    }
};

std::unique_ptr<IDrawingEngine> Ui::CreateOpenGLDrawingEngine(IUiContext& uiContext)
{
    return std::make_unique<VitaGLDrawingEngine>(uiContext);
}

#endif
