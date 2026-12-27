cmake_minimum_required(VERSION 3.22)
project(BaixoRig VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")

# JUCE: usa uma cópia local (-DJUCE_DIR=...) ou baixa do GitHub
if(JUCE_DIR)
  add_subdirectory(${JUCE_DIR} juce)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(BaixoRig
  PRODUCT_NAME "BaixoRig"
  COMPANY_NAME "BaixoRig"
  PLUGIN_MANUFACTURER_CODE Bxrg
  PLUGIN_CODE Bxr1
  FORMATS VST3
  VST3_CATEGORIES Fx Distortion Dynamics)

target_sources(BaixoRig PRIVATE Source/Plugin.cpp)
target_compile_definitions(BaixoRig PUBLIC
  JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(BaixoRig PRIVATE juce::juce_audio_processors juce::juce_dsp
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
