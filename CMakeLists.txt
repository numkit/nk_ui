cmake_minimum_required(VERSION 3.21)
project(numkit_nk_ui VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    foreach(_ig_env "$ENV{USERPROFILE}" "$ENV{HOME}")
        if(NOT "${_ig_env}" STREQUAL "")
            file(TO_CMAKE_PATH "${_ig_env}/.numkit" _ig_pfx)
            list(APPEND CMAKE_IGNORE_PREFIX_PATH "${_ig_pfx}")
        endif()
    endforeach()
endif()

if(MSVC)
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/MP> $<$<COMPILE_LANGUAGE:CXX>:/bigobj>)
else()
    add_compile_options(-Wall -Wextra -fPIC)
endif()

option(NUMKIT_NK_UI_WITH_GUIKIT "Build GuiKit host adapter target (numkit_nk_ui)" ON)
option(NUMKIT_NK_UI_WITH_NATIVE "Enable standalone MainWindow runner in numkit_nk_ui" ON)
option(NUMKIT_NK_UI_WITH_AOT    "Build AOT codegen extension target (numkit_nk_ui_aot)" ON)
option(NUMKIT_NK_UI_DEFER_OPTIONAL_TARGETS "Defer creating optional GuiKit/AOT targets until numkit_nk_ui_enable_optional_targets()" OFF)
option(NUMKIT_BUILD_TESTS       "Build GoogleTest suite for numkit_nk_ui" ON)

include(FetchContent)

