#pragma once
#include <SD_MMC.h>
#include "../../system/sd_storage.h"
#include "infrared_signal.h"

namespace meow_ir {
class SdLease {
    bool held = false;

public:
    SdLease() = default;
    SdLease(const SdLease&) = delete;
    SdLease& operator=(const SdLease&) = delete;
    ~SdLease() { release(); }
    bool acquire() {
        if (!held) held = sd_storage_hold_file();
        return held;
    }
    void release() {
        if (held) sd_storage_release_file();
        held = false;
    }
};

class LibraryFile {
    SdLease lease;
    File file;
    size_t offset = 0, length = 0, readAt = 0, buffered = 0;
    uint8_t buffer[512];

public:
    ~LibraryFile() { close(); }
    bool open(const String& path) {
        close();
        if (!lease.acquire()) return false;
        file = SD_MMC.open(path, FILE_READ);
        if (file && !file.isDirectory()) length = file.size();
        if (!length || length > 16 * 1024 * 1024) {
            close();
            return false;
        }
        return true;
    }
    size_t size() const { return length; }
    size_t position() const { return offset; }
    bool available() const { return offset < length; }
    bool seek(size_t pos) {
        if (pos > length || !file.seek(pos)) return false;
        offset = pos;
        readAt = buffered = 0;
        return true;
    }
    bool readLine(String& line) {
        line = "";
        while (available()) {
            if (readAt == buffered) {
                const size_t request = std::min(sizeof(buffer), length - offset);
                buffered = file.read(buffer, request);
                readAt = 0;
                if (!buffered || buffered > request) return false;
            }
            const uint8_t* start = buffer + readAt;
            const size_t remaining = buffered - readAt;
            const auto* end = static_cast<const uint8_t*>(memchr(start, '\n', remaining));
            const size_t count = end ? size_t(end - start) : remaining;
            if (line.length() + count > MaxTimings * 9 + 128 || memchr(start, 0, count)) return false;
            if (count && !line.concat(reinterpret_cast<const char*>(start), count)) return false;
            offset += count + (end != nullptr);
            readAt += count + (end != nullptr);
            if (end) break;
        }
        return true;
    }
    void close() {
        file.close();
        lease.release();
        offset = length = readAt = buffered = 0;
    }
};
}
