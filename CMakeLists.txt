cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
project(Swarmscape VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Same JUCE checkout as the other projects; override with -DJUCE_DIR=/path/to/JUCE
set(JUCE_DIR "$ENV{HOME}/Downloads/Software/JUCE" CACHE PATH "Path to JUCE")
if(NOT EXISTS "${JUCE_DIR}/CMakeLists.txt")
  message(FATAL_ERROR "JUCE not found at ${JUCE_DIR}. Pass -DJUCE_DIR=...")
endif()
add_subdirectory(${JUCE_DIR} JUCE)

function(swarmscape_app target name id source)
  juce_add_gui_app(${target} PRODUCT_NAME "${name}" BUNDLE_ID "${id}" ${ARGN})
  juce_generate_juce_header(${target})
  target_sources(${target} PRIVATE ${source})
  target_include_directories(${target} PRIVATE core)
  target_compile_definitions(${target} PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(${target}
    PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endfunction()

swarmscape_app(Swarmscape "Swarmscape" "info.mikecassidy.swarmscape" app/Main.cpp ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/app/icon/icon.png" MICROPHONE_PERMISSION_ENABLED TRUE
  MICROPHONE_PERMISSION_TEXT "Swarmscape turns sounds from the room into food for its creatures while Listen is on.")
# The recordings it starts with travel inside the app. FLAC, so nothing is lost.
file(GLOB starter_sounds CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/sounds/Normals/*.flac")
target_sources(Swarmscape PRIVATE ${starter_sounds})
set_source_files_properties(${starter_sounds} PROPERTIES HEADER_FILE_ONLY TRUE MACOSX_PACKAGE_LOCATION "Resources/Normals")

# The two-equation instrument from step 1. Only built when asked for: cmake --build build --target MayLeonard
swarmscape_app(MayLeonard "May-Leonard" "info.mikecassidy.swarmscape.mayleonard" app/MayLeonardMain.cpp)
set_target_properties(MayLeonard PROPERTIES EXCLUDE_FROM_ALL TRUE)

# The core must keep building without JUCE.
enable_testing()
foreach(name core world grain corpus niche voice life you stomach throat ring company elements)
  add_executable(${name}_test tests/${name}_test.cpp)
  add_test(NAME ${name} COMMAND ${name}_test)
endforeach()
set_tests_properties(core grain throat ring elements PROPERTIES RUN_SERIAL TRUE) # they measure CPU time
set_tests_properties(life PROPERTIES PROCESSORS 4) # it runs four worlds at once
