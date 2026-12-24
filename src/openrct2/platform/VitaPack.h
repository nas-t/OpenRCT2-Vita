/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#ifdef __vita__

    #include <cstdint>
    #include <functional>
    #include <optional>
    #include <string>
    #include <string_view>
    #include <vector>

/**
 * Opening a file in a folder with hundreds of files takes up to 100 ms on the memory card, and loading
 * a park opens hundreds of them. So many small files are kept in one large file:
 *
 *  - app0:data/object.pack has the objects of OpenRCT2. It is made by vita/pack.py.
 *  - ux0:data/OpenRCT2/objdata.cache collects each file of RCT2's ObjData folder when it is first used.
 *
 * Both are a sequence of: "ORPK", length of the path, length of the data (32 bit each), path, data.
 */
namespace OpenRCT2::VitaPack
{
    struct Entry
    {
        int handle;
        uint64_t offset;
        uint64_t size;
    };

    std::optional<Entry> Find(std::string_view path);

    /** Files of RCT2 that are worth to be copied into the cache. */
    bool IsCached(std::string_view path);
    void Store(std::string_view path, const std::vector<uint8_t>& data);

    /** Forgets the copy of a file if the original has another size by now. */
    void CheckSize(std::string_view path, uint64_t size);

    /** Lists the files and folders in a folder of object.pack. */
    void List(std::string_view folder, const std::function<void(const std::string& name, bool isFolder, uint64_t size)>& callback);

    /** Reads from a position of an open file. Returns the number of bytes. */
    uint64_t ReadAt(int& handle, const std::string& path, void* target, uint64_t length, uint64_t position);
} // namespace OpenRCT2::VitaPack

#endif
