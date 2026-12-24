/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#ifdef __vita__

    #include "Platform.h"

    #include "../Date.h"
    #include "../Diagnostic.h"
    #include "../core/File.h"
    #include "../core/Path.hpp"
    #include "../core/String.hpp"
    #include "../drawing/Font.h"
    #include "../localisation/Currency.h"
    #include "../localisation/Language.h"
    #include "../core/IStream.hpp"
    #include "VitaPack.h"
    #include "VitaStats.h"

    #include <algorithm>
    #include <cstring>
    #include <ctime>
    #include <memory>
    #include <psp2/apputil.h>
    #include <psp2/io/fcntl.h>
    #include <psp2/io/stat.h>
    #include <psp2/kernel/rng.h>
    #include <psp2/system_param.h>
    #include <sys/stat.h>
    #include <sys/time.h>

// OpenSSL finds no source of random numbers on the Vita, and libzip opens no file without them.
// The linker redirects the calls to this function (--wrap).
extern "C" int __wrap_RAND_bytes(unsigned char* buffer, int length)
{
    for (int offset = 0; offset < length; offset += 64)
    {
        if (sceKernelGetRandomNumber(buffer + offset, std::min(length - offset, 64)) < 0)
            return 0;
    }
    return 1;
}

namespace OpenRCT2::Platform
{
    // Everything the user owns: configuration, saved games and the RCT2 files.
    static constexpr const char* kUserRoot = "ux0:data";
    static constexpr const char* kRCT2Path = "ux0:data/OpenRCT2/RCT2";
    static constexpr const char* kRCT1Path = "ux0:data/OpenRCT2/RCT1";
    static constexpr const char* kFontPath = "ux0:data/OpenRCT2/font";

    static int32_t GetSystemParam(unsigned int id, int32_t fallback)
    {
        static const bool initialised = [] {
            SceAppUtilInitParam init{};
            SceAppUtilBootParam boot{};
            // Fails harmlessly if SDL has already done it.
            sceAppUtilInit(&init, &boot);
            return true;
        }();
        (void)initialised;

        int value{};
        return sceAppUtilSystemParamGetInt(id, &value) < 0 ? fallback : value;
    }

    static int32_t GetSystemLanguage()
    {
        return GetSystemParam(SCE_SYSTEM_PARAM_ID_LANG, SCE_SYSTEM_PARAM_LANG_ENGLISH_GB);
    }

    std::string GetEnvironmentVariable(std::string_view name)
    {
        return String::toStd(getenv(std::string(name).c_str()));
    }

    std::string GetFolderPath(SpecialFolder folder)
    {
        switch (folder)
        {
            case SpecialFolder::userCache:
            case SpecialFolder::userConfig:
            case SpecialFolder::userData:
            case SpecialFolder::userHome:
                return kUserRoot;
            default:
                return std::string();
        }
    }

    std::string GetDocsPath()
    {
        return "app0:doc";
    }

    std::string GetInstallPath()
    {
        return "app0:data";
    }

    std::string GetCurrentExecutablePath()
    {
        return "app0:eboot.bin";
    }

    std::string FormatShortDate(std::time_t timestamp)
    {
        char date[20];
        const char* format = "%d.%m.%Y";
        switch (GetLocaleDateFormat())
        {
            case DATE_FORMAT_MONTH_DAY_YEAR:
                format = "%m/%d/%Y";
                break;
            case DATE_FORMAT_YEAR_MONTH_DAY:
                format = "%Y-%m-%d";
                break;
        }
        std::strftime(date, sizeof(date), format, std::localtime(&timestamp));
        return std::string(date);
    }

    std::string FormatTime(std::time_t timestamp)
    {
        char time[20];
        std::strftime(time, sizeof(time), "%X", std::localtime(&timestamp));
        return std::string(time);
    }

    bool IsColourTerminalSupported()
    {
        return false;
    }

    bool IsRunningInWine()
    {
        return false;
    }

    bool FindApp(std::string_view app, std::string* output)
    {
        return false;
    }

    int32_t Execute(const char* args[], std::string* output)
    {
        LOG_WARNING("The PS Vita cannot execute other programs.");
        return -1;
    }

