// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
// Diagnostic ROM only. Pinned Libdragon system.c and kernel/kernel.c reserve
// the last 64 KiB of boot RAM for main, with a 64-byte kernel guard.
#pragma once
#include <libdragon.h>
#include <cstdint>

extern "C" {
uintptr_t __stack_chk_guard = 0x5ca1ab1e;
[[noreturn]] __attribute__((no_stack_protector)) void __stack_chk_fail() {
    debugf("MEM FAIL compiler canary\n");
    abort();
}
}

namespace probe {
constexpr uintptr_t stackSize = 65536;
constexpr uintptr_t kernelGuard = 64;
constexpr uintptr_t guardSize = 256;
static uintptr_t top, bottom, limit;
static int heapPeak, peakVertices;
static unsigned ram, peakStack;

inline uint32_t pattern(uintptr_t address) { return 0x9357abdfu ^ address; }
inline volatile uint32_t& word(uintptr_t p) {
    return *reinterpret_cast<volatile uint32_t*>(p);
}

__attribute__((noinline)) static void init() {
    ram = get_memory_size();
    top = 0x80000000u + ram;
    bottom = top - stackSize + kernelGuard;
    disable_interrupts();
    uintptr_t sp;
    asm volatile("move %0, $sp" : "=r"(sp) :: "memory");
    // Only paint unused stack. Leave room below the probe's active frame.
    if(sp > top || sp < bottom + guardSize + 512) {
        enable_interrupts();
        debugf("MEM FAIL stack layout sp=%08lx ram=%u\n", (unsigned long)sp, ram);
        abort();
    }
    limit = sp - 256;
    for(uintptr_t p=bottom; p<limit; p+=4) word(p)=pattern(p);
    enable_interrupts();
    debugf("MEM BEGIN ram=%u stack=65536 sp=%08lx\n",ram,(unsigned long)sp);
}

__attribute__((noinline)) static void sample(unsigned frame, int vertices) {
    for(uintptr_t p=bottom; p<bottom+guardSize; p+=4) {
        if(word(p)!=pattern(p)) {
            debugf("MEM FAIL guard frame=%u addr=%08lx\n", frame, (unsigned long)p);
            abort();
        }
    }
    heap_stats_t h{};
    sys_get_heap_stats(&h);
    if(h.used>heapPeak) heapPeak=h.used;
    if(vertices>peakVertices) peakVertices=vertices;
    if(frame%120) return;
    uintptr_t p=bottom;
    while(p<limit && word(p)==pattern(p)) p+=4;
    if(top-p>peakStack) peakStack=top-p;
    debugf("MEM frame=%u stack=%u heap=%d peak=%d total=%d fragmented=%d vertices=%d guard=OK\n",
           frame,peakStack,h.used,heapPeak,h.total,h.fragmented,peakVertices);
}
}
