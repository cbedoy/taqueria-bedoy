// The author's signature, shown in every plugin and on the website.
#pragma once

#include <juce_core/juce_core.h>

namespace taqueria::signature
{
inline juce::String text() { return juce::String::fromUTF8 ("Made by \xf0\x9f\x8c\xae Bedoy"); }
inline const char* const url = "https://github.com/cbedoy";
} // namespace taqueria::signature
