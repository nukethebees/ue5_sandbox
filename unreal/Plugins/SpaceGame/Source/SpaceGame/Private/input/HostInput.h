#pragma once

#include <ioj/host/messages.h>

namespace ioj::host {
void present_input(MenuKey const& key);
void present_input(MenuTextView const& text);
void present_input(MenuPointer const& pointer);
}
