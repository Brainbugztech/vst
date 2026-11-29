# Mac-Build nur fuer Brainbugz Sequence (Universal Binary: Apple Silicon + Intel, VST3 + AU)
cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")

project(BrainbugzSequenceMac VERSION 0.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.9
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

# ---- Brain Bugz Center (Lizenz + Updates), gleiche Regeln wie Shared/CMakeLists.txt
# Schluessel-Datei bb_center_keys.h liegt nie im Repo: im GitHub-Build kommt sie aus dem Secret BB_CENTER_KEYS,
# lokal aus Shared/bb_center oder dem Ordner in der Umgebungsvariable BB_CENTER_KEYS_DIR.
set(_bb_module "${CMAKE_CURRENT_SOURCE_DIR}/../../../Shared/bb_center")
set(BB_CENTER_ENABLED OFF)
foreach(_dir "${_bb_module}" "$ENV{BB_CENTER_KEYS_DIR}")
    if(NOT BB_CENTER_ENABLED AND NOT "${_dir}" STREQUAL "" AND EXISTS "${_dir}/bb_center_keys.h")
        file(READ "${_dir}/bb_center_keys.h" _bb_keys_text)
        if(_bb_keys_text MATCHES "BB_KEYS_CONFIGURED")
            set(BB_CENTER_ENABLED ON)
            set(_bb_keys_dir "${_dir}")
        endif()
    endif()
endforeach()
if(BB_CENTER_ENABLED)
    juce_add_module("${_bb_module}")
    target_include_directories(bb_center INTERFACE "${_bb_keys_dir}")
    message(STATUS "Brain Bugz Center: MIT Lizenzsystem")
else()
    message(WARNING "Brain Bugz Center: bb_center_keys.h fehlt -> Sequence ohne Lizenzsystem")
endif()

add_subdirectory(.. Sequence)
