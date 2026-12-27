#pragma once
// Runs the message loop until done is set or time is up. JUCE's own runDispatchLoop can return at once in a
// command line program, which used to skip every check that waits for it.
#include <atomic>
#include <juce_events/juce_events.h>
#if JUCE_MAC
#include <CoreFoundation/CoreFoundation.h>
#endif

inline bool pumpUntil(const std::atomic<bool>& done, int timeoutMs) {
#if JUCE_MAC
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32)timeoutMs;
    while (!done && juce::Time::getMillisecondCounter() < end) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, true);
#else
    juce::ignoreUnused(timeoutMs);
    juce::MessageManager::getInstance()->runDispatchLoop();
#endif
    return done;
}
