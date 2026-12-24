# JUCE stays an unmodified submodule, so apply small fixes here.
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/modules")
  message(FATAL_ERROR "JUCE is missing, run: git submodule update --init")
endif()

function(ag_patch_juce file old new)
  set(path "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/modules/${file}")
  file(READ "${path}" content)
  string(FIND "${content}" "${new}" done)
  if(done EQUAL -1)
    string(FIND "${content}" "${old}" pos)
    if(pos EQUAL -1)
      message(FATAL_ERROR "Can't patch ${path}")
    endif()
    string(REPLACE "${old}" "${new}" content "${content}")
    file(WRITE "${path}" "${content}")
    message(STATUS "Patched ${path}")
  endif()
endfunction()

# The VST3 host of JUCE handles restartComponent() directly within the call of the plugin, if it comes from the message
# thread. Plugins do this from within setActive() or while holding a lock that their process() needs, which ends in a
# deadlock. Always handle it asynchronously.
ag_patch_juce("juce_audio_processors/format_types/juce_VST3Common.h"
              "if (MessageManager::getInstance()->isThisTheMessageThread())"
              "if (false) // AudioGridder: always handle this asynchronously")

# When a host adds buses to an Audio Unit, the layout of the wrong bus gets updated and the last bus ends up without a
# valid layout. macOS then retries to read its format for about 0.6s, whenever Logic opens a multi output instance.
# Fixed in JUCE since September 2026 ("AU Client: Tidy up bus count negotiation").
ag_patch_juce("juce_audio_plugin_client/AU/juce_AU_Wrapper.mm"
              "syncAudioUnitWithChannelSet (isInput, busNr,\n"
              "syncAudioUnitWithChannelSet (isInput, busNr + 1,\n")
