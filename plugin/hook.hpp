#pragma once
// Function hooks. Hyprland's own CFunctionHook is x86_64 only: on aarch64 hook() returns false without patching anything.
#include <hyprland/src/plugins/PluginAPI.hpp>

#ifndef __aarch64__
using CanvasHook = CFunctionHook;
inline CanvasHook* createHook(HANDLE h, void* source, void* destination) {
    return HyprlandAPI::createFunctionHook(h, source, destination);
}
#else
#include <cstdint>
#include <cstring>
#include <sys/mman.h>
#include <unistd.h>

// Replaces the first four instructions with an absolute jump, and keeps relocated copies in a trampoline.
// Only call from the compositor's main thread.
class CanvasHook {
  public:
    CanvasHook(void* source, void* destination) : m_source((uint32_t*)source), m_destination(destination) {}

    bool hook() {
        if (m_active || !buildTrampoline())
            return m_active;
        std::memcpy(m_saved, m_source, sizeof(m_saved));
        uint32_t jump[4];
        absoluteJump(jump, (uint64_t)m_destination);
        return m_active = patch(jump);
    }

    bool unhook() {
        if (m_active && patch(m_saved))
            m_active = false;
        return !m_active;
    }

    void* m_original = nullptr;

  private:
    static constexpr int N = 4;

    static void absoluteJump(uint32_t* out, uint64_t target) {
        out[0] = 0x58000051; // ldr x17, #8
        out[1] = 0xD61F0220; // br x17
        std::memcpy(out + 2, &target, 8);
    }

    bool buildTrampoline() {
        if (m_original)
            return true;
        // layout: N relocated instructions | 16-byte jump back | one 8-byte literal per relocated adrp
        uint32_t code[N + 4 + N * 2] = {};
        int      literals            = 0;
        for (int i = 0; i < N; ++i) {
            const uint32_t in = m_source[i];
            if ((in & 0x9F000000) == 0x90000000) { // adrp: load the page address it would have computed
                int64_t imm = (int64_t)((((in >> 5) & 0x7FFFF) << 2) | ((in >> 29) & 3));
                imm         = (imm << 43) >> 43; // sign-extend 21 bits
                const uint64_t page = (((uint64_t)(m_source + i)) & ~0xFFFULL) + (uint64_t)(imm * 4096);
                const int      at   = N + 4 + literals++ * 2;
                std::memcpy(code + at, &page, 8);
                code[i] = 0x58000000 | ((uint32_t)(at - i) << 5) | (in & 31); // ldr xD, literal
            } else if ((in & 0x9F000000) == 0x10000000 || // adr
                       (in & 0x7C000000) == 0x14000000 || // b, bl
                       (in & 0xFE000000) == 0x54000000 || // b.cond
                       (in & 0x7C000000) == 0x34000000 || // cbz, cbnz, tbz, tbnz
                       (in & 0x3B000000) == 0x18000000 || // ldr literal
                       (in & 0xFE000000) == 0xD6000000)   // br, blr, ret
                return false;                             // not relocatable: leave the function alone
            else
                code[i] = in;
        }
        absoluteJump(code + N, (uint64_t)(m_source + N));
        void* mem = mmap(nullptr, sizeof(code), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (mem == MAP_FAILED)
            return false;
        std::memcpy(mem, code, sizeof(code));
        if (mprotect(mem, sizeof(code), PROT_READ | PROT_EXEC) != 0)
            return false;
        __builtin___clear_cache((char*)mem, (char*)mem + sizeof(code));
        m_original = mem;
        return true;
    }

    bool patch(const uint32_t* words) {
        const uintptr_t size  = sysconf(_SC_PAGESIZE);
        const uintptr_t start = (uintptr_t)m_source & ~(size - 1);
        const uintptr_t end   = ((uintptr_t)(m_source + N) + size - 1) & ~(size - 1);
        if (mprotect((void*)start, end - start, PROT_READ | PROT_WRITE | PROT_EXEC) != 0)
            return false;
        std::memcpy(m_source, words, N * 4);
        __builtin___clear_cache((char*)m_source, (char*)(m_source + N));
        mprotect((void*)start, end - start, PROT_READ | PROT_EXEC);
        return true;
    }

    uint32_t* m_source;
    void*     m_destination;
    uint32_t  m_saved[N] = {};
    bool      m_active   = false;
};

inline CanvasHook* createHook(HANDLE, void* source, void* destination) {
    return new CanvasHook(source, destination);
}
#endif
