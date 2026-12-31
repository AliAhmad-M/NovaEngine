#include <Core/HostContext.h>
#include <Core/Services.h>
#include <Core/Debug.h>
#include <Core/Behavior/BehaviorRegistry.h>

#include <glad/glad.h>
#include <imgui.h>

#ifdef _WIN32
#define NOVA_GAMECODE_EXPORT extern "C" __declspec(dllexport)
#else
#define NOVA_GAMECODE_EXPORT extern "C" __attribute__((visibility("default")))
#endif

NOVA_GAMECODE_EXPORT bool NovaGameCode_BindHost(
    const Nova::HostContext* ctx,
    void (*onBehaviorRegistered)(const char* name, void* userData),
    void* userData)
{
    if (!ctx)
        return false;

    if (ctx->abiVersion != Nova::NOVA_HOST_ABI_VERSION ||
        ctx->structSize != sizeof(Nova::HostContext))
    {
        return false;
    }

    if (ctx->logSink)
        Nova::Debug::BindSink(ctx->logSink);

    if (ctx->services)
        Nova::Services::BindInstance(ctx->services);

    if (ctx->imguiContext)
    {
        if (ctx->imguiAllocFn && ctx->imguiFreeFn)
        {
            ImGui::SetAllocatorFunctions(
                reinterpret_cast<ImGuiMemAllocFunc>(ctx->imguiAllocFn),
                reinterpret_cast<ImGuiMemFreeFunc>(ctx->imguiFreeFn),
                ctx->imguiAllocUserData);
        }
        ImGui::SetCurrentContext(reinterpret_cast<ImGuiContext*>(ctx->imguiContext));
    }

    if (ctx->glGetProcAddress)
    {
        gladLoadGLLoader(reinterpret_cast<GLADloadproc>(ctx->glGetProcAddress));
    }

    if (ctx->behaviorRegistry)
    {
        const auto names = Nova::BehaviorRegistry::Local().TransferTo(*ctx->behaviorRegistry);
        Nova::BehaviorRegistry::BindInstance(ctx->behaviorRegistry);

        if (onBehaviorRegistered)
        {
            for (const auto& name : names)
                onBehaviorRegistered(name.c_str(), userData);
        }
    }

    return true;
}

NOVA_GAMECODE_EXPORT void NovaGameCode_UnbindHost()
{
    Nova::BehaviorRegistry::BindInstance(nullptr);
    Nova::BehaviorRegistry::Local().Clear();
    Nova::Services::BindInstance(nullptr);
    Nova::Debug::BindSink(nullptr);
    ImGui::SetCurrentContext(nullptr);
}
