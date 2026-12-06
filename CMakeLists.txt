cmake_minimum_required(VERSION 3.19)
if(NOT DEFINED CMAKE_POLICY_VERSION_MINIMUM)
    set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
endif()
project(CustomVehicleSkin LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    # Static CRT so plugins/components have no external VCRUNTIME dependency.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_compile_options(/utf-8)
endif()

option(CVS_BUILD_OMP "Build native open.mp server component (components/cvs)" ON)
option(CVS_BUILD_SAMP "Build legacy SA-MP server plugin (plugins/cvs)" ON)
option(CVS_BUILD_CLIENT "Build Windows GTA:SA client ASI plugin (vehskin.asi)" OFF)
set(OMP_SDK_DIR "" CACHE PATH "Optional path to an existing open.mp-sdk checkout")

set(CVS_DIST_DIR "${CMAKE_SOURCE_DIR}/dist")

function(cvs_set_output_dir target outdir outname)
    set_target_properties(${target} PROPERTIES
        OUTPUT_NAME "${outname}"
        PREFIX ""
        RUNTIME_OUTPUT_DIRECTORY "${outdir}"
        LIBRARY_OUTPUT_DIRECTORY "${outdir}"
    )
    foreach(cfg Debug Release RelWithDebInfo MinSizeRel)
        string(TOUPPER "${cfg}" CFG_UPPER)
        set_target_properties(${target} PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY_${CFG_UPPER} "${outdir}"
            LIBRARY_OUTPUT_DIRECTORY_${CFG_UPPER} "${outdir}"
        )
    endforeach()
endfunction()

if(CVS_BUILD_OMP)
    if(OMP_SDK_DIR AND EXISTS "${OMP_SDK_DIR}/CMakeLists.txt")
        add_subdirectory("${OMP_SDK_DIR}" "${CMAKE_BINARY_DIR}/omp-sdk" EXCLUDE_FROM_ALL)
    elseif(EXISTS "${CMAKE_SOURCE_DIR}/server/omp-sdk/CMakeLists.txt")
        add_subdirectory("${CMAKE_SOURCE_DIR}/server/omp-sdk" "${CMAKE_BINARY_DIR}/omp-sdk" EXCLUDE_FROM_ALL)
    else()
        include(FetchContent)
        FetchContent_Declare(
            omp_sdk
            GIT_REPOSITORY https://github.com/openmultiplayer/open.mp-sdk.git
            GIT_TAG 08cc69a32d96c0eb8fe063d26c78259e54ca853f
            GIT_SHALLOW TRUE
            GIT_SUBMODULES_RECURSE TRUE
        )
        FetchContent_MakeAvailable(omp_sdk)
    endif()

    add_library(cvs_omp SHARED
        server/omp_main.cpp
    )
    target_include_directories(cvs_omp PRIVATE
        "${CMAKE_SOURCE_DIR}/server"
        "${CMAKE_SOURCE_DIR}/server/sdk"
    )
    target_compile_definitions(cvs_omp PRIVATE
        HAVE_STDINT_H
        _CRT_SECURE_NO_WARNINGS
        _WINSOCK_DEPRECATED_NO_WARNINGS
    )
    target_link_libraries(cvs_omp PRIVATE OMP-SDK)
    if(WIN32)
        target_link_libraries(cvs_omp PRIVATE ws2_32)
    else()
        target_compile_definitions(cvs_omp PRIVATE LINUX)
        target_compile_options(cvs_omp PRIVATE -fPIC -fvisibility=hidden)
        target_link_libraries(cvs_omp PRIVATE pthread dl)
    endif()
    cvs_set_output_dir(cvs_omp "${CVS_DIST_DIR}/omp" "cvs")
endif()

if(CVS_BUILD_SAMP)
    set(CVS_SAMP_SOURCES
        server/main.cpp
        server/sdk/amxplugin.cpp
    )
    if(MSVC)
        list(APPEND CVS_SAMP_SOURCES server/plugin.def)
    endif()
    add_library(cvs_samp SHARED ${CVS_SAMP_SOURCES})
    target_include_directories(cvs_samp PRIVATE
        "${CMAKE_SOURCE_DIR}"
        "${CMAKE_SOURCE_DIR}/server"
        "${CMAKE_SOURCE_DIR}/server/sdk"
    )
    target_compile_definitions(cvs_samp PRIVATE
        HAVE_STDINT_H
        _CRT_SECURE_NO_WARNINGS
        _WINSOCK_DEPRECATED_NO_WARNINGS
    )
    if(WIN32)
        target_link_libraries(cvs_samp PRIVATE ws2_32)
        if(MINGW)
            target_link_options(cvs_samp PRIVATE -Wl,--kill-at)
        endif()
    else()
        target_compile_definitions(cvs_samp PRIVATE LINUX)
        target_compile_options(cvs_samp PRIVATE -fPIC -fvisibility=hidden)
        target_link_libraries(cvs_samp PRIVATE pthread dl)
    endif()
    cvs_set_output_dir(cvs_samp "${CVS_DIST_DIR}" "cvs")
endif()

if(CVS_BUILD_CLIENT AND WIN32)
    add_library(vehskin SHARED
        client/main.cpp
    )
    target_compile_definitions(vehskin PRIVATE
        _CRT_SECURE_NO_WARNINGS
        NOMINMAX
    )
    target_link_libraries(vehskin PRIVATE
        winhttp
        user32
        gdi32
        comctl32
        d3d9
        gdiplus
    )
    cvs_set_output_dir(vehskin "${CVS_DIST_DIR}" "vehskin")
    set_target_properties(vehskin PROPERTIES SUFFIX ".asi")
endif()
