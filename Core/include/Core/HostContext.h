#pragma once
#include <cstdint>
#include <Core/Debug.h>

namespace Nova
{
    class Services;
    class BehaviorRegistry;

    constexpr uint32_t NOVA_HOST_ABI_VERSION = 1;

    /**
     * @brief Shared engine host state passed from the host executable (Editor)
     *        into the dynamically loaded GameScripts DLL so both sides share
     *        one instance of engine singletons, logging, ImGui, and GL loaders.
     */
    struct HostContext
    {
        uint32_t abiVersion = NOVA_HOST_ABI_VERSION;
        uint32_t structSize = sizeof(HostContext);

        Services*         services         = nullptr;
        BehaviorRegistry* behaviorRegistry = nullptr;
        Debug::LogSinkFn  logSink          = nullptr;

        void* imguiContext       = nullptr;
        void* imguiAllocFn       = nullptr;
        void* imguiFreeFn        = nullptr;
        void* imguiAllocUserData = nullptr;

        void* glGetProcAddress   = nullptr;
    };

    using GameCodeBindHostFn = bool(*)(
        const HostContext* ctx,
        void (*onBehaviorRegistered)(const char* name, void* userData),
        void* userData);

    using GameCodeUnbindHostFn = void(*)();
}
