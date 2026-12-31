cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
project(Kolobeat VERSION 2.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")   # один файл без установки библиотек Microsoft
if(APPLE)
  enable_language(OBJC OBJCXX)
endif()

# JUCE: либо готовая папка (-DKB_JUCE=...), либо скачается сама.
if(KB_JUCE)
  add_subdirectory(${KB_JUCE} juce)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 9.0.7 GIT_SHALLOW ON)
  FetchContent_MakeAvailable(JUCE)
endif()

set(KB_CORE src/Model.cpp src/Dsp.cpp src/Plugins.cpp src/Engine.cpp)
set(KB_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_AU=1 JUCE_ASIO=1
    JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_REPORT_APP_USAGE=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_STRICT_REFCOUNTEDPOINTER=0)
set(KB_LIBS juce::juce_audio_utils juce::juce_audio_processors juce::juce_audio_formats juce::juce_dsp juce::juce_gui_extra juce::juce_cryptography)

file(GLOB KB_ASSETS CONFIGURE_DEPENDS assets/*)
juce_add_binary_data(KbAssets SOURCES ${KB_ASSETS})

function(kb_setup target)
  juce_generate_juce_header(${target})
  target_sources(${target} PRIVATE ${KB_CORE})
  target_compile_definitions(${target} PRIVATE ${KB_DEFS})
  target_link_libraries(${target} PRIVATE KbAssets ${KB_LIBS} PUBLIC juce::juce_recommended_config_flags)
  if(MSVC)
    target_compile_options(${target} PRIVATE /utf-8 /bigobj)
  endif()
endfunction()

juce_add_gui_app(Kolobeat PRODUCT_NAME "Misha Studio" COMPANY_NAME "Misha Studio" BUNDLE_ID "app.kolobeat.studio"
  ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.png" MICROPHONE_PERMISSION_ENABLED TRUE MICROPHONE_PERMISSION_TEXT "Misha Studio записывает звук с микрофона, когда ты нажимаешь запись"
  DOCUMENT_EXTENSIONS kolobeat)
file(GLOB KB_UI CONFIGURE_DEPENDS src/ui/*.cpp)
target_sources(Kolobeat PRIVATE ${KB_UI})
target_compile_definitions(Kolobeat PRIVATE KB_VERSION="${PROJECT_VERSION}")
kb_setup(Kolobeat)

juce_add_console_app(KolobeatTests PRODUCT_NAME "KolobeatTests")
target_sources(KolobeatTests PRIVATE tests/Tests.cpp)
target_include_directories(KolobeatTests PRIVATE src)
target_compile_definitions(KolobeatTests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1)
kb_setup(KolobeatTests)