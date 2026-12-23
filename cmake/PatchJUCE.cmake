# The VST3 host of JUCE handles restartComponent() directly within the call of the plugin, if it comes from the message
# thread. Plugins do this from within setActive() or while holding a lock that their process() needs, which ends in a
# deadlock. Always handle it asynchronously. JUCE stays an unmodified submodule, so change it here.
set(AG_JUCE_FILE "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/modules/juce_audio_processors/format_types/juce_VST3Common.h")
set(AG_JUCE_OLD "if (MessageManager::getInstance()->isThisTheMessageThread())")
set(AG_JUCE_NEW "if (false) // AudioGridder: always handle this asynchronously")

if(NOT EXISTS "${AG_JUCE_FILE}")
  message(FATAL_ERROR "JUCE is missing, run: git submodule update --init")
endif()

file(READ "${AG_JUCE_FILE}" AG_JUCE_CONTENT)
string(FIND "${AG_JUCE_CONTENT}" "${AG_JUCE_NEW}" AG_JUCE_DONE)
if(AG_JUCE_DONE EQUAL -1)
  string(FIND "${AG_JUCE_CONTENT}" "${AG_JUCE_OLD}" AG_JUCE_POS)
  if(AG_JUCE_POS EQUAL -1)
    message(FATAL_ERROR "Can't patch ${AG_JUCE_FILE}")
  endif()
  string(REPLACE "${AG_JUCE_OLD}" "${AG_JUCE_NEW}" AG_JUCE_CONTENT "${AG_JUCE_CONTENT}")
  file(WRITE "${AG_JUCE_FILE}" "${AG_JUCE_CONTENT}")
  message(STATUS "Patched ${AG_JUCE_FILE}")
endif()
