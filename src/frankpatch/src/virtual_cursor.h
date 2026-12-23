// Pure logic: turns raw mouse counts into the "cursor position" the game expects.
#pragma once
#include <cstdint>

struct VirtualCursor {
    int baseX = 0, baseY = 0;       // last position the game set
    uint32_t eatenX = 0, eatenY = 0;// raw counts already handed to the game (wraps safely)
    uint32_t readX = 0, readY = 0;  // raw counts included in the last read
    int lastX = 0, lastY = 0;
    bool synced = false;            // false while the real cursor is in charge

    static int Clamp(int v, int n) { return v < 0 ? 0 : (n > 0 && v > n - 1 ? n - 1 : v); }

    void Release() { synced = false; }

    // First read after the cursor was visible starts from the real position.
    void Sync(int x, int y, uint32_t rx, uint32_t ry) {
        baseX = lastX = x; baseY = lastY = y;
        eatenX = readX = rx; eatenY = readY = ry;
        synced = true;
    }

    void Get(uint32_t rx, uint32_t ry, int& x, int& y) {
        readX = rx; readY = ry;
        lastX = x = baseX + (int32_t)(rx - eatenX);
        lastY = y = baseY + (int32_t)(ry - eatenY);
    }

    // Returns false when the game merely clamps the value it just read to the
    // window: then nothing is consumed, so fast flicks are not cut off.
    // Otherwise only the motion that was actually read is consumed; whatever
    // arrived since that read stays for the next frame.
    bool Set(int x, int y, int w, int h) {
        if (x == Clamp(lastX, w) && y == Clamp(lastY, h)) return false;
        baseX = lastX = x; baseY = lastY = y;
        eatenX = readX; eatenY = readY;
        return true;
    }
};