    uint64_t GetLastModified(std::string_view path)
    {
        struct stat statInfo{};
        return stat(std::string(path).c_str(), &statInfo) == 0 ? statInfo.st_mtime : 0;
    }

    uint64_t GetFileSize(std::string_view path)
    {
        struct stat statInfo{};
        return stat(std::string(path).c_str(), &statInfo) == 0 ? statInfo.st_size : 0;
    }

    time_t FileGetModifiedTime(u8string_view path)
    {
        struct stat statInfo{};
        return stat(u8string(path).c_str(), &statInfo) == 0 ? statInfo.st_mtime : 100;
    }

    // The memory card is formatted with exFAT and app0: is mounted from it, so
    // the case of a name never matters.
    bool ShouldIgnoreCase()
    {
        return true;
    }

    std::string ResolveCasing(std::string_view path, bool fileExists)
    {
        return fileExists ? std::string(path) : std::string();
    }

    bool IsPathSeparator(char c)
    {
        return c == '/';
    }

    bool RequireNewWindow(bool openGL)
    {
        return false;
    }

    std::string GetUsername()
    {
        return std::string();
    }

    uint16_t GetLocaleLanguage()
    {
        const char* locale = "en-GB";
        switch (GetSystemLanguage())
        {
            case SCE_SYSTEM_PARAM_LANG_ENGLISH_US:
                locale = "en-US";
                break;
            case SCE_SYSTEM_PARAM_LANG_FRENCH:
                locale = "fr-FR";
                break;
            case SCE_SYSTEM_PARAM_LANG_SPANISH:
                locale = "es-ES";
                break;
            case SCE_SYSTEM_PARAM_LANG_GERMAN:
                locale = "de-DE";
                break;
            case SCE_SYSTEM_PARAM_LANG_ITALIAN:
                locale = "it-IT";
                break;
            case SCE_SYSTEM_PARAM_LANG_DUTCH:
                locale = "nl-NL";
                break;
            case SCE_SYSTEM_PARAM_LANG_PORTUGUESE_PT:
            case SCE_SYSTEM_PARAM_LANG_PORTUGUESE_BR:
                locale = "pt-BR";
                break;
            case SCE_SYSTEM_PARAM_LANG_FINNISH:
                locale = "fi-FI";
                break;
            case SCE_SYSTEM_PARAM_LANG_SWEDISH:
                locale = "sv-SE";
                break;
            case SCE_SYSTEM_PARAM_LANG_DANISH:
                locale = "da-DK";
                break;
            case SCE_SYSTEM_PARAM_LANG_NORWEGIAN:
                locale = "nb-NO";
                break;
            case SCE_SYSTEM_PARAM_LANG_POLISH:
                locale = "pl-PL";
                break;
            case SCE_SYSTEM_PARAM_LANG_TURKISH:
                locale = "tr-TR";
                break;
            case SCE_SYSTEM_PARAM_LANG_RUSSIAN:
                locale = "ru-RU";
                break;
                // Japanese, Korean and Chinese need a font that the user has to
                // supply first, so they are not chosen automatically.
        }
        const auto id = LanguageGetIDFromLocale(locale);
        return id == LANGUAGE_UNDEFINED ? LANGUAGE_ENGLISH_UK : id;
    }

    CurrencyType GetLocaleCurrency()
    {
        switch (GetSystemLanguage())
        {
            case SCE_SYSTEM_PARAM_LANG_ENGLISH_US:
                return CurrencyType::dollars;
            case SCE_SYSTEM_PARAM_LANG_JAPANESE:
                return CurrencyType::yen;
            case SCE_SYSTEM_PARAM_LANG_KOREAN:
                return CurrencyType::won;
            case SCE_SYSTEM_PARAM_LANG_RUSSIAN:
                return CurrencyType::rouble;
            case SCE_SYSTEM_PARAM_LANG_SWEDISH:
                return CurrencyType::krona;
            case SCE_SYSTEM_PARAM_LANG_FRENCH:
            case SCE_SYSTEM_PARAM_LANG_SPANISH:
            case SCE_SYSTEM_PARAM_LANG_GERMAN:
            case SCE_SYSTEM_PARAM_LANG_ITALIAN:
            case SCE_SYSTEM_PARAM_LANG_DUTCH:
            case SCE_SYSTEM_PARAM_LANG_PORTUGUESE_PT:
            case SCE_SYSTEM_PARAM_LANG_FINNISH:
                return CurrencyType::euros;
            default:
                return CurrencyType::pounds;
        }
    }

