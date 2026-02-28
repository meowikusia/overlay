#pragma once

#include <Windows.h>
#include <cstdint>
#include <cstring>

namespace vmt
{
    
    inline void* hook(void* object, std::uint32_t index, void* hook_fn)
    {
        
        auto** vtable = *reinterpret_cast<void***>(object);

        void* original = vtable[index];

        DWORD old_protect{};
        VirtualProtect(&vtable[index], sizeof(void*), PAGE_EXECUTE_READWRITE, &old_protect);

        vtable[index] = hook_fn;

        VirtualProtect(&vtable[index], sizeof(void*), old_protect, &old_protect);

        return original;
    }

    inline void unhook(void* object, std::uint32_t index, void* original_fn)
    {
        auto** vtable = *reinterpret_cast<void***>(object);

        DWORD old_protect{};
        VirtualProtect(&vtable[index], sizeof(void*), PAGE_EXECUTE_READWRITE, &old_protect);
        vtable[index] = original_fn;
        VirtualProtect(&vtable[index], sizeof(void*), old_protect, &old_protect);
    }

    inline void* hook_address(std::uintptr_t address, void* hook_fn)
    {
        void* original = *reinterpret_cast<void**>(address);

        DWORD old_protect{};
        VirtualProtect(reinterpret_cast<void*>(address), sizeof(void*), PAGE_EXECUTE_READWRITE, &old_protect);
        *reinterpret_cast<void**>(address) = hook_fn;
        VirtualProtect(reinterpret_cast<void*>(address), sizeof(void*), old_protect, &old_protect);

        return original;
    }
}
