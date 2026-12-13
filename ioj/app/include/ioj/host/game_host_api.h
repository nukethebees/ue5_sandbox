#pragma once

#include <ioj/host/messages.h>

namespace ioj {
#ifdef IOJ_GAME_EXPORTS
#define IOJ_GAME_API __declspec(dllexport)
#else
#define IOJ_GAME_API __declspec(dllimport)
#endif
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-snake-case"
#endif
extern "C" {
    IOJ_GAME_API int IojGame_Start(void* instance,
                                   void* window,
                                   wchar_t const* arguments,
                                   host::NativeMessages const& native,
                                   host::UnrealMessages& unreal);
    IOJ_GAME_API int IojGame_Tick(host::NativeMessages const& native, host::UnrealMessages& unreal);
    IOJ_GAME_API int IojGame_Shutdown(host::NativeMessages const& native,
                                      host::UnrealMessages& unreal);
}
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
#undef IOJ_GAME_API
}
