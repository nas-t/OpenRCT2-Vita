/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#ifdef __vita__

    #include "VitaPack.h"

    #include "VitaStats.h"

    #include <algorithm>
    #include <cstring>
    #include <mutex>
    #include <psp2/io/fcntl.h>
    #include <psp2/io/stat.h>
    #include <set>
    #include <unordered_map>

namespace OpenRCT2::VitaPack
{
    static constexpr const char* kObjects = "app0:data/object.pack";
    static constexpr const char* kCache = "ux0:data/OpenRCT2/objdata.cache";
    static constexpr std::string_view kObjData = "ux0:data/OpenRCT2/RCT2/ObjData/";
    static constexpr char kMagic[4] = { 'O', 'R', 'P', 'K' };
    static constexpr uint64_t kLargestEntry = 64 * 1024 * 1024;

    struct Header
    {
        char magic[4];
        uint32_t pathLength;
        uint32_t size;
    };

    struct Pack
    {
        std::string path;
        SceUID handle = -1;
        uint64_t end{};
        std::unordered_map<std::string, Entry> entries;
    };

    static std::mutex _mutex;
    static Pack _objects;
    static Pack _cache;

    uint64_t ReadAt(int& handle, const std::string& path, void* target, uint64_t length, uint64_t position)
    {
        VITA_MEASURE(read);
        uint64_t done = 0;
        bool reopened = false;
        while (done < length)
        {
            const auto count = sceIoPread(
                handle, static_cast<uint8_t*>(target) + done, static_cast<SceSize>(length - done), position + done);
            if (count > 0)
            {
                done += count;
                continue;
            }
            // The system closes files on the memory card while the console sleeps.
            if (count == 0 || reopened)
                break;
            reopened = true;
            const auto newHandle = sceIoOpen(path.c_str(), SCE_O_RDONLY, 0);
            if (newHandle < 0)
                break;
            sceIoClose(handle);
            handle = newHandle;
        }
        return done;
    }

    // Reads the headers in blocks, as each system call takes time. The data between them is skipped.
    static void Open(Pack& pack, const char* path, int flags)
    {
        pack.path = path;
        pack.handle = sceIoOpen(path, flags, 0666);
        if (pack.handle < 0)
            return;

        const auto fileSize = static_cast<uint64_t>(std::max<SceOff>(sceIoLseek(pack.handle, 0, SCE_SEEK_END), 0));
        std::vector<uint8_t> block(64 * 1024);
        uint64_t blockStart = 0, blockLength = 0;
        const auto peek = [&](uint64_t position, uint64_t length) -> const uint8_t* {
            if (position < blockStart || position + length > blockStart + blockLength)
            {
                blockStart = position;
                blockLength = ReadAt(pack.handle, pack.path, block.data(), std::min<uint64_t>(block.size(), fileSize - position), position);
                if (blockLength < length)
                    return nullptr;
            }
            return block.data() + (position - blockStart);
        };

        while (pack.end + sizeof(Header) <= fileSize)
        {
            const auto* data = peek(pack.end, sizeof(Header));
            if (data == nullptr)
                break;
            Header header;
            std::memcpy(&header, data, sizeof(header));
            const auto offset = pack.end + sizeof(Header) + header.pathLength;
            // An entry that was not written completely ends the list and is overwritten later.
            if (std::memcmp(header.magic, kMagic, sizeof(kMagic)) != 0 || header.pathLength > 1024
                || header.size > kLargestEntry || offset + header.size > fileSize)
                break;
            data = peek(pack.end + sizeof(Header), header.pathLength);
            if (data == nullptr)
                break;
            std::string name(reinterpret_cast<const char*>(data), header.pathLength);
            pack.entries.insert_or_assign(std::move(name), Entry{ pack.handle, offset, header.size });
            pack.end = offset + header.size;
        }
    }

    static void OpenOnce()
    {
        static bool opened = false;
        if (opened)
            return;
        opened = true;
        Open(_objects, kObjects, SCE_O_RDONLY);
        Open(_cache, kCache, SCE_O_RDWR | SCE_O_CREAT);
    }

    bool IsCached(std::string_view path)
    {
        return path.starts_with(kObjData);
    }

    static Pack* PackFor(std::string_view path)
    {
        if (path.starts_with("app0:data/object/"))
            return &_objects;
        return IsCached(path) ? &_cache : nullptr;
    }

    std::optional<Entry> Find(std::string_view path)
    {
        auto* pack = PackFor(path);
        if (pack == nullptr)
            return std::nullopt;
        std::lock_guard lock(_mutex);
        OpenOnce();
        const auto it = pack->entries.find(std::string(path));
        if (it == pack->entries.end())
            return std::nullopt;

        // Checks the file here, where it can be opened again for all entries.
        char byte;
        const auto old = pack->handle;
        if (ReadAt(pack->handle, pack->path, &byte, 1, it->second.offset) != 1 && it->second.size != 0)
            return std::nullopt;
        if (pack->handle != old)
        {
            for (auto& [name, entry] : pack->entries)
                entry.handle = pack->handle;
        }
        return it->second;
    }

    void Store(std::string_view path, const std::vector<uint8_t>& data)
    {
        if (data.empty() || data.size() > kLargestEntry)
            return;

        Header header{ {}, static_cast<uint32_t>(path.size()), static_cast<uint32_t>(data.size()) };
        std::memcpy(header.magic, kMagic, sizeof(kMagic));
        std::vector<uint8_t> block(sizeof(Header) + path.size());
        std::memcpy(block.data(), &header, sizeof(Header));
        std::memcpy(block.data() + sizeof(Header), path.data(), path.size());

        std::lock_guard lock(_mutex);
        OpenOnce();
        if (_cache.handle < 0 || _cache.entries.contains(std::string(path)))
            return;
        // The data first: without its header, an unfinished entry is not valid.
        const auto offset = _cache.end + block.size();
        if (sceIoPwrite(_cache.handle, data.data(), data.size(), offset) != static_cast<int>(data.size())
            || sceIoPwrite(_cache.handle, block.data(), block.size(), _cache.end) != static_cast<int>(block.size()))
            return;
        _cache.entries.emplace(path, Entry{ _cache.handle, offset, data.size() });
        _cache.end = offset + data.size();
    }

    void CheckSize(std::string_view path, uint64_t size)
    {
        if (!IsCached(path))
            return;
        std::lock_guard lock(_mutex);
        OpenOnce();
        const auto it = _cache.entries.find(std::string(path));
        if (it != _cache.entries.end() && it->second.size != size)
            _cache.entries.erase(it);
    }

    void List(std::string_view folder, const std::function<void(const std::string&, bool, uint64_t)>& callback)
    {
        std::string prefix(folder);
        if (!prefix.ends_with('/'))
            prefix += '/';
        if (!prefix.starts_with("app0:data/object/"))
            return;

        std::lock_guard lock(_mutex);
        OpenOnce();
        std::set<std::string> folders;
        for (const auto& [path, entry] : _objects.entries)
        {
            if (!path.starts_with(prefix))
                continue;
            const auto name = path.substr(prefix.size());
            if (const auto slash = name.find('/'); slash != std::string::npos)
                folders.insert(name.substr(0, slash));
            else
                callback(name, false, entry.size);
        }
        for (const auto& name : folders)
            callback(name, true, 0);
    }
} // namespace OpenRCT2::VitaPack

#endif // __vita__
