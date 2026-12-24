/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "Zip.h"

#include "IStream.hpp"

#ifndef __ANDROID__
    #include <zip.h>
#endif
#ifdef __vita__
    #include "../platform/VitaStats.h"
    #include "File.h"
    #include "FileStream.h"
#endif

using namespace OpenRCT2;

static std::string NormalisePath(std::string_view path)
{
    std::string result;
    if (!path.empty())
    {
        result.reserve(path.size());
        for (auto ch : path)
        {
            if (ch == '\\')
            {
                result += '/';
            }
            else
            {
                result += ch;
            }
        }
    }
    return result;
}

/**
 * Normalises both the given path and the stored paths and finds the first match.
 */
std::optional<size_t> IZipArchive::GetIndexFromPath(std::string_view path) const
{
    auto normalisedPath = NormalisePath(path);
    if (!normalisedPath.empty())
    {
        auto numFiles = GetNumFiles();
        for (size_t i = 0; i < numFiles; i++)
        {
            auto normalisedZipPath = NormalisePath(GetFileName(i));
            if (normalisedZipPath == normalisedPath)
            {
                return i;
            }
        }
    }
    return std::nullopt;
}

bool IZipArchive::Exists(std::string_view path) const
{
    return GetIndexFromPath(path).has_value();
}

#ifndef __ANDROID__

class ZipArchive final : public IZipArchive
{
private:
    zip_t* _zip;
    ZipAccess _access;
    std::vector<std::vector<uint8_t>> _writeBuffers;

    #ifdef __vita__
    // Small archives are kept in memory. Reading it in one go is much faster than many small reads.
    std::string _path;
    std::vector<uint8_t> _fileData;
    zip_source_t* _source{};
    std::unique_ptr<FileStream> _file;

public:
    ZipArchive(std::string_view path, ZipAccess access)
        : _access(access)
        , _path(path)
    {
        VITA_MEASURE(zip);
        if (access == ZipAccess::read)
            _file = std::make_unique<FileStream>(path, FileMode::open);
        else if (File::Exists(path))
            _fileData = File::ReadAllBytes(path);

        zip_error_t error;
        zip_error_init(&error);
        if (_file != nullptr && _file->GetLength() <= kLargestInMemory)
        {
            _fileData.resize(static_cast<size_t>(_file->GetLength()));
            _file->Read(_fileData.data(), _fileData.size());
            _file.reset();
        }
        if (_file != nullptr)
            _source = zip_source_function_create(ReadFile, this, &error);
        else
            _source = zip_source_buffer_create(_fileData.data(), _fileData.size(), 0, &error);
        if (_source == nullptr)
            throw IOException("Unable to open zip file.");

        int flags = ZIP_RDONLY;
        if (access == ZipAccess::write)
            flags = _fileData.empty() ? ZIP_CREATE | ZIP_TRUNCATE : 0;
        _zip = zip_open_from_source(_source, flags, &error);
        if (_zip == nullptr)
        {
            zip_source_free(_source);
            throw IOException(std::string("Unable to open zip file: ") + zip_error_strerror(&error));
        }
        zip_source_keep(_source);
    }

    ~ZipArchive() override
    {
        const bool closed = zip_close(_zip) == 0;
        if (!closed)
            zip_discard(_zip);
        else if (_access == ZipAccess::write)
            WriteBack();
        zip_source_free(_source);
    }

private:
    static constexpr uint64_t kLargestInMemory = 1024 * 1024;

    // Lets libzip read through FileStream, which also finds the files in object.pack.
    static zip_int64_t ReadFile(void* self, void* data, zip_uint64_t length, zip_source_cmd_t command)
    {
        auto& file = *static_cast<ZipArchive*>(self)->_file;
        switch (command)
        {
            case ZIP_SOURCE_OPEN:
                file.SetPosition(0);
                return 0;
            case ZIP_SOURCE_READ:
                return static_cast<zip_int64_t>(file.TryRead(data, length));
            case ZIP_SOURCE_CLOSE:
            case ZIP_SOURCE_FREE:
                return 0;
            case ZIP_SOURCE_STAT:
            {
                auto* info = static_cast<zip_stat_t*>(data);
                zip_stat_init(info);
                info->size = file.GetLength();
                info->valid = ZIP_STAT_SIZE;
                return sizeof(*info);
            }
            case ZIP_SOURCE_SEEK:
            {
                const auto offset = zip_source_seek_compute_offset(file.GetPosition(), file.GetLength(), data, length, nullptr);
                if (offset < 0)
                    return -1;
                file.SetPosition(offset);
                return 0;
            }
            case ZIP_SOURCE_TELL:
                return static_cast<zip_int64_t>(file.GetPosition());
            case ZIP_SOURCE_ERROR:
            {
                auto* codes = static_cast<int*>(data);
                codes[0] = ZIP_ER_READ;
                codes[1] = 0;
                return 2 * sizeof(int);
            }
            case ZIP_SOURCE_SUPPORTS:
                return zip_source_make_command_bitmap(
                    ZIP_SOURCE_OPEN, ZIP_SOURCE_READ, ZIP_SOURCE_CLOSE, ZIP_SOURCE_STAT, ZIP_SOURCE_ERROR, ZIP_SOURCE_FREE,
                    ZIP_SOURCE_SEEK, ZIP_SOURCE_TELL, ZIP_SOURCE_SUPPORTS, -1);
            default:
                return -1;
        }
    }