    MeasurementFormat GetLocaleMeasurementFormat()
    {
        return GetSystemLanguage() == SCE_SYSTEM_PARAM_LANG_ENGLISH_US ? MeasurementFormat::imperial
                                                                       : MeasurementFormat::metric;
    }

    TemperatureUnit GetLocaleTemperatureFormat()
    {
        return GetSystemLanguage() == SCE_SYSTEM_PARAM_LANG_ENGLISH_US ? TemperatureUnit::fahrenheit
                                                                       : TemperatureUnit::celsius;
    }

    uint8_t GetLocaleDateFormat()
    {
        switch (GetSystemParam(SCE_SYSTEM_PARAM_ID_DATE_FORMAT, SCE_SYSTEM_PARAM_DATE_FORMAT_DDMMYYYY))
        {
            case SCE_SYSTEM_PARAM_DATE_FORMAT_MMDDYYYY:
                return DATE_FORMAT_MONTH_DAY_YEAR;
            case SCE_SYSTEM_PARAM_DATE_FORMAT_YYYYMMDD:
                return DATE_FORMAT_YEAR_MONTH_DAY;
            default:
                return DATE_FORMAT_DAY_MONTH_YEAR;
        }
    }

    bool ProcessIsElevated()
    {
        return false;
    }

    bool LockSingleInstance()
    {
        return true;
    }

    int32_t GetDrives()
    {
        return 0;
    }

    datetime64 GetDatetimeNowUTC()
    {
        constexpr datetime64 kEpochAsTicks = 621355968000000000;

        struct timeval tv;
        gettimeofday(&tv, nullptr);
        return kEpochAsTicks + static_cast<uint64_t>(tv.tv_sec) * 10000000uLL + tv.tv_usec * 10;
    }

    u8string StrDecompToPrecomp(u8string_view input)
    {
        return u8string(input);
    }

    bool HandleSpecialCommandLineArgument(const char* argument)
    {
        return false;
    }

    SteamPaths GetSteamPaths()
    {
        return {};
    }

    std::vector<std::string> GetSearchablePathsRCT1()
    {
        return { kRCT1Path };
    }

    std::vector<std::string> GetSearchablePathsRCT2()
    {
        return { kRCT2Path };
    }

    #ifndef DISABLE_TTF
    // The system fonts are encrypted, so languages without a sprite font need
    // a TrueType font that the user puts there.
    std::string GetFontPath(const TTFFontDescriptor& font)
    {
        auto path = Path::Combine(kFontPath, font.filename);
        return File::Exists(path) ? path : std::string();
    }
    #endif

    /**
     * Every file that is only read uses this "asset" interface. The C library reads blocks of 1 KB and
     * needs several system calls to open a file, which made loading a park very slow.
     */
    struct VitaFile
    {
        static constexpr uint64_t kBufferSize = 32 * 1024;

        SceUID handle{};
        std::string path;
        uint64_t offset{};
        std::vector<uint8_t> content; // if it was read as a whole
        bool shared{};                // the handle belongs to a pack
        uint64_t size{};
        uint64_t position{};
        uint64_t bufferStart{};
        uint64_t bufferLength{};
        std::unique_ptr<uint8_t[]> buffer;
    };

    AssetCheckResult CheckAssetDirectoryExists(u8string_view)
    {
        return AssetCheckResult::notApplicable;
    }

    AssetCheckResult CheckAssetExists(u8string_view)
    {
        return AssetCheckResult::notApplicable;
    }

    static uint64_t ReadBlock(VitaFile* file, uint8_t* target, uint64_t length, uint64_t position);

