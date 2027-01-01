cmake_minimum_required(VERSION 3.22)
project(Driftfield VERSION 0.3.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Use an explicitly specified checkout, or the project's JUCE folder if present.
if(JUCE_DIR_LOCAL)
  add_subdirectory("${JUCE_DIR_LOCAL}" JUCE)
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
  add_subdirectory(JUCE)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
                       GIT_TAG 8.0.8 GIT_SHALLOW TRUE GIT_PROGRESS TRUE)
  set(FETCHCONTENT_QUIET OFF)
  FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(Driftfield
  PRODUCT_NAME "Driftfield"
  COMPANY_NAME "Homebrew"
  PLUGIN_MANUFACTURER_CODE Hmbr
  PLUGIN_CODE Drft
  FORMATS VST3 Standalone
  IS_SYNTH TRUE
  NEEDS_MIDI_INPUT TRUE
  VST3_CATEGORIES Instrument Synth)

target_sources(Driftfield PRIVATE src/Processor.cpp src/Layer.cpp src/Grain.cpp src/Editor.cpp)
target_compile_definitions(Driftfield PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0
  # Standalone only matters here: WASAPI took down system audio on a SoundWire laptop.
  JUCE_WASAPI=0 JUCE_DIRECTSOUND=1)
target_link_libraries(Driftfield
  PRIVATE juce::juce_audio_utils juce::juce_dsp
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

option(DRIFTFIELD_TESTS "Build the render/screenshot test" OFF)
if(DRIFTFIELD_TESTS)
  add_executable(render_test test/render_test.cpp)
  target_link_libraries(render_test PRIVATE Driftfield juce::juce_audio_utils)
  target_include_directories(render_test PRIVATE src
    $<TARGET_PROPERTY:Driftfield,INCLUDE_DIRECTORIES>)
  target_compile_definitions(render_test PRIVATE $<TARGET_PROPERTY:Driftfield,COMPILE_DEFINITIONS>)
endif()
