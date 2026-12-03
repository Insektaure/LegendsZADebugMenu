#include "settings.hpp"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "cheats.hpp"
#include "lib.hpp"
#include "log.hpp"
#include "nn/fs.hpp"

namespace nn::fs {
    Result DeleteFile(const char* path);
}

namespace za::settings {

    namespace {
        constexpr const char* Path = "sd:/config/LegendsZADebugMenu/settings.ini";
        constexpr const char* OldPath = "sd:/config/zadebug/settings.ini";   // before 0.12
        std::atomic<bool> s_Loaded{false};
        std::atomic<bool> s_Dirty{false};

        char* Trim(char* s) {
            while (*s == ' ' || *s == '\t') s++;
            char* e = s + std::strlen(s);
            while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r')) *--e = 0;
            return s;
        }

        int Parse(uint32_t i, const char* text) {
            char* end;
            long n = std::strtol(text, &end, 10);
            if (end == text || n < 0) return -1;
            for (uint32_t v = 0; v < cheats::Options(i); v++)
                if (cheats::Display(i, v) == static_cast<uint32_t>(n)) return static_cast<int>(v);
            return -1;
        }

        void Save() {
            char buf[1024];
            int n = std::snprintf(buf, sizeof(buf),
                                  "# ZADebug settings - re-applied when the game loads, updated from the Debug menu.\n"
                                  "# Toggles: 1 = on, 0 = off. Shiny rolls: multiplier, 1 = off (powers of two).\n\n"
                                  "# Cheats\n");
            for (uint32_t i = 0; i < cheats::Count() && n < static_cast<int>(sizeof(buf)); i++) {
                int v = cheats::Value(i);
                n += std::snprintf(buf + n, sizeof(buf) - n, "%s=%u\n", cheats::Key(i),
                                   cheats::Display(i, v < 0 ? 0 : static_cast<uint32_t>(v)));
            }
            if (n >= static_cast<int>(sizeof(buf))) n = sizeof(buf) - 1;
            nn::fs::DeleteFile(Path);
            nn::fs::FileHandle f;
            if (nn::fs::CreateFile(Path, 0) != 0 || nn::fs::OpenFile(&f, Path, nn::fs::OpenMode_Write | nn::fs::OpenMode_Append) != 0) {
                ZA_LOG("[settings] can't write %s", Path);
                return;
            }
            nn::fs::WriteFile(f, 0, buf, n, nn::fs::WriteOption::CreateOption(nn::fs::WriteOptionFlag_Flush));
            nn::fs::CloseFile(f);
            ZA_LOG("[settings] saved");
        }
    }

    void Load() {
        if (s_Loaded.exchange(true)) return;
        nn::fs::FileHandle f;
        bool old = false;
        if (nn::fs::OpenFile(&f, Path, nn::fs::OpenMode_Read) != 0) {
            if (nn::fs::OpenFile(&f, OldPath, nn::fs::OpenMode_Read) != 0) {
                ZA_LOG("[settings] no %s yet, creating it", Path);
                MarkDirty();
                return;
            }
            old = true;
            ZA_LOG("[settings] reading %s (old folder), will save to %s", OldPath, Path);
        }
        static char buf[2048];
        long size = 0;
        nn::fs::GetFileSize(&size, f);
        if (size > static_cast<long>(sizeof(buf)) - 1) size = sizeof(buf) - 1;
        if (size < 0 || nn::fs::ReadFile(f, 0, buf, static_cast<unsigned long>(size)) != 0) size = 0;
        nn::fs::CloseFile(f);
        buf[size] = 0;

        uint32_t found = 0;
        for (char* line = std::strtok(buf, "\n"); line; line = std::strtok(nullptr, "\n")) {
            char* l = Trim(line);
            if (*l == '#' || *l == 0) continue;
            char* eq = std::strchr(l, '=');
            if (!eq) continue;
            *eq = 0;
            const char* key = Trim(l);
            const char* val = Trim(eq + 1);
            for (uint32_t i = 0; i < cheats::Count(); i++) {
                if (std::strcmp(cheats::Key(i), key) != 0) continue;
                found++;
                int v = Parse(i, val);
                if (v < 0) { ZA_LOG("[settings] %s=%s: not a valid value, ignored", key, val); break; }
                if (v > 0 && !cheats::Set(i, static_cast<uint32_t>(v))) ZA_LOG("[settings] %s: not applied", key);
                break;
            }
        }
        ZA_LOG("[settings] loaded %u of %u values", found, cheats::Count());
        if (found < cheats::Count() || old) MarkDirty();
    }

    void MarkDirty() { s_Dirty.store(true, std::memory_order_release); }

    void SaveIfDirty() {
        if (!s_Loaded.load(std::memory_order_acquire) || !s_Dirty.exchange(false)) return;
        Save();
    }
}
