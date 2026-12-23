/*
 * Licensed under MIT (https://github.com/apohl79/audiogridder/blob/master/COPYING)
 */

#include "ThreadPriority.hpp"

// This is a separate file, as windows.h and juce::Rectangle don't get along
#ifdef _WIN32
#include <windows.h>
#endif

namespace e47 {

void lowerCurrentThreadPriority() {
#ifdef _WIN32
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#endif
}

}  // namespace e47
