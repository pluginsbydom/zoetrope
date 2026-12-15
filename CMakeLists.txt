cmake_minimum_required(VERSION 3.24)

# One build for Apple Silicon and Intel Macs. Ignored on Windows.
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET 11.0 CACHE STRING "")

project(Zoetrope VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# The C++ runtime is linked in, so the plugin loads on machines without the VC++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Plugins in this workspace can share one JUCE checkout. Anywhere else, it is downloaded.
foreach(up .. ../..)
    set(shared "${CMAKE_CURRENT_SOURCE_DIR}/${up}/build-ninja/_deps/juce-src")
    if(NOT FETCHCONTENT_SOURCE_DIR_JUCE AND EXISTS "${shared}/CMakeLists.txt")
        set(FETCHCONTENT_SOURCE_DIR_JUCE "${shared}" CACHE PATH "")
    endif()
endforeach()
include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.2
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(JUCE)

juce_add_binary_data(ZoetropeFonts
    HEADER_NAME ZoetropeFonts.h
    NAMESPACE ZoetropeFonts
    SOURCES
        assets/fonts/BricolageGrotesque-Medium.ttf
        assets/fonts/BricolageGrotesque-Bold.ttf
        assets/fonts/BricolageGrotesque-ExtraBold.ttf
)

file(GLOB ZOETROPE_SOURCES CONFIGURE_DEPENDS src/*.cpp src/*.h)

set(ZOETROPE_LIBRARIES
    ZoetropeFonts
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_gui_basics
)

juce_add_plugin(Zoetrope
    COMPANY_NAME "Plugins by Dom"
    BUNDLE_ID "com.pluginsbydom.zoetrope"
    PLUGIN_MANUFACTURER_CODE Zotr
    PLUGIN_CODE Zoe1
    FORMATS VST3 Standalone
    VST3_CATEGORIES Fx Modulation
    PRODUCT_NAME "Zoetrope"
    DESCRIPTION "Curve-drawn stutter and multi-effect"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.png"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    MICROPHONE_PERMISSION_ENABLED TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
)

target_sources(Zoetrope PRIVATE ${ZOETROPE_SOURCES})
target_compile_definitions(Zoetrope PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)
target_link_libraries(Zoetrope PRIVATE
    ${ZOETROPE_LIBRARIES}
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)
juce_generate_juce_header(Zoetrope)

option(ZOETROPE_BUILD_TESTS "Build native tests" ON)
if(ZOETROPE_BUILD_TESTS)
    enable_testing()
    # ZoetropeSnapshot draws the editor to PNG files, for a person to look at.
    foreach(tool ZoetropeTests ZoetropeSnapshot)
        juce_add_console_app(${tool} PRODUCT_NAME "${tool}")
        target_sources(${tool} PRIVATE tests/${tool}.cpp ${ZOETROPE_SOURCES})
        target_compile_definitions(${tool} PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
        target_link_libraries(${tool} PRIVATE
            ${ZOETROPE_LIBRARIES}
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
        )
        juce_generate_juce_header(${tool})
    endforeach()
    add_test(NAME ZoetropeTests COMMAND ZoetropeTests)
endif()
