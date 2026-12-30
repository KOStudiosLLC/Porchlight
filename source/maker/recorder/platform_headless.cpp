/*
    emurig headless Platform layer for the melonDS core.

    One process = one emulated console = one run directory. Nothing here reads
    or writes anything outside the paths the runner passes in: no shared
    preferences file, no window server, no keyboard focus, no sockets
    (local multiplayer and network send/receive are inert), no host clock in
    emulation (the core only calls GetMSCount/GetUSCount from net/LAN.cpp,
    which is not linked into the frame loop).

    Licensed GPL-3.0-or-later like the melonDS core it links against.
*/

#include "platform_headless.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <unistd.h>

#include "Platform.h"
#include "SPI_Firmware.h"

namespace fs = std::filesystem;

namespace emurig
{
std::string g_localDir = ".";
FILE* g_log = nullptr;
int g_logLevel = 0; // 0=debug 1=info 2=warn 3=error
melonDS::u64 g_frame = 0;
PlatformHooks* g_hooks = nullptr;

static std::mutex g_filesLock;
static std::set<FILE*> g_files;
static std::string g_lineBuf;
static bool g_lineStart = true;

void FlushAllFiles()
{
    std::lock_guard<std::mutex> lk(g_filesLock);
    for (FILE* f : g_files)
        fflush(f);
    if (g_log) fflush(g_log);
}

size_t OpenFileCount()
{
    std::lock_guard<std::mutex> lk(g_filesLock);
    return g_files.size();
}
}

using namespace melonDS;

namespace melonDS::Platform
{

void SignalStop(StopReason reason, void* userdata)
{
    if (emurig::g_hooks) emurig::g_hooks->OnStop((int)reason);
}

static std::string ModeString(FileMode mode, bool exists)
{
    char access;
    if (mode & FileMode::Append) access = 'a';
    else if (!(mode & FileMode::Write)) access = 'r';
    else if (mode & FileMode::NoCreate) access = 'r';
    else if ((mode & FileMode::Preserve) && exists) access = 'r';
    else access = 'w';

    std::string s(1, access);
    if ((mode & FileMode::ReadWrite) == FileMode::ReadWrite) s += '+';
    if (!(mode & FileMode::Text)) s += 'b';
    return s;
}

FileHandle* OpenFile(const std::string& path, FileMode mode)
{
    if ((mode & (FileMode::ReadWrite | FileMode::Append)) == FileMode::None)
        return nullptr;

    std::error_code ec;
    bool exists = fs::exists(fs::u8path(path), ec);
    if ((mode & FileMode::NoCreate) && !exists)
        return nullptr;
    if (!(mode & FileMode::Write) && !(mode & FileMode::Append) && !exists)
        return nullptr;

    std::string m = ModeString(mode, exists);
    FILE* f = fopen(path.c_str(), m.c_str());
    if (!f)
    {
        Log(LogLevel::Warn, "emurig: failed to open \"%s\" (mode %s)\n", path.c_str(), m.c_str());
        return nullptr;
    }
    {
        std::lock_guard<std::mutex> lk(emurig::g_filesLock);
        emurig::g_files.insert(f);
    }
    return reinterpret_cast<FileHandle*>(f);
}

std::string GetLocalFilePath(const std::string& filename)
{
    fs::path p = fs::u8path(filename);
    if (p.is_absolute()) return filename;
    return (fs::u8path(emurig::g_localDir) / p).u8string();
}

FileHandle* OpenLocalFile(const std::string& path, FileMode mode)
{
    return OpenFile(GetLocalFilePath(path), mode);
}

bool FileExists(const std::string& name)
{
    std::error_code ec;
    return fs::is_regular_file(fs::u8path(name), ec);
}

bool LocalFileExists(const std::string& name)
{
    return FileExists(GetLocalFilePath(name));
}

bool CheckFileWritable(const std::string& filepath)
{
    // Never creates or touches anything: the runner owns every writable path.
    std::error_code ec;
    fs::path p = fs::u8path(filepath);
    if (fs::exists(p, ec)) return access(filepath.c_str(), W_OK) == 0;
    fs::path dir = p.parent_path();
    if (dir.empty()) dir = ".";
    return access(dir.u8string().c_str(), W_OK) == 0;
}

bool CheckLocalFileWritable(const std::string& filepath)
{
    return CheckFileWritable(GetLocalFilePath(filepath));
}

bool CloseFile(FileHandle* file)
{
    FILE* f = reinterpret_cast<FILE*>(file);
    {
        std::lock_guard<std::mutex> lk(emurig::g_filesLock);
        emurig::g_files.erase(f);
    }
    return fclose(f) == 0;
}

bool IsEndOfFile(FileHandle* file) { return feof(reinterpret_cast<FILE*>(file)) != 0; }
bool FileReadLine(char* str, int count, FileHandle* file) { return fgets(str, count, reinterpret_cast<FILE*>(file)) != nullptr; }
u64 FilePosition(FileHandle* file) { return (u64)ftello(reinterpret_cast<FILE*>(file)); }

bool FileSeek(FileHandle* file, s64 offset, FileSeekOrigin origin)
{
    int o = SEEK_SET;
    if (origin == FileSeekOrigin::Current) o = SEEK_CUR;
    else if (origin == FileSeekOrigin::End) o = SEEK_END;
    return fseeko(reinterpret_cast<FILE*>(file), offset, o) == 0;
}

void FileRewind(FileHandle* file) { rewind(reinterpret_cast<FILE*>(file)); }
u64 FileRead(void* data, u64 size, u64 count, FileHandle* file) { return fread(data, size, count, reinterpret_cast<FILE*>(file)); }
bool FileFlush(FileHandle* file) { return fflush(reinterpret_cast<FILE*>(file)) == 0; }
u64 FileWrite(const void* data, u64 size, u64 count, FileHandle* file) { return fwrite(data, size, count, reinterpret_cast<FILE*>(file)); }

u64 FileWriteFormatted(FileHandle* file, const char* fmt, ...)
{
    if (!fmt) return 0;
    va_list args;
    va_start(args, fmt);
    u64 ret = vfprintf(reinterpret_cast<FILE*>(file), fmt, args);
    va_end(args);
    return ret;
}

u64 FileLength(FileHandle* file)
{
    FILE* f = reinterpret_cast<FILE*>(file);
    off_t pos = ftello(f);
    fseeko(f, 0, SEEK_END);
    off_t len = ftello(f);
    fseeko(f, pos, SEEK_SET);
    return (u64)len;
}

void Log(LogLevel level, const char* fmt, ...)
{
    if (!fmt) return;
    if ((int)level < emurig::g_logLevel) return;
    char buf[4096];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);

