cmake_minimum_required(VERSION 3.22)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>") # static VC++ runtime: no redistributable needed on other PCs
# The version lives in version.txt ("0.1.0-beta2"): bump it there whenever a feature is added (the installer script reads it too).
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/version.txt" APP_VERSION_FULL)
string(STRIP "${APP_VERSION_FULL}" APP_VERSION_FULL)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/version.txt")
string(REGEX MATCH "^[0-9]+\\.[0-9]+\\.[0-9]+" APP_VERSION_NUM "${APP_VERSION_FULL}")
project(TrackerDAW VERSION ${APP_VERSION_NUM} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
if(CMAKE_CROSSCOMPILING AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND DEFINED MT_SYSROOT)
    include("${CMAKE_CURRENT_SOURCE_DIR}/linux/deps.cmake")   # the Linux build made on Windows (linux/build_linux.bat)
endif()
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.17-security   # (0.3.253: was 8.0.4; 8.0.15+ bundle the VST3 SDK 3.8 under the MIT licence; JUCE 9 has its own, newer EULA)
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/patch_juce.cmake")

juce_add_gui_app(TrackerDAW PRODUCT_NAME "M-Track3r"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon512.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon256.png"
    # (macOS only: the app bundle, and the question for the microphone when something is recorded)
    BUNDLE_ID "com.mtrack3r.app"
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "M-Track3r records from your audio inputs when you ask it to.")

if(WIN32)
    # The version resource of the exe (company, description, file version): JUCE writes its own only once, so a user-defined one (assets/version.rc.in) takes its place.
    # APP_COMPANY is the name Windows shows as the maker in the file's Properties; set it to the name on the code-signing certificate.
    set(APP_COMPANY "M-Track3r" CACHE STRING "Company / publisher name in the version resource of the exe")
    string(REPLACE "." "," APP_VERSION_RC "${APP_VERSION_NUM},0")
    set(APP_VERSION_RC_FILE "${CMAKE_CURRENT_BINARY_DIR}/mtrack3r_version.rc")
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/assets/version.rc.in" "${APP_VERSION_RC_FILE}" @ONLY)
    get_target_property(APP_JUCE_GEN TrackerDAW JUCE_GENERATED_SOURCES_DIRECTORY)
    # (the resource compiler does not see what the .rc includes: say it, or a new version number would not reach the exe)
    set_source_files_properties("${APP_JUCE_GEN}/TrackerDAW_resources.rc" PROPERTIES OBJECT_DEPENDS "${APP_VERSION_RC_FILE}")
endif()

target_sources(TrackerDAW PRIVATE
    Source/Main.cpp
    Source/MainComponent.cpp
    Source/Song.cpp
    Source/Import.cpp
    Source/Engine.cpp
    Source/Effects.cpp
    Source/VideoEncoder.cpp
    Source/KeyPressure.cpp)

# The sounds of the "Ferrofluid" demo, made by tools/render_neuro_samples.py; the OGG copies (M-Track3r.exe --neuro-ogg assets/neuro) replace the WAV files that have one
file(GLOB NEURO_SAMPLES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/neuro/ogg/*.ogg")
file(GLOB NEURO_WAVS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/neuro/*.wav")
foreach(w IN LISTS NEURO_WAVS)
    get_filename_component(n "${w}" NAME_WE)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets/neuro/ogg/${n}.ogg")
        list(APPEND NEURO_SAMPLES "${w}")
    endif()
endforeach()
juce_add_binary_data(NeuroSamples NAMESPACE NeuroData HEADER_NAME NeuroData.h SOURCES ${NEURO_SAMPLES})
target_link_libraries(TrackerDAW PRIVATE NeuroSamples)

# The licences of the third-party software (Help > About M-Track3r and licences), made by tools/make_notices.py
juce_add_binary_data(Notices NAMESPACE NoticesData HEADER_NAME NoticesData.h SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/assets/THIRD_PARTY_NOTICES.txt")
target_link_libraries(TrackerDAW PRIVATE Notices)

target_compile_definitions(TrackerDAW PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AU=0
    JUCE_PLUGINHOST_LADSPA=0
    $<$<BOOL:${WIN32}>:JUCE_ASIO=1>
    JUCE_USE_CAMERA=$<BOOL:${WIN32}>   # (JUCE has no camera on Linux; on macOS it is left out too, untested)
    $<$<PLATFORM_ID:Linux>:JUCE_JACK=1>                  # (Linux: JACK, also what PipeWire offers)
    $<$<NOT:$<BOOL:${WIN32}>>:JUCE_USE_MP3AUDIOFORMAT=1> # (Windows reads MP3 samples by itself)
    $<$<BOOL:${WIN32}>:JUCE_USER_DEFINED_RC_FILE="${APP_VERSION_RC_FILE}">
    JUCE_APPLICATION_NAME_STRING="M-Track3r"
    JUCE_APPLICATION_VERSION_STRING="${APP_VERSION_FULL}")

target_link_libraries(TrackerDAW PRIVATE
    juce::juce_gui_basics
    juce::juce_gui_extra
    juce::juce_audio_utils
    juce::juce_audio_devices
    juce::juce_audio_formats
    juce::juce_audio_processors
    juce::juce_audio_basics
    juce::juce_core
    juce::juce_cryptography
    juce::juce_opengl
    juce::juce_video
    juce::juce_recommended_config_flags)

target_include_directories(TrackerDAW PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party ${CMAKE_CURRENT_SOURCE_DIR}/third_party/clap/include)   # (clap: the official CLAP headers, MIT licence)
if(WIN32)
    # ASIO: Steinberg ASIO SDK (GPLv3 / ASIO licence), headers in third_party/ASIOSDK
    target_include_directories(TrackerDAW PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/ASIOSDK/common)
    # Steam runtime for online co-op (loaded at run time; the app also works without it)
    add_custom_command(TARGET TrackerDAW POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_CURRENT_SOURCE_DIR}/third_party/steam/steam_api64.dll $<TARGET_FILE_DIR:TrackerDAW>)
    # Linker map: turns the addresses in the trouble log (tracker.log) into function names
    target_link_options(TrackerDAW PRIVATE /MAP /STACK:16777216)   # (the built-in checks keep several whole Songs on the main thread's stack; the default 1 MB is not enough once a Song grows; 16 MB since 0.3.260: 32 settings per effect slot)
endif()
