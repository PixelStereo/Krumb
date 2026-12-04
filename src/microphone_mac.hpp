#pragma once

#include <functional>

namespace app
{
enum class MicrophonePermission { Undetermined, Denied, Granted };
MicrophonePermission microphonePermission();
void requestMicrophonePermission(std::function<void(bool)> completed);
}
