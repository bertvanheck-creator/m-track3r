# M-Track3r's changes to JUCE. Included right after JUCE is fetched; safe to run on every configure, and it stops the build when
# the JUCE code no longer looks the way a change expects (after a JUCE update: check the change and bring it up to date).

# VST3 hosting: a bus that is switched off gets silent channels instead of null pointers. M-Track3r switches the extra inputs (side
# chains) of a plug-in off, and some plug-ins read them anyway: Imaginando VS2 / VS2fx (8 extra inputs) ended the whole program on
# their first block of audio. The bus stays switched off, so a plug-in that behaves sees no difference.
# (JUCE 8.0.9+ moved the file to the juce_audio_processors_headless module; 8.0.4 had it in juce_audio_processors)
set(_file "${juce_SOURCE_DIR}/modules/juce_audio_processors_headless/format_types/juce_VST3Common.h")
if(NOT EXISTS "${_file}")
    set(_file "${juce_SOURCE_DIR}/modules/juce_audio_processors/format_types/juce_VST3Common.h")
endif()
file(READ "${_file}" _code)
if(NOT _code MATCHES "silentChannel")
    set(_old_ptr [=[: nullptr);]=])
    set(_new_ptr [=[: silentChannel<FloatType> (buffer.getNumSamples()));   // M-Track3r: never a null channel]=])
    set(_old_member [=[std::vector<Steinberg::Vst::AudioBusBuffers> busBuffers;]=])
    set(_new_member [=[std::vector<Steinberg::Vst::AudioBusBuffers> busBuffers;

    // M-Track3r: the channels of a switched-off bus (zeroed every time they are handed out: a plug-in may have written into them)
    template <typename FloatType>
    FloatType* silentChannel (int numSamples) const
    {
        auto& s = silence (detail::Tag<FloatType>{});
        if ((int) s.size() < numSamples) s.resize ((size_t) numSamples);
        std::fill_n (s.begin(), numSamples, FloatType());
        return s.data();
    }

    std::vector<float>&  silence (detail::Tag<float>)  const { return silentFloat; }
    std::vector<double>& silence (detail::Tag<double>) const { return silentDouble; }
    mutable std::vector<float>  silentFloat  = std::vector<float>  (16384);
    mutable std::vector<double> silentDouble;]=])

    foreach(_which ptr member)
        string(FIND "${_code}" "${_old_${_which}}" _first)
        string(FIND "${_code}" "${_old_${_which}}" _last REVERSE)
        if(_first EQUAL -1 OR NOT _first EQUAL _last)
            message(FATAL_ERROR "patch_juce.cmake: expected exactly one '${_old_${_which}}' in ${_file}")
        endif()
        string(REPLACE "${_old_${_which}}" "${_new_${_which}}" _code "${_code}")
    endforeach()
    file(WRITE "${_file}" "${_code}")
    message(STATUS "M-Track3r: patched JUCE (silent channels for switched-off VST3 buses)")
endif()