# Keep subproject test/example suites disabled when built standalone.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(KEEL_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(KEEL_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
    set(KEEL_COMPRESS_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(KEEL_IMAGEFILE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(KEEL_FONT_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(KEEL_JSON_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(KEEL_VMATH_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(KEEL_REGEX_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(KEEL_RANDOM_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(KEEL_SPARSE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(GUIKIT_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(GUIKIT_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(GUIKIT_TEXT_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(GUIKIT_TEXT_USE_FREETYPE OFF CACHE BOOL "" FORCE)
    set(GUIKIT_NATIVE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(GUIKIT_NATIVE_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(GUIKIT_NATIVE_INSTALL OFF CACHE BOOL "" FORCE)
endif()

# ── 1. Local sibling keelcpp checkouts (standalone only) ──────────────────
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(_NK_UI_KEEL_SPECS
        "keel|keel::keel|KEEL|keel|https://github.com/keelcpp/keel.git|main"
        "keel_vmath|keel::vmath|KEEL_VMATH|vmath|https://github.com/keelcpp/vmath.git|main"
        "keel_regex|keel::regex|KEEL_REGEX|regex|https://github.com/keelcpp/regex.git|2c31fc8c67af1dd79b712b08558242c82cde08d4"
        "keel_random|keel::random|KEEL_RANDOM|random|https://github.com/keelcpp/random.git|main"
        "keel_sparse|keel::sparse|KEEL_SPARSE|sparse|https://github.com/keelcpp/sparse.git|main"
    )
    if(NUMKIT_NK_UI_WITH_GUIKIT)
        list(APPEND _NK_UI_KEEL_SPECS
            "keel_compress|keel::compress|KEEL_COMPRESS|compress|https://github.com/keelcpp/compress.git|619ccd21306d6fb985cdc589a97aceb82b5df918"
            "keel_imagefile|keel::imagefile|KEEL_IMAGEFILE|imagefile|https://github.com/keelcpp/imagefile.git|50cc68bb790aba973f76ee252686eafb17b3e8a4"
            "keel_font|keel::font|KEEL_FONT|font|https://github.com/keelcpp/font.git|d3b246e863739a7c8dcea6bb0ecfa7b18c457582"
            "keel_json|keel::json|KEEL_JSON|json|https://github.com/keelcpp/json.git|main"
        )
    endif()
    foreach(_keel_spec IN LISTS _NK_UI_KEEL_SPECS)
        string(REPLACE "|" ";" _kp "${_keel_spec}")
        list(GET _kp 0 _kname)
        list(GET _kp 1 _ktgt)
        list(GET _kp 2 _kvar)
        list(GET _kp 3 _kdir)
        list(GET _kp 4 _kurl)
        list(GET _kp 5 _ktag)
        if(NOT DEFINED FETCHCONTENT_SOURCE_DIR_${_kvar})
            foreach(_cand
                "${CMAKE_CURRENT_SOURCE_DIR}/../../../../keelcpp/${_kdir}"
                "${CMAKE_CURRENT_SOURCE_DIR}/../../../keelcpp/${_kdir}"
                "${CMAKE_CURRENT_SOURCE_DIR}/../../keelcpp/${_kdir}"
            )
                if(EXISTS "${_cand}/CMakeLists.txt")
                    get_filename_component(_cand_abs "${_cand}" ABSOLUTE)
                    set(FETCHCONTENT_SOURCE_DIR_${_kvar} "${_cand_abs}" CACHE PATH "")
                    break()
                endif()
            endforeach()
        endif()
        if(NOT TARGET "${_ktgt}")
            if(DEFINED FETCHCONTENT_SOURCE_DIR_${_kvar})
                add_subdirectory("${FETCHCONTENT_SOURCE_DIR_${_kvar}}" "${CMAKE_CURRENT_BINARY_DIR}/_deps/${_kname}" EXCLUDE_FROM_ALL)
            else()
                FetchContent_Declare(${_kname} GIT_REPOSITORY "${_kurl}" GIT_TAG "${_ktag}")
                FetchContent_MakeAvailable(${_kname})
            endif()
        endif()
    endforeach()
endif()

# ── 2. Core dependencies (numkit_engine, numkit_nk_lang) ──────────────────
foreach(_dep_mod engine nk_lang)
    if(NOT TARGET numkit_${_dep_mod})
        set(_NK_UI_SUB_TESTS ${NUMKIT_BUILD_TESTS})
        set(NUMKIT_BUILD_TESTS OFF)
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../${_dep_mod}/CMakeLists.txt")
            add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../${_dep_mod}" _deps/numkit_${_dep_mod} EXCLUDE_FROM_ALL)
        else()
            FetchContent_Declare(numkit_${_dep_mod} GIT_REPOSITORY https://github.com/numkit/${_dep_mod}.git GIT_TAG main)
            FetchContent_MakeAvailable(numkit_${_dep_mod})
        endif()
        set(NUMKIT_BUILD_TESTS ${_NK_UI_SUB_TESTS})
    endif()
endforeach()

# ── 3. Target 1: numkit_nk_ui_core (ZERO guikit, ZERO nk_codegen) ─────────
set(_NUMKIT_NK_UI_ROOT "${CMAKE_CURRENT_SOURCE_DIR}" CACHE INTERNAL "modules/nk_ui root dir")
set(_NUMKIT_NK_UI_BIN  "${CMAKE_CURRENT_BINARY_DIR}" CACHE INTERNAL "modules/nk_ui binary dir")

set(NUMKIT_NK_UI_AOT_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/aot")
file(TO_CMAKE_PATH "${NUMKIT_NK_UI_AOT_INCLUDE_DIR}" NUMKIT_NK_UI_AOT_INCLUDE_DIR)
set(NUMKIT_NK_UI_OWN_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/include")
file(TO_CMAKE_PATH "${NUMKIT_NK_UI_OWN_INCLUDE_DIR}" NUMKIT_NK_UI_OWN_INCLUDE_DIR)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/generated/nk_ui_aot_paths.hpp"
"#pragma once\n"
"#define NUMKIT_NK_UI_AOT_INCLUDE_DIR \"${NUMKIT_NK_UI_AOT_INCLUDE_DIR}\"\n"
"#define NUMKIT_NK_UI_OWN_INCLUDE_DIR \"${NUMKIT_NK_UI_OWN_INCLUDE_DIR}\"\n")

add_library(numkit_nk_ui_core STATIC
    src/ui_native_module.cpp
)
add_library(numkit::nk_ui_core ALIAS numkit_nk_ui_core)

target_include_directories(numkit_nk_ui_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)
target_link_libraries(numkit_nk_ui_core
    PUBLIC
        numkit_engine
        numkit_nk_lang
    PRIVATE
        keel::keel
)

if(DEFINED FETCHCONTENT_SOURCE_DIR_KEEL
   AND EXISTS "${FETCHCONTENT_SOURCE_DIR_KEEL}/cmake/KeelGuidelines.cmake"
   AND NOT COMMAND keel_enforce_guidelines)
    include("${FETCHCONTENT_SOURCE_DIR_KEEL}/cmake/KeelGuidelines.cmake")
endif()

if(COMMAND keel_enforce_guidelines AND NOT TARGET numkit_nk_ui_core_keel_guidelines)
    keel_enforce_guidelines(numkit_nk_ui_core
        SCOPE ALL
        BAN_STL ON
        BAN_RAW_INTS ALL
        BAN_RAW_FLOATS ALL
        BAN_ARITHMETIC_STATIC_CAST ALL
        BAN_VOID_CAST ALL
        ALLOW_STDEXCEPT OFF
        ALLOW_STDEXCEPT_IN_HEADERS OFF
        HEADERS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/include"
        ALLOWED_ANGLE_PREFIXES "numkit/" "keel/"
        EXCLUDE_FILES "guikit_ui_host\\.hpp$" "embedded_ui_manager\\.hpp$" "rt_aot\\.hpp$" "aot_host\\.hpp$"
        WARNINGS OFF
    )
endif()

# ── 4. Deferred GuiKit & AOT targets (invocable after guikit::core exists) ─
function(numkit_nk_ui_enable_optional_targets)
    set(_root "${_NUMKIT_NK_UI_ROOT}")
    set(_bin  "${_NUMKIT_NK_UI_BIN}")

    # Target 2: numkit_nk_ui (GuiKit host + EmbeddedUiAppManager, ZERO nk_codegen)
    if(NUMKIT_NK_UI_WITH_GUIKIT AND TARGET guikit::core AND NOT TARGET numkit_nk_ui)
        add_library(numkit_nk_ui STATIC
            "${_root}/src/guikit_ui_host.cpp"
            "${_root}/src/embedded_ui_manager.cpp"
        )
        add_library(numkit::nk_ui ALIAS numkit_nk_ui)

        target_include_directories(numkit_nk_ui
            PUBLIC
                $<BUILD_INTERFACE:${_root}/include>
                $<INSTALL_INTERFACE:include>
            PRIVATE
                "${_bin}/generated"
        )
        target_link_libraries(numkit_nk_ui
            PUBLIC
                numkit_nk_ui_core
                guikit::core
        )
        if(TARGET guikit::text)
            target_link_libraries(numkit_nk_ui PUBLIC guikit::text)
        endif()
        if(NUMKIT_NK_UI_WITH_NATIVE AND TARGET guikit::native)
            target_link_libraries(numkit_nk_ui PUBLIC guikit::native)
            target_compile_definitions(numkit_nk_ui PUBLIC NUMKIT_GUIKIT_WITH_NATIVE=1)
        endif()
        if(COMMAND keel_enforce_guidelines AND NOT TARGET numkit_nk_ui_keel_guidelines)
            keel_enforce_guidelines(numkit_nk_ui
                SCOPE ALL
                BAN_STL ON
                BAN_RAW_INTS ALL
                BAN_RAW_FLOATS ALL
                BAN_ARITHMETIC_STATIC_CAST ALL
                BAN_VOID_CAST ALL
                ALLOW_STDEXCEPT OFF
                ALLOW_STDEXCEPT_IN_HEADERS OFF
                HEADERS_DIR "${_root}/include"
                ALLOWED_ANGLE_PREFIXES "numkit/" "guikit/" "keel/"
                EXCLUDE_FILES "rt_aot\\.hpp$" "aot_host\\.hpp$"
                WARNINGS OFF
            )
        endif()
    endif()

    # Target 3: numkit_nk_ui_aot (IAotModuleCodegen for "ui" + optional GuiKit AotModuleView)
    if(NUMKIT_NK_UI_WITH_AOT AND NOT EMSCRIPTEN AND TARGET numkit_nk_codegen AND NOT TARGET numkit_nk_ui_aot)
        set(_aot_srcs
            "${_root}/src/ui_aot_codegen.cpp"
            "${_root}/src/aot_host.cpp"
        )
        add_library(numkit_nk_ui_aot STATIC ${_aot_srcs})
        add_library(numkit::nk_ui_aot ALIAS numkit_nk_ui_aot)

        target_include_directories(numkit_nk_ui_aot
            PUBLIC
                $<BUILD_INTERFACE:${_root}/include>
                $<INSTALL_INTERFACE:include>
            PRIVATE
                "${_bin}/generated"
                "${_root}/src"
        )
        target_link_libraries(numkit_nk_ui_aot
            PUBLIC
                numkit_nk_ui_core
                numkit_nk_codegen
        )
        if(COMMAND keel_enforce_guidelines AND NOT TARGET numkit_nk_ui_aot_keel_guidelines)
            set(_aot_gl_excludes "")
            if(NOT TARGET numkit_nk_ui)
                set(_aot_gl_excludes EXCLUDE_FILES "guikit_ui_host\\.hpp$" "embedded_ui_manager\\.hpp$")
            endif()
            keel_enforce_guidelines(numkit_nk_ui_aot
                SCOPE ALL
                BAN_STL ON
                BAN_RAW_INTS ALL
                BAN_RAW_FLOATS ALL
                BAN_ARITHMETIC_STATIC_CAST ALL
                BAN_VOID_CAST ALL
                ALLOW_STDEXCEPT OFF
                ALLOW_STDEXCEPT_IN_HEADERS OFF
                HEADERS_DIR "${_root}/include"
                ALLOWED_ANGLE_PREFIXES "numkit/" "guikit/" "keel/"
                ${_aot_gl_excludes}
                WARNINGS OFF
            )
        endif()
    endif()
    if(TARGET numkit_nk_ui_aot AND TARGET numkit_nk_ui)
        get_target_property(_nk_ui_aot_linked numkit_nk_ui_aot _NK_UI_AOT_LINKED_GUIKIT)
        if(NOT _nk_ui_aot_linked)
            target_link_libraries(numkit_nk_ui_aot PUBLIC numkit_nk_ui)
            target_compile_definitions(numkit_nk_ui_aot PUBLIC NUMKIT_NK_UI_HAS_GUIKIT=1)
            set_target_properties(numkit_nk_ui_aot PROPERTIES _NK_UI_AOT_LINKED_GUIKIT ON)
        endif()
    endif()
endfunction()

# Standalone builds resolve optional GuiKit & nk_codegen automatically.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    if(NUMKIT_NK_UI_WITH_GUIKIT AND NOT TARGET guikit::core)
        set(_GK_SPECS
            "guikit|guikit::core|guikit|https://github.com/guikit/guikit.git|76fc44afce9a80d73f095ba2a6e975288012e411"
            "guikit_text|guikit::text|text|https://github.com/guikit/text.git|71d75663344fefc41d72f0576abc63491c8d6676"
        )
        if(NUMKIT_NK_UI_WITH_NATIVE AND NOT EMSCRIPTEN)
            list(APPEND _GK_SPECS
                "guikit_gl|guikit::gl|gl|https://github.com/guikit/gl.git|6da677efbffe65e5cb7a48298a957d5fa022fe8b"
                "guikit_native|guikit::native|native|https://github.com/guikit/native.git|3a611fa2fbae3e341a10884e410511a729c02b0f"
            )
        endif()
        foreach(_gk_spec IN LISTS _GK_SPECS)
            string(REPLACE "|" ";" _gp "${_gk_spec}")
            list(GET _gp 0 _gname)
            list(GET _gp 1 _gtgt)
            list(GET _gp 2 _gdir)
            list(GET _gp 3 _gurl)
            list(GET _gp 4 _gtag)
            if(NOT TARGET "${_gtgt}")
                set(_gk_found "")
                foreach(_gcand
                    "${CMAKE_CURRENT_SOURCE_DIR}/../../../../guikit/bundle/${_gdir}"
                    "${CMAKE_CURRENT_SOURCE_DIR}/../../../guikit/bundle/${_gdir}"
                    "${CMAKE_CURRENT_SOURCE_DIR}/../../guikit/bundle/${_gdir}"
                    "${CMAKE_CURRENT_SOURCE_DIR}/../../guikit/${_gdir}"
                )
                    if(EXISTS "${_gcand}/CMakeLists.txt")
                        get_filename_component(_gk_found "${_gcand}" ABSOLUTE)
                        break()
                    endif()
                endforeach()
                if(_gk_found)
                    add_subdirectory("${_gk_found}" "${CMAKE_CURRENT_BINARY_DIR}/_deps/${_gname}" EXCLUDE_FROM_ALL)
                else()
                    FetchContent_Declare(${_gname} GIT_REPOSITORY "${_gurl}" GIT_TAG "${_gtag}")
                    FetchContent_MakeAvailable(${_gname})
                endif()
            endif()
        endforeach()
    endif()
    if(NUMKIT_NK_UI_WITH_AOT AND NOT EMSCRIPTEN AND NOT TARGET numkit_nk_codegen)
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../nk_codegen/CMakeLists.txt")
            set(_NK_UI_SUB_TESTS ${NUMKIT_BUILD_TESTS})
            set(NUMKIT_BUILD_TESTS OFF)
            add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../nk_codegen" _deps/numkit_nk_codegen EXCLUDE_FROM_ALL)
            set(NUMKIT_BUILD_TESTS ${_NK_UI_SUB_TESTS})
        endif()
    endif()
endif()
if(NOT NUMKIT_NK_UI_DEFER_OPTIONAL_TARGETS)
    numkit_nk_ui_enable_optional_targets()
endif()

# ── 5. Unit Tests (core always, guikit/aot when enabled) ──────────────────
function(numkit_nk_ui_enable_tests)
    if(NOT NUMKIT_BUILD_TESTS OR EMSCRIPTEN)
        return()
    endif()
    enable_testing()
    if(NOT TARGET GTest::gtest_main)
        FetchContent_Declare(googletest GIT_REPOSITORY https://github.com/google/googletest.git GIT_TAG v1.14.0)
        set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
        set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
        FetchContent_MakeAvailable(googletest)
    endif()
    if(NOT TARGET numkit_nk_ui_core_test)
        add_executable(numkit_nk_ui_core_test "${_NUMKIT_NK_UI_ROOT}/tests/nk_ui_core_test.cpp")
        target_link_libraries(numkit_nk_ui_core_test PRIVATE numkit_nk_ui_core GTest::gtest_main)
        if(MSVC)
            target_link_options(numkit_nk_ui_core_test PRIVATE /STACK:8388608)
        endif()
        add_test(NAME numkit_nk_ui_core_test COMMAND numkit_nk_ui_core_test)
    endif()
    if(TARGET numkit_nk_ui AND NOT TARGET numkit_nk_ui_test)
        add_executable(numkit_nk_ui_test "${_NUMKIT_NK_UI_ROOT}/tests/nk_ui_test.cpp")
        target_link_libraries(numkit_nk_ui_test PRIVATE numkit_nk_ui GTest::gtest_main)
        if(MSVC)
            target_link_options(numkit_nk_ui_test PRIVATE /STACK:8388608)
        endif()
        add_test(NAME numkit_nk_ui_test COMMAND numkit_nk_ui_test)
    endif()
    if(TARGET numkit_nk_ui_aot AND NOT TARGET numkit_nk_ui_aot_test)
        add_executable(numkit_nk_ui_aot_test "${_NUMKIT_NK_UI_ROOT}/tests/nk_ui_aot_test.cpp")
        target_link_libraries(numkit_nk_ui_aot_test PRIVATE numkit_nk_ui_aot GTest::gtest_main)
        if(MSVC)
            target_link_options(numkit_nk_ui_aot_test PRIVATE /STACK:8388608)
        endif()
        add_test(NAME numkit_nk_ui_aot_test COMMAND numkit_nk_ui_aot_test)
    endif()
endfunction()

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    numkit_nk_ui_enable_tests()
endif()

include(GNUInstallDirs)
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/aot/numkit"
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
    COMPONENT sdk
)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(_nk_ui_install_tgts numkit_nk_ui_core)
    if(TARGET numkit_nk_ui)
        list(APPEND _nk_ui_install_tgts numkit_nk_ui)
    endif()
    if(TARGET numkit_nk_ui_aot)
        list(APPEND _nk_ui_install_tgts numkit_nk_ui_aot)
    endif()
    install(TARGETS ${_nk_ui_install_tgts}
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
    )
    install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/include/"
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
    )
endif()
