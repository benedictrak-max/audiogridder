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

# LV2 names of parameters can't start with a digit. JUCE replaces it, so that the names of 0-9 are all the same and the host
# can't tell the parameters apart.
ag_patch_juce("juce_audio_plugin_client/LV2/juce_LV2_Client.cpp"
              "URL::addEscapeChars (LegacyAudioParameter::getParamID (&param, false), true)"
              "URL::addEscapeChars (\"slot\" + LegacyAudioParameter::getParamID (&param, false), true)")

# Hosts such as Ardour announce the largest block that is ever possible (8192). Prepare the plugin for the block size that is
# really used, if the host tells it. Otherwise the latency is much higher than needed.
ag_patch_juce("juce_audio_plugin_client/LV2/juce_LV2_Client.cpp"
              "return new LV2PluginInstance { sampleRate, *blockSize, pathToBundle, *mapFeature };"
              "const auto nominalUrid = mapFeature->map (mapFeature->handle, LV2_BUF_SIZE__nominalBlockLength);
            const auto* nominalOption = findMatchingOption (options, nominalUrid);
            const auto nominal = nominalOption != nullptr ? parser.parseNumericOption<int64_t> (nominalOption) : blockSize;
            auto* newInstance = new LV2PluginInstance { sampleRate, *blockSize, pathToBundle, *mapFeature };
            if (nominal.hasValue() && *nominal > 0 && *nominal < *blockSize)
                newInstance->setNominalBlockSize (sampleRate, (int) *nominal);
            return newInstance;")
ag_patch_juce("juce_audio_plugin_client/LV2/juce_LV2_Client.cpp"
              "    void connect (uint32_t port, void* data)\n"
              "    void setNominalBlockSize (double sampleRate, int blockSize)
    {
        processor->setRateAndBufferSizeDetails (sampleRate, blockSize);
        processor->prepareToPlay (sampleRate, blockSize);
    }

    void connect (uint32_t port, void* data)\n")

# Audio Units always report a MIDI output if the other formats have one. Ask the plugin instead, see
# PluginProcessor::producesMidi().
ag_patch_juce("juce_audio_plugin_client/AU/juce_AU_Wrapper.mm"
              "case kAudioUnitProperty_MIDIOutputCallbackInfo:\n                    outDataSize = sizeof (CFArrayRef);"
              "case kAudioUnitProperty_MIDIOutputCallbackInfo:
                    if (! juceFilter->producesMidi())
                        break;
                    outDataSize = sizeof (CFArrayRef);")
ag_patch_juce("juce_audio_plugin_client/AU/juce_AU_Wrapper.mm"
              "case kAudioUnitProperty_MIDIOutputCallback:\n                    outDataSize = sizeof (AUMIDIOutputCallbackStruct);"
              "case kAudioUnitProperty_MIDIOutputCallback:
                    if (! juceFilter->producesMidi())
                        break;
                    outDataSize = sizeof (AUMIDIOutputCallbackStruct);")
ag_patch_juce("juce_audio_plugin_client/AU/juce_AU_Wrapper.mm"
              "case kAudioUnitProperty_MIDIOutputCallbackInfo:\n                {"
              "case kAudioUnitProperty_MIDIOutputCallbackInfo:
                {
                    if (! juceFilter->producesMidi())
                        break;
")
ag_patch_juce("juce_audio_plugin_client/AU/juce_AU_Wrapper.mm"
              "case kAudioUnitProperty_MIDIOutputCallback:\n                    if (inDataSize"
              "case kAudioUnitProperty_MIDIOutputCallback:
                    if (! juceFilter->producesMidi())
                        break;
                    if (inDataSize")
