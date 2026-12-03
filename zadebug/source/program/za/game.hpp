#pragma once

#include <cstdint>
#include "lib.hpp"
#include "offsets.hpp"

namespace za::game {

    inline uintptr_t Base() { return exl::util::GetMainModuleInfo().m_Total.m_Start; }

    template<typename Ret, typename... Args>
    inline Ret Call(uintptr_t offset, Args... args) {
        return reinterpret_cast<Ret (*)(Args...)>(Base() + offset)(args...);
    }

    template<typename T>
    inline T& At(void* obj, ptrdiff_t off) { return *reinterpret_cast<T*>(reinterpret_cast<uintptr_t>(obj) + off); }

    constexpr uint64_t Fnv1a64(const char* s) {
        uint64_t h = 0xCBF29CE484222645ull;
        while (*s) { h = (h ^ static_cast<uint8_t>(*s++)) * 0x100000001B3ull; }
        return h;
    }

    struct HashStr {
        uint64_t hash;
        const char* str;
        uint64_t len;
        uint64_t reserved;
    };
    static_assert(sizeof(HashStr) == 0x20);

    constexpr uint64_t Len(const char* s) { uint64_t n = 0; while (s[n]) n++; return n; }
    constexpr HashStr MakeHashStr(const char* s) { return { Fnv1a64(s), s, Len(s), 0 }; }

    inline uint64_t ThreadId() { uint64_t t; asm volatile("mrs %0, tpidr_el0" : "=r"(t)); return t; }
}
