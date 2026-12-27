#include "SpaceGame/levels/LevelLoader.h"

namespace ioj {
auto FLevelLoadErrors::format(FStringView const source_path) const -> FString {
    TArray<FString> messages;
    messages.Reserve(errors.Num());
    for (auto const& error : errors) {
        messages.Add(error.message);
    }

    return FString::Printf(TEXT("Failed to load '%s':\n%s"),
                           *FString{source_path},
                           *FString::Join(messages, TEXT("\n")));
}
}
