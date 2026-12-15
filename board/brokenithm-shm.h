#pragma once

#include <windows.h>
#include <stdint.h>

#define BROKENITHM_SHM_NAME "Local\\BROKENITHM_SHARED_BUFFER"

#pragma pack(push, 1)
struct IPCMemoryInfo {
    uint8_t airIoStatus[6];
    uint8_t sliderIoStatus[32];
    uint8_t ledRgbData[32 * 3];
    uint8_t aimeLedRgbData[3];
    uint8_t testBtn;
    uint8_t serviceBtn;
    uint8_t coinInsertion;
    uint8_t cardRead;
    uint8_t remoteCardRead;
    uint8_t remoteCardType;
    uint8_t remoteCardId[10];
    uint8_t remoteCardPmm[8];
    uint8_t remoteCardSpad[16];
};
#pragma pack(pop)