    FILE* out = emurig::g_log ? emurig::g_log : stderr;
    static const char* lv[] = {"D", "I", "W", "E"};
    // Guest no$gba prints arrive a character at a time; stamp each line with
    // the frame it started in so logs line up with captures.
    for (const char* p = buf; *p; p++)
    {
        if (emurig::g_lineStart)
        {
            fprintf(out, "[f=%06llu %s] ", (unsigned long long)emurig::g_frame, lv[(int)level & 3]);
            emurig::g_lineStart = false;
        }
        fputc(*p, out);
        if (*p == '\n') emurig::g_lineStart = true;
    }
}

struct ThreadImpl { std::thread t; };
Thread* Thread_Create(std::function<void()> func)
{
    auto* t = new ThreadImpl;
    t->t = std::thread(std::move(func));
    return reinterpret_cast<Thread*>(t);
}
void Thread_Free(Thread* thread)
{
    auto* t = reinterpret_cast<ThreadImpl*>(thread);
    if (t->t.joinable()) t->t.detach();
    delete t;
}
void Thread_Wait(Thread* thread)
{
    auto* t = reinterpret_cast<ThreadImpl*>(thread);
    if (t->t.joinable()) t->t.join();
}

struct SemaImpl { std::mutex m; std::condition_variable cv; int count = 0; };
Semaphore* Semaphore_Create() { return reinterpret_cast<Semaphore*>(new SemaImpl); }
void Semaphore_Free(Semaphore* sema) { delete reinterpret_cast<SemaImpl*>(sema); }
void Semaphore_Reset(Semaphore* sema)
{
    auto* s = reinterpret_cast<SemaImpl*>(sema);
    std::lock_guard<std::mutex> lk(s->m);
    s->count = 0;
}
void Semaphore_Wait(Semaphore* sema)
{
    auto* s = reinterpret_cast<SemaImpl*>(sema);
    std::unique_lock<std::mutex> lk(s->m);
    s->cv.wait(lk, [s] { return s->count > 0; });
    s->count--;
}
bool Semaphore_TryWait(Semaphore* sema, int timeout_ms)
{
    auto* s = reinterpret_cast<SemaImpl*>(sema);
    std::unique_lock<std::mutex> lk(s->m);
    if (timeout_ms == 0)
    {
        if (s->count <= 0) return false;
        s->count--;
        return true;
    }
    if (!s->cv.wait_for(lk, std::chrono::milliseconds(timeout_ms), [s] { return s->count > 0; }))
        return false;
    s->count--;
    return true;
}
void Semaphore_Post(Semaphore* sema, int count)
{
    auto* s = reinterpret_cast<SemaImpl*>(sema);
    {
        std::lock_guard<std::mutex> lk(s->m);
        s->count += count;
    }
    for (int i = 0; i < count; i++) s->cv.notify_one();
}

