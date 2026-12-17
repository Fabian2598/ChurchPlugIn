cmake_minimum_required(VERSION 3.22)

project(Sanctum VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")
if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")
endif()
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# ---- JUCE -----------------------------------------------------------------------
# Uses ./JUCE if present, otherwise downloads JUCE 8.0.9 automatically.
# Override with -DSANCTUM_JUCE_PATH=/path/to/JUCE (e.g. JUCE 7.0.12 for MinGW cross-builds).
if(SANCTUM_JUCE_PATH)
    add_subdirectory(${SANCTUM_JUCE_PATH} JUCE)
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory(JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.9
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

# moduleinfo.json generation runs a helper exe after the build, which can't run when cross-compiling
set(SANCTUM_VST3_MANIFEST TRUE)
if(CMAKE_CROSSCOMPILING)
    set(SANCTUM_VST3_MANIFEST FALSE)
endif()

# ---- Plugin ---------------------------------------------------------------------
juce_add_plugin(Sanctum
    COMPANY_NAME "Sanctum Audio"
    BUNDLE_ID com.sanctumaudio.churchreverb
    PLUGIN_MANUFACTURER_CODE Snct
    PLUGIN_CODE Chrv
    FORMATS VST3 AU Standalone
    PRODUCT_NAME "Sanctum Church Reverb"
    DESCRIPTION "Church, cathedral and basilica reverb"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Reverb
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_AUTO_MANIFEST ${SANCTUM_VST3_MANIFEST}
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(Sanctum PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(Sanctum PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Sanctum
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)

if(MINGW)
    # self-contained DLL: no libstdc++/libgcc/winpthread runtime DLLs needed on the user's machine
    target_link_options(Sanctum PUBLIC -static -static-libgcc -static-libstdc++)
endif()

# ---- Offline tests (render impulse response, measure RT60, UI snapshot) ----------
option(SANCTUM_BUILD_TESTS "Build the offline test tool" OFF)
if(SANCTUM_BUILD_TESTS)
    add_executable(SanctumTests tests/Tests.cpp)
    target_include_directories(SanctumTests PRIVATE Source $<TARGET_PROPERTY:Sanctum,INCLUDE_DIRECTORIES>)
    target_compile_definitions(SanctumTests PRIVATE $<TARGET_PROPERTY:Sanctum,COMPILE_DEFINITIONS>)
    target_link_libraries(SanctumTests PRIVATE Sanctum)
endif()
