#pragma once
#include <algorithm>
#include <cstddef>

namespace meow_ir {
struct Scan {
    size_t index = 0, total = 0;
    bool running = false, paused = false, verified = false;

    void start(size_t count) {
        index = 0;
        total = count;
        running = count != 0;
        paused = verified = false;
    }
    void move(int delta) {
        if (!paused || !total) return;
        const size_t next = size_t(std::max(0, std::min(int(total) - 1, int(index) + delta)));
        if (index != next) {
            index = next;
            verified = false;
        }
    }
    void sent(bool success) {
        verified = success;
        if (!success || index + 1 == total) paused = true;
    }
    void advance() {
        if (running && !paused && verified) {
            index = (index + 1) % total;
            verified = false;
        }
    }
};
}
