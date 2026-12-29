#pragma once

#include <ioj/host/message_views.h>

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
                                   host::MessagesFromIojToUnrealView const& from_ioj,
                                   host::MessagesFromUnrealToIojView& from_unreal);
    IOJ_GAME_API int IojGame_Tick(host::MessagesFromIojToUnrealView const& from_ioj,
                                  host::MessagesFromUnrealToIojView& from_unreal);
    IOJ_GAME_API int IojGame_Shutdown(host::MessagesFromIojToUnrealView const& from_ioj,
                                      host::MessagesFromUnrealToIojView& from_unreal);
}
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
#undef IOJ_GAME_API
}
