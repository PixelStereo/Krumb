#pragma once
// Sound files for the plugin, decoded by JUCE into what the engine plays.
#include "host.hpp"

#include <juce_audio_formats/juce_audio_formats.h>

namespace krumbplug
{
//! Whether the name of \p file says it is a sound this build reads
bool isSound(const juce::File& file);

//! The file at its own rate, in all its channels; null if it cannot be read
std::shared_ptr<app::Sound> readSound(const juce::File& file);

//! The sounds of a folder, in natural order
juce::Array<juce::File> soundsIn(const juce::File& folder);

//! The engine reads a sound frame for frame: it has to be at the host's rate
std::shared_ptr<app::Sound> atRate(const std::shared_ptr<app::Sound>& sound, double rate);
}
