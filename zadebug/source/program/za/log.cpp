#include "log.hpp"

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include "lib.hpp"
#include "nn/fs.hpp"
#include "nn/os.hpp"

namespace nn::fs {
    Result CreateDirectory(const char* path);
    Result DeleteFile(const char* path);
}

// A flushed SD write takes ~20 ms, so game threads only append to a buffer and a low priority thread
// writes it every 100 ms. Spinlock until Start(), then a mutex (a spinning game thread would starve the writer).
namespace za::log {

    namespace {
        constexpr const char* Dir = "sd:/config/LegendsZADebugMenu";
        constexpr const char* Path = "sd:/config/LegendsZADebugMenu/zadebug.log";
        constexpr size_t BufSize = 0x10000;
        constexpr int WriterPriority = 31;   // nn::os scale, lowest

        char s_Buf[BufSize];
        size_t s_Len = 0;
        size_t s_Dropped = 0;
        char s_Out[BufSize];

        std::atomic_flag s_Spin = ATOMIC_FLAG_INIT;
        std::atomic<bool> s_UseMutex{false};
        nn::os::MutexType s_Mutex;

        std::atomic<bool> s_Started{false};
        bool s_FileOk = false;
        bool s_Async = false;
        nn::fs::FileHandle s_File;
        long s_Pos = 0;

        void (*s_WriterHook)() = nullptr;
        nn::os::ThreadType s_Thread;
        alignas(0x1000) char s_Stack[0x4000];

        void SpinLock() { while (s_Spin.test_and_set(std::memory_order_acquire)) {} }
        void SpinUnlock() { s_Spin.clear(std::memory_order_release); }

        void FileWrite(const char* data, size_t len) {
            if (!s_FileOk || !len) return;
            auto opt = nn::fs::WriteOption::CreateOption(nn::fs::WriteOptionFlag_Flush);
            if (nn::fs::WriteFile(s_File, s_Pos, data, len, opt) == 0)
                s_Pos += len;
        }

        void AppendLocked(const char* data, size_t len) {
            if (s_Len + len > BufSize) { s_Dropped++; return; }
            std::memcpy(s_Buf + s_Len, data, len);
            s_Len += len;
        }

        // caller holds the mutex
        size_t Drain() {
            size_t len = s_Len;
            std::memcpy(s_Out, s_Buf, len);
            s_Len = 0;
            if (s_Dropped) {
                int n = std::snprintf(s_Out + len, BufSize - len, "[log] %lu lines dropped (buffer full)\n",
                                      static_cast<unsigned long>(s_Dropped));
                if (n > 0 && len + n <= BufSize) len += n;
                s_Dropped = 0;
            }
            return len;
        }

        void WriterMain(void*) {
            for (;;) {
                nn::os::SleepThread(nn::TimeSpan::FromMilliSeconds(100));
                if (s_WriterHook) s_WriterHook();
                nn::os::LockMutex(&s_Mutex);
                size_t len = Drain();
                nn::os::UnlockMutex(&s_Mutex);
                FileWrite(s_Out, len);
            }
        }
    }

    void Start() {
        if (s_Started.load(std::memory_order_acquire) || s_Started.exchange(true))
            return;

        nn::os::InitializeMutex(&s_Mutex, false, 0);
        SpinLock();
        s_UseMutex.store(true, std::memory_order_release);
        SpinUnlock();

        nn::fs::MountSdCardForDebug("sd");
        nn::fs::CreateDirectory("sd:/config");
        nn::fs::CreateDirectory(Dir);
        nn::fs::DeleteFile(Path);
        if (nn::fs::CreateFile(Path, 0) == 0 &&
            nn::fs::OpenFile(&s_File, Path, nn::fs::OpenMode_Write | nn::fs::OpenMode_Append) == 0)
            s_FileOk = true;

        nn::os::LockMutex(&s_Mutex);
        size_t len = Drain();
        FileWrite(s_Out, len);
        nn::os::UnlockMutex(&s_Mutex);

        auto rc = nn::os::CreateThread(&s_Thread, WriterMain, nullptr, s_Stack, sizeof(s_Stack), WriterPriority);
        if (rc == 0) {
            nn::os::StartThread(&s_Thread);
            s_Async = true;
        } else {
            Write("[log] writer thread not created (rc %#x), writing synchronously", static_cast<unsigned>(rc));
        }
    }

    void SetWriterHook(void (*hook)()) { s_WriterHook = hook; }

    void Flush() {
        if (!s_UseMutex.load(std::memory_order_acquire) || !s_FileOk) return;
        nn::os::LockMutex(&s_Mutex);
        size_t len = Drain();
        FileWrite(s_Out, len);
        nn::os::UnlockMutex(&s_Mutex);
    }

    void Write(const char* fmt, ...) {
        char buf[512];
        va_list vl;
        va_start(vl, fmt);
        int n = std::vsnprintf(buf, sizeof(buf) - 1, fmt, vl);
        va_end(vl);
        if (n < 0)
            return;
        size_t len = static_cast<size_t>(n) < sizeof(buf) - 1 ? n : sizeof(buf) - 2;
        buf[len++] = '\n';

        if (!s_UseMutex.load(std::memory_order_acquire)) {
            SpinLock();
            if (!s_UseMutex.load(std::memory_order_acquire)) {
                AppendLocked(buf, len);
                SpinUnlock();
                return;
            }
            SpinUnlock();
        }
        nn::os::LockMutex(&s_Mutex);
        AppendLocked(buf, len);
        if (!s_Async && s_FileOk) {
            size_t l = Drain();
            FileWrite(s_Out, l);
        }
        nn::os::UnlockMutex(&s_Mutex);
    }
}