Mutex* Mutex_Create() { return reinterpret_cast<Mutex*>(new std::recursive_mutex); }
void Mutex_Free(Mutex* mutex) { delete reinterpret_cast<std::recursive_mutex*>(mutex); }
void Mutex_Lock(Mutex* mutex) { reinterpret_cast<std::recursive_mutex*>(mutex)->lock(); }
void Mutex_Unlock(Mutex* mutex) { reinterpret_cast<std::recursive_mutex*>(mutex)->unlock(); }
bool Mutex_TryLock(Mutex* mutex) { return reinterpret_cast<std::recursive_mutex*>(mutex)->try_lock(); }

void Sleep(u64 usecs) { std::this_thread::sleep_for(std::chrono::microseconds(usecs)); }

// Deterministic: emulated time derived from the frame counter, never the host clock.
u64 GetMSCount() { return (emurig::g_frame * 1000000ULL) / 59826ULL; }
u64 GetUSCount() { return (emurig::g_frame * 1000000000ULL) / 59826ULL; }

void WriteNDSSave(const u8* savedata, u32 savelen, u32 writeoffset, u32 writelen, void* userdata)
{
    if (emurig::g_hooks) emurig::g_hooks->WriteNDSSave(savedata, savelen);
}

void WriteGBASave(const u8*, u32, u32, u32, void*) {}

void WriteFirmware(const Firmware& firmware, u32 writeoffset, u32 writelen, void* userdata)
{
    if (emurig::g_hooks) emurig::g_hooks->WriteFirmware(firmware.Buffer(), firmware.Length(), writeoffset, writelen);
}

void WriteDateTime(int, int, int, int, int, int, void*) {}

// Local multiplayer and network: inert. The emulated console sees no peers and
// no network; nothing is sent to or received from the host.
void MP_Begin(void*) {}
void MP_End(void*) {}
int MP_SendPacket(u8*, int, u64, void*) { return 0; }
int MP_RecvPacket(u8*, u64*, void*) { return 0; }
int MP_SendCmd(u8*, int, u64, void*) { return 0; }
int MP_SendReply(u8*, int, u64, u16, void*) { return 0; }
int MP_SendAck(u8*, int, u64, void*) { return 0; }
int MP_RecvHostPacket(u8*, u64*, void*) { return 0; }
u16 MP_RecvReplies(u8*, u64, u16, void*) { return 0; }

int Net_SendPacket(u8*, int len, void*) { return len; }
int Net_RecvPacket(u8*, void*) { return 0; }

void Camera_Start(int, void*) {}
void Camera_Stop(int, void*) {}
void Camera_CaptureFrame(int, u32* frame, int width, int height, bool yuv, void*)
{
    // Flat mid-grey frame; deterministic.
    u32 v = yuv ? 0x80808080 : 0xFF808080;
    int n = yuv ? (width * height / 2) : (width * height);
    for (int i = 0; i < n; i++) frame[i] = v;
}

void Mic_Start(void*) {}
void Mic_Stop(void*) {}
int Mic_ReadInput(s16* data, int maxlength, void*)
{
    memset(data, 0, sizeof(s16) * maxlength);
    return maxlength;
}

AACDecoder* AAC_Init() { return nullptr; }
void AAC_DeInit(AACDecoder*) {}
bool AAC_Configure(AACDecoder*, int, int) { return false; }
bool AAC_DecodeFrame(AACDecoder*, const void*, int, void*, int) { return false; }

bool Addon_KeyDown(KeyType, void*) { return false; }
void Addon_RumbleStart(u32, void*) {}
void Addon_RumbleStop(void*) {}
float Addon_MotionQuery(MotionQueryType type, void*)
{
    if (type == MotionAccelerationZ) return 9.80665f;
    return 0.0f;
}

DynamicLibrary* DynamicLibrary_Load(const char*) { return nullptr; }
void DynamicLibrary_Unload(DynamicLibrary*) {}
void* DynamicLibrary_LoadFunction(DynamicLibrary*, const char*) { return nullptr; }

} // namespace melonDS::Platform
