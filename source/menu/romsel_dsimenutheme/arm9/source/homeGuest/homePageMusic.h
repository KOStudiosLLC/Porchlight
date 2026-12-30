#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>

// The foreground feeds this ring. The vertical blank consumes it through
// Home's own music callback, with the ordinary lid and POWER ramps. The
// menu's file, queue and position do not advance underneath a page.
namespace HomePage {
class Music {
    static constexpr unsigned Capacity = 4096;
    FILE *file = nullptr;
    int16_t *pcm = nullptr;
    volatile uint32_t put = 0, get = 0;
    uint32_t fraction = 0;
public:
    Music() = default;
    Music(const Music &) = delete;
    ~Music() {
        if (file) fclose(file);
        free(pcm);
    }
    static int choice(int set, int theme) {
        if (set != -1) return set;
        if (theme == 4) return 0;
        return theme == 1 || theme == 5 ? 2 : 1;
    }
    bool open(int track) {
        if (track == 0) return true;
        pcm = static_cast<int16_t *>(malloc(Capacity * sizeof(*pcm)));
        if (!pcm) return false;
        file = fopen(track == 2 ? "nitro:/guest/settings/settings3D.pcm" :
                                  "nitro:/guest/settings/settings.pcm", "rb");
        if (!file) return false;
        fill();
        return put != 0;
    }
    void fill() {
        if (!file) return;
        // Even on a very slow card, return to the key and lid service.
        for (unsigned blocks = 0; blocks < 4 && put - get <= Capacity - 1024; ++blocks) {
            unsigned at = put & (Capacity - 1);
            unsigned got = fread(pcm + at, sizeof(*pcm), 1024, file);
            if (got < 1024 && feof(file) && !ferror(file) && !fseek(file, 0, SEEK_SET))
                got += fread(pcm + at + got, sizeof(*pcm), 1024 - got, file);
            if (got != 1024) {
                // Keep the last complete block. Do not retry a bad read
                // each frame, or do IO on the interrupt stack.
                fclose(file);
                file = nullptr;
                return;
            }
            asm volatile("" ::: "memory");
            put = put + got;
        }
    }
    inline int next() {
        const uint32_t at = get;
        if (at == put) return 0;
        const int sample = pcm[at & (Capacity - 1)] / 2;
        fraction += 16000;
        if (fraction >= 32728) {
            fraction -= 32728;
            get = at + 1;
        }
        return sample;
    }
};
#ifdef HOME_GUEST_HW
inline Music *volatile pageMusic;
#else
inline constexpr Music *pageMusic = nullptr;
#endif
}
