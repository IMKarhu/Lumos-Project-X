#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <sys/mman.h>
#include <unistd.h>
#endif

/*
 * Sources:
 * https://www.gingerbill.org/article/2026/12/11/memory-allocation-strategies-008/
 * https://github.com/odin-lang/Odin/tree/master/core/mem/virtual
 */

namespace Lumos::Allocators
{
    struct VM_Info
    {
        size_t pagesize;
        size_t granularity;
    };
    
    inline VM_Info vminfo() {
        VM_Info info{};
#if defined(_WIN32)
        SYSTEM_INFO si;
        GetSystemInfo(&si);
        info.pagesize = si.dwPageSize;
        info.granularity = si.dwAllocationGranularity;
#else
        info.pagesize = (size_t)sysconf(_SC_PAGESIZE);
        info.ganularity = info.pagesize;
#endif
        return info;
    }

    inline void* vmreserve(size_t size) {
#if defined(_WIN32)
        return VirtualAlloc(NULL, size, MEM_RESERVE, PAGE_NOACCESS);
#else
        void* p = mmap(NULL, size, PROT_NONE, MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE, -1, 0);
        return p == MAP_FAILED ? NULL : p;
#endif
    }

    inline bool vmcommit(void* ptr, size_t size) {
#if defined(_WIN32)
        return VirtualAlloc(ptr, size, MEM_COMMIT, PAGE_READWRITE) != nullptr;
#else
        return mprotect(ptr, size, PROT_READ|PROT_WRITE) == 0;
#endif
    }

    inline void vmdecommit(void* ptr, size_t size) {
#if defined(_WIN32)
        VirtualFree(ptr, size, MEM_DECOMMIT);
#else
        mmap(ptr, size, PROT_NONE, MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE|MAP_FIXED, -1, 0);
#endif
    }

    inline bool vmrelease(void* ptr, size_t size) {
#if defined(_WIN32)
        (void)size;
        return VirtualFree(ptr, 0, MEM_RELEASE) != 0;
#else
        return munmap(ptr, size) == 0;
#endif
    }

    enum class VM_Access {
        None,
        Read,
        Read_Write
    };

    inline bool vmprotect(void* ptr, size_t size, VM_Access access) {
#if defined(_WIN32)
        DWORD protect = PAGE_NOACCESS, old_protect;
        if (access == VM_Access::Read) {
            protect = PAGE_READONLY;
        }
        if (access == VM_Access::Read_Write) {
            protect = PAGE_READWRITE;
        }
        return VirtualProtect(ptr, size, protect, &old_protect);
#else
        int prot = PROT_NONE;
        if (access == VM_Access::Read) {
            prot = PROT_READ;
        }
        if (access == VM_Access::Read_Write) {
            prot = PROT_READ | PROT_WRITE;
        }
        return mprotect(ptr, size, prot) == 0;
#endif
    }
} // namespace Lumos::Allocators
