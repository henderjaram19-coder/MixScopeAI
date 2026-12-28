cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
project(MixScopeAI VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)
juce_add_plugin(MixScopeAI PRODUCT_NAME "MixScopeAI" COMPANY_NAME "MixScope"
  BUNDLE_ID com.mixscope.ai PLUGIN_MANUFACTURER_CODE Mxsc PLUGIN_CODE Mxs1
  FORMATS VST3 AU Standalone VST3_CATEGORIES Fx Analyzer)
juce_add_binary_data(MixScopeData SOURCES Source/mixscope_v2.sh)
target_sources(MixScopeAI PRIVATE Source/Plugin.cpp)
target_compile_definitions(MixScopeAI PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(MixScopeAI PRIVATE MixScopeData juce::juce_audio_utils
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
enable_testing()
add_executable(meter_test Tests/meter_test.cpp)
add_test(NAME meter COMMAND meter_test)