    void WriteBack()
    {
        zip_stat_t info;
        if (zip_source_stat(_source, &info) != 0 || !(info.valid & ZIP_STAT_SIZE) || zip_source_open(_source) != 0)
            return;
        std::vector<uint8_t> data(static_cast<size_t>(info.size));
        const auto length = zip_source_read(_source, data.data(), data.size());
        zip_source_close(_source);
        if (length != static_cast<zip_int64_t>(data.size()))
            return;
        try
        {
            File::WriteAllBytes(_path, data.data(), data.size());
        }
        catch (const std::exception&)
        {
        }
    }

public:
    #else
public:
    ZipArchive(std::string_view path, ZipAccess access)
    {
        auto zipOpenMode = ZIP_RDONLY;
        if (access == ZipAccess::write)
        {
            zipOpenMode = ZIP_CREATE;
        }

        int32_t error;
        _zip = zip_open(std::string(path).c_str(), zipOpenMode, &error);
        if (_zip == nullptr)
        {
            throw IOException("Unable to open zip file.");
        }

        _access = access;
    }

    ~ZipArchive() override
    {
        zip_close(_zip);
    }
    #endif

    size_t GetNumFiles() const override
    {
        return zip_get_num_entries(_zip, 0);
    }

    std::string GetFileName(size_t index) const override
    {
        std::string result;
        auto name = zip_get_name(_zip, index, ZIP_FL_ENC_GUESS);
        if (name != nullptr)
        {
            result = name;
        }
        return result;
    }

    uint64_t GetFileSize(size_t index) const override
    {
        zip_stat_t zipFileStat;
        if (zip_stat_index(_zip, index, 0, &zipFileStat) == ZIP_ER_OK)
        {
            return zipFileStat.size;
        }

        return 0;
    }

    std::vector<uint8_t> GetFileData(std::string_view path) const override
    {
        std::vector<uint8_t> result;
        auto index = GetIndexFromPath(path);
        if (index.has_value())
        {
            auto dataSize = GetFileSize(index.value());
            if (dataSize > 0 && dataSize < SIZE_MAX)
            {
                auto zipFile = zip_fopen_index(_zip, index.value(), 0);
                if (zipFile != nullptr)
                {
                    result.resize(static_cast<size_t>(dataSize));
                    uint64_t readBytes = zip_fread(zipFile, result.data(), dataSize);
                    if (readBytes != dataSize)
                    {
                        result = {};
                    }
                    zip_fclose(zipFile);
                }
            }
        }
        return result;
    }

    std::unique_ptr<IStream> GetFileStream(std::string_view path) const override
    {
        auto index = GetIndexFromPath(path);
        if (index.has_value())
        {
            return std::make_unique<ZipItemStream>(_zip, index.value());
        }
        return {};
    }

    void SetFileData(std::string_view path, std::vector<uint8_t>&& data) override
    {
        // Push buffer to an internal list as libzip requires access to it until the zip
        // handle is closed.
        _writeBuffers.push_back(std::move(data));
        const auto& writeBuffer = *_writeBuffers.rbegin();

        auto source = zip_source_buffer(_zip, writeBuffer.data(), writeBuffer.size(), 0);
        auto index = GetIndexFromPath(path);
        zip_int64_t res = 0;
        if (index.has_value())
        {
            res = zip_file_replace(_zip, index.value(), source, 0);
        }
        else
        {
            res = zip_file_add(_zip, path.data(), source, 0);
        }
        if (res == -1)
        {
            zip_source_free(source);
            throw std::runtime_error(std::string(zip_strerror(_zip)));
        }
    }

