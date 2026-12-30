#pragma once

#include <cstdio>
#include <string>
#include "types.h"

namespace emurig
{
struct PlatformHooks
{
    virtual ~PlatformHooks() = default;
    virtual void OnStop(int reason) = 0;
    virtual void WriteNDSSave(const melonDS::u8* data, melonDS::u32 len) = 0;
    virtual void WriteFirmware(const melonDS::u8* data, melonDS::u32 len, melonDS::u32 off, melonDS::u32 n) = 0;
};

extern std::string g_localDir;
extern FILE* g_log;
extern int g_logLevel;
extern melonDS::u64 g_frame;
extern PlatformHooks* g_hooks;

void FlushAllFiles();
size_t OpenFileCount();
}
