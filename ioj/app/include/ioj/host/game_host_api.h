#pragma once

#include <ioj/host/messages.h>

namespace ioj {
#ifdef IOJ_PLAYER_EXPORTS
#define IOJ_PLAYER_API __declspec(dllexport)
#else
#define IOJ_PLAYER_API __declspec(dllimport)
#endif
extern "C" {
    IOJ_PLAYER_API int IojPlayer_Start(void* instance,
                                       void* window,
                                       wchar_t const* arguments,
                                       host::NativeMessages const& native,
                                       host::UnrealMessages& unreal);
    IOJ_PLAYER_API int IojPlayer_Tick(host::NativeMessages const& native,
                                      host::UnrealMessages& unreal);
    IOJ_PLAYER_API int IojPlayer_Shutdown(host::NativeMessages const& native,
                                          host::UnrealMessages& unreal);
}
#undef IOJ_PLAYER_API
}