    void DeleteFile(std::string_view path) override
    {
        auto index = GetIndexFromPath(path);
        if (index.has_value())
        {
            zip_delete(_zip, index.value());
        }
        else
        {
            throw std::runtime_error("File does not exist.");
        }
    }

    void RenameFile(std::string_view path, std::string_view newPath) override
    {
        auto index = GetIndexFromPath(path);
        if (index)
        {
            zip_file_rename(_zip, *index, newPath.data(), ZIP_FL_ENC_GUESS);
        }
        else
        {
            throw std::runtime_error("File does not exist.");
        }
    }

private:
    class ZipItemStream final : public IStream
    {
    private:
        zip* _zip;
        zip_int64_t _index;
        zip_file_t* _zipFile{};
        zip_uint64_t _len{};
        zip_uint64_t _pos{};

    public:
        ZipItemStream(zip* zip, zip_int64_t index)
            : _zip(zip)
            , _index(index)
        {
            zip_stat_t zipFileStat{};
            if (zip_stat_index(_zip, _index, 0, &zipFileStat) == ZIP_ER_OK)
            {
                _len = zipFileStat.size;
            }
        }

        ~ZipItemStream() override
        {
            Close();
        }

        bool CanRead() const override
        {
            return true;
        }

        bool CanWrite() const override
        {
            return false;
        }

        uint64_t GetLength() const override
        {
            return _len;
        }

        uint64_t GetPosition() const override
        {
            return _pos;
        }

        void SetPosition(uint64_t position) override
        {
            if (position > _pos)
            {
                // Read to seek forwards
                Skip(position - _pos);
            }
            else if (position < _pos)
            {
                // Can not seek backwards, start from the beginning
                Reset();
                Skip(position);
            }
        }

        void Seek(int64_t offset, StreamSeekOrigin origin) override
        {
            switch (origin)
            {
                case StreamSeekOrigin::begin:
                    SetPosition(offset);
                    break;
                case StreamSeekOrigin::current:
                    SetPosition(_pos + offset);
                    break;
                case StreamSeekOrigin::end:
                    SetPosition(_len - offset);
                    break;
            }
        }

        void Read(void* buffer, uint64_t length) override
        {
            size_t readBytes = TryRead(buffer, length);
            if (readBytes != length)
            {
                throw IOException("Attempted to read past end of file.");
            }
        }

        void Write(const void* buffer, uint64_t length) override
        {
            throw IOException("Stream is read-only.");
        }

        uint64_t TryRead(void* buffer, uint64_t length) override
        {
            if (_zipFile == nullptr && !Reset())
            {
                return 0;
            }

            auto readBytes = zip_fread(_zipFile, buffer, length);
            if (readBytes < 0)
            {
                return 0;
            }

            _pos += readBytes;
            return static_cast<uint64_t>(readBytes);
        }

    private:
        void Close()
        {
            if (_zipFile != nullptr)
            {
                zip_fclose(_zipFile);
                _zipFile = nullptr;
            }
        }

        bool Reset()
        {
            Close();

            _pos = 0;
            _len = 0;
            _zipFile = zip_fopen_index(_zip, _index, 0);
            if (_zipFile == nullptr)
            {
                return false;
            }

            zip_stat_t zipFileStat{};
            if (zip_stat_index(_zip, _index, 0, &zipFileStat) != ZIP_ER_OK)
            {
                return false;
            }

            _len = zipFileStat.size;
            return true;
        }

        void Skip(zip_int64_t len)
        {
            // zip_fseek can not be used on compressed data, so skip bytes by
            // reading into a temporary buffer
            char buffer[2048]{};
            while (len > 0)
            {
                auto readLen = std::min<zip_int64_t>(len, sizeof(buffer));
                auto read = zip_fread(_zipFile, buffer, readLen);
                if (read <= 0)
                {
                    break;
                }
                _pos += read;
                len -= read;
            }
        }
    };
};

namespace OpenRCT2::Zip
{
    std::unique_ptr<IZipArchive> Open(std::string_view path, ZipAccess access)
    {
        return std::make_unique<ZipArchive>(path, access);
    }

    std::unique_ptr<IZipArchive> TryOpen(std::string_view path, ZipAccess access)
    {
        std::unique_ptr<IZipArchive> result;
        try
        {
            result = std::make_unique<ZipArchive>(path, access);
        }
        catch (const std::exception& e)
        {
            printf("%s: %s\n", std::string(path).c_str(), e.what());
        }
        return result;
    }
} // namespace OpenRCT2::Zip

#endif