    AssetFileOpenResult OpenAssetFile(u8string_view path)
    {
        VITA_MEASURE(open);
        const AssetFileOpenResult failure{ AssetCheckResult::notApplicable, nullptr, 0 };
        if (const auto entry = VitaPack::Find(path); entry.has_value())
        {
            auto* file = new VitaFile;
            file->handle = entry->handle;
            file->shared = true;
            file->offset = entry->offset;
            file->size = entry->size;
            return { AssetCheckResult::found, file, file->size };
        }

        const auto handle = sceIoOpen(u8string(path).c_str(), SCE_O_RDONLY, 0);
        if (handle < 0)
            return failure;

        SceIoStat info;
        if (sceIoGetstatByFd(handle, &info) < 0 || !SCE_S_ISREG(info.st_mode))
        {
            sceIoClose(handle);
            return failure;
        }

        auto* file = new VitaFile;
        file->handle = handle;
        file->path = path;
        file->size = info.st_size;
        if (VitaPack::IsCached(path))
        {
            file->content.resize(static_cast<size_t>(file->size));
            if (ReadBlock(file, file->content.data(), file->size, 0) == file->size)
                VitaPack::Store(path, file->content);
            else
                file->content.clear();
        }
        return { AssetCheckResult::found, file, file->size };
    }

    void CloseAssetFile(AssetHandle handle)
    {
        auto* file = static_cast<VitaFile*>(handle);
        if (!file->shared)
            sceIoClose(file->handle);
        delete file;
    }

    uint64_t GetAssetPosition(AssetHandle handle)
    {
        return static_cast<VitaFile*>(handle)->position;
    }

    void SeekAsset(AssetHandle handle, int64_t offset, StreamSeekOrigin origin)
    {
        auto* file = static_cast<VitaFile*>(handle);
        int64_t base = 0;
        if (origin == StreamSeekOrigin::current)
            base = file->position;
        else if (origin == StreamSeekOrigin::end)
            base = file->size;
        file->position = std::max<int64_t>(base + offset, 0);
    }

    static uint64_t ReadBlock(VitaFile* file, uint8_t* target, uint64_t length, uint64_t position)
    {
        return VitaPack::ReadAt(file->handle, file->path, target, length, file->offset + position);
    }

    uint64_t ReadAsset(AssetHandle handle, void* target, uint64_t length)
    {
        auto* file = static_cast<VitaFile*>(handle);
        auto* bytes = static_cast<uint8_t*>(target);
        if (!file->content.empty())
        {
            const auto count = file->position < file->size ? std::min(length, file->size - file->position) : 0;
            std::memcpy(bytes, file->content.data() + file->position, static_cast<size_t>(count));
            file->position += count;
            return count;
        }
        uint64_t done = 0;
        while (done < length && file->position < file->size)
        {
            const auto wanted = length - done;
            if (file->position >= file->bufferStart && file->position < file->bufferStart + file->bufferLength)
            {
                const auto offset = file->position - file->bufferStart;
                const auto count = std::min(wanted, file->bufferLength - offset);
                std::memcpy(bytes + done, file->buffer.get() + offset, static_cast<size_t>(count));
                done += count;
                file->position += count;
            }
            else if (wanted >= VitaFile::kBufferSize || (file->position == 0 && wanted >= file->size))
            {
                const auto count = ReadBlock(file, bytes + done, std::min(wanted, file->size - file->position), file->position);
                if (count == 0)
                    break;
                done += count;
                file->position += count;
            }
            else
            {
                if (file->buffer == nullptr)
                    file->buffer = std::make_unique_for_overwrite<uint8_t[]>(std::min(file->size, VitaFile::kBufferSize));
                file->bufferStart = file->position;
                file->bufferLength = ReadBlock(
                    file, file->buffer.get(), std::min(file->size - file->position, VitaFile::kBufferSize),
                    file->position);
                if (file->bufferLength == 0)
                    break;
            }
        }
        return done;
    }

    uint64_t TryReadAsset(AssetHandle handle, void* target, uint64_t length)
    {
        return ReadAsset(handle, target, length);
    }

    u8string GetAssetPath()
    {
        return {};
    }
} // namespace OpenRCT2::Platform

#endif // __vita__
