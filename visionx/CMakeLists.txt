cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
project(VisionX VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)

include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

set(FORMATS VST3)
if(APPLE)
  list(APPEND FORMATS AU)
endif()
juce_add_plugin(VisionX
  PRODUCT_NAME "VISION X" COMPANY_NAME "VisionX"
  BUNDLE_ID com.visionx.analyzer
  PLUGIN_MANUFACTURER_CODE Vsnx PLUGIN_CODE Vx01
  FORMATS ${FORMATS}
  AU_MAIN_TYPE kAudioUnitType_Effect
  VST3_CATEGORIES Fx Analyzer)
target_sources(VisionX PRIVATE Source/Plugin.cpp)
target_compile_definitions(VisionX PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(VisionX
  PRIVATE juce::juce_audio_utils juce::juce_dsp
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

enable_testing()
add_executable(MeterTests Tests/tests.cpp)
add_test(NAME meters COMMAND MeterTests)
add_executable(NullTest Tests/null_test.cpp)
target_link_libraries(NullTest PRIVATE VisionX)
target_include_directories(NullTest PRIVATE $<TARGET_PROPERTY:VisionX,INCLUDE_DIRECTORIES>)
target_compile_definitions(NullTest PRIVATE $<TARGET_PROPERTY:VisionX,COMPILE_DEFINITIONS>)
add_test(NAME null COMMAND NullTest)
