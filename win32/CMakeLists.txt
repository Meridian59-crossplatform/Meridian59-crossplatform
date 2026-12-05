# Build tools run on the build machine: one architecture, its own, when the rest
# builds universal.
function(m59_host_tool target)
  if (APPLE AND CMAKE_OSX_ARCHITECTURES)
    set_target_properties(${target} PROPERTIES OSX_ARCHITECTURES "${CMAKE_HOST_SYSTEM_PROCESSOR}")
  endif()
  # Found where they were built, with the libraries they were linked against.
  set_target_properties(${target} PROPERTIES BUILD_WITH_INSTALL_RPATH OFF)
endfunction()

# libm59win32: the Win32 subset the client and its modules use, shared by all of
# them (one handle table, one message queue).  domain/ is Windows' behaviour,
# independent of the system; wine/ is what comes from Wine; infra/gtk (Linux) and
# infra/appkit (macOS) are the adapters that put it on a desktop, through the
# port in domain/host/, and infra/headless the host that needs none (the tests');
# main.cpp joins them.

file(GLOB domain_sources CONFIGURE_DEPENDS main.cpp domain/*.cpp domain/*/*.cpp wine/derived/*.cpp wine/runtime/*.cpp)
if (APPLE)
  file(GLOB adapter_sources CONFIGURE_DEPENDS infra/appkit/*.mm infra/appkit/*.cpp)
else()
  file(GLOB adapter_sources CONFIGURE_DEPENDS infra/gtk/*.cpp)
endif()
file(GLOB headless_sources CONFIGURE_DEPENDS infra/headless/*.cpp)

# The parts are compiled apart and linked into the one library, so the build
# holds the layering: only the adapter gets the toolkit's include paths and
# flags, and neither the domain nor the headless host can include its headers
# (tools/cmd/ci check-layers checks the rest).
add_library(m59win32_domain OBJECT ${domain_sources})
add_library(m59win32_adapter OBJECT ${adapter_sources})
add_library(m59win32_headless OBJECT ${headless_sources})
add_library(m59win32 SHARED $<TARGET_OBJECTS:m59win32_domain> $<TARGET_OBJECTS:m59win32_adapter>
            $<TARGET_OBJECTS:m59win32_headless>)
set_target_properties(m59win32 PROPERTIES LIBRARY_OUTPUT_DIRECTORY "${M59_RUN_DIR}")
set_target_properties(m59win32 m59win32_domain m59win32_adapter m59win32_headless PROPERTIES
                      CXX_VISIBILITY_PRESET hidden)
# What a user of the layer compiles with, and the layer's own halves too.
add_library(m59win32_api INTERFACE)
target_link_libraries(m59win32 PUBLIC m59win32_api)
target_link_libraries(m59win32_domain PRIVATE m59win32_api)
target_link_libraries(m59win32_adapter PRIVATE m59win32_api)
target_link_libraries(m59win32_headless PRIVATE m59win32_api)
# The application's id (Linux: the Wayland app id and desktop entry's name), for
# a package; without it, io.github.Meridian59_crossplatform.<program>.
set(M59_APP_ID "" CACHE STRING "Application id")
if (M59_APP_ID)
  target_compile_definitions(m59win32_adapter PRIVATE W32_APP_ID="${M59_APP_ID}")
endif()

# Wine 10.0's source release, downloaded at configure time (pinned by hash): its
# sources and headers are built as they are; what adapts them is ours, in
# wine/port/.  Offline, -DFETCHCONTENT_SOURCE_DIR_WINE=<unpacked wine-10.0> uses
# a local copy.  SOURCE_SUBDIR names no directory: Wine has no CMake build.
include(FetchContent)
FetchContent_Declare(wine
  URL https://dl.winehq.org/wine/source/10.0/wine-10.0.tar.xz
  URL_HASH SHA256=c5e0b3f5f7efafb30e9cd4d9c624b85c583171d33549d933cd3402f341ac3601
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  SOURCE_SUBDIR m59-no-cmake)
FetchContent_MakeAvailable(wine)
set(WINE "${wine_SOURCE_DIR}")

# widl, from Wine's tools: the headers Wine generates from its IDL files (objidl.h,
# oaidl.h ...), which its tree doesn't hold.  Bison 3 and flex build it; macOS's
# bison is 2.3, Homebrew's is used.
find_program(M59_BISON bison PATHS /opt/homebrew/opt/bison/bin /usr/local/opt/bison/bin NO_DEFAULT_PATH)
if (M59_BISON)
  set(BISON_EXECUTABLE "${M59_BISON}" CACHE FILEPATH "bison" FORCE)
endif()
find_package(BISON 3.0 REQUIRED)
find_package(FLEX REQUIRED)
set(widl_gen "${CMAKE_CURRENT_BINARY_DIR}/widl")
file(MAKE_DIRECTORY "${widl_gen}")
file(WRITE "${widl_gen}/config.h"
  "#ifndef __WINE_CONFIG_H\n#define __WINE_CONFIG_H\n#define PACKAGE_VERSION \"10.0\"\n#define HAVE_SIGPROCMASK 1\n#endif\n")
BISON_TARGET(widl_parser "${WINE}/tools/widl/parser.y" "${widl_gen}/parser.tab.c" DEFINES_FILE "${widl_gen}/parser.tab.h")
FLEX_TARGET(widl_lexer "${WINE}/tools/widl/parser.l" "${widl_gen}/parser.yy.c")
BISON_TARGET(wpp_parser "${WINE}/tools/wrc/ppy.y" "${widl_gen}/ppy.tab.c" DEFINES_FILE "${widl_gen}/ppy.tab.h")
FLEX_TARGET(wpp_lexer "${WINE}/tools/wrc/ppl.l" "${widl_gen}/ppl.yy.c")
file(GLOB widl_sources "${WINE}/tools/widl/*.c")
add_executable(m59_widl ${widl_sources} "${WINE}/tools/wrc/wpp.c" ${BISON_widl_parser_OUTPUTS} ${FLEX_widl_lexer_OUTPUTS}
  ${BISON_wpp_parser_OUTPUTS} ${FLEX_wpp_lexer_OUTPUTS})
target_include_directories(m59_widl PRIVATE "${widl_gen}" "${WINE}/tools/widl" "${WINE}/tools/wrc" "${WINE}/tools"
  "${WINE}/include")
target_compile_definitions(m59_widl PRIVATE INCLUDEDIR="/nonexistent" BINDIR="/nonexistent" LIBDIR="/nonexistent")
target_compile_options(m59_widl PRIVATE -w "SHELL:-include ${widl_gen}/config.h")
m59_host_tool(m59_widl)

# wrc, Wine's resource compiler, compiles the .rc files (M59Resources.cmake)
# against Wine's headers; it shares widl's preprocessor.
file(MAKE_DIRECTORY "${widl_gen}/wrc")
BISON_TARGET(wrc_parser "${WINE}/tools/wrc/parser.y" "${widl_gen}/wrc/parser.tab.c"
  DEFINES_FILE "${widl_gen}/wrc/parser.tab.h")
FLEX_TARGET(wrc_lexer "${WINE}/tools/wrc/parser.l" "${widl_gen}/wrc/parser.yy.c")
add_executable(m59_wrc "${WINE}/tools/wrc/genres.c" "${WINE}/tools/wrc/newstruc.c" "${WINE}/tools/wrc/po.c"
  "${WINE}/tools/wrc/utils.c" "${WINE}/tools/wrc/wpp.c" "${WINE}/tools/wrc/wrc.c" ${BISON_wrc_parser_OUTPUTS}
  ${FLEX_wrc_lexer_OUTPUTS} ${BISON_wpp_parser_OUTPUTS} ${FLEX_wpp_lexer_OUTPUTS})
target_include_directories(m59_wrc PRIVATE "${widl_gen}/wrc" "${widl_gen}" "${WINE}/tools/wrc" "${WINE}/tools"
  "${WINE}/include")
target_compile_definitions(m59_wrc PRIVATE __WINESRC__ INCLUDEDIR="/nonexistent" BINDIR="/nonexistent"
  DATADIR="/nonexistent")
target_compile_options(m59_wrc PRIVATE -w "SHELL:-include ${widl_gen}/config.h")
m59_host_tool(m59_wrc)
set(M59_WINE "${WINE}" CACHE INTERNAL "Wine's source, for wrc: its headers and NLS tables")

# sfnt2fon, Wine's raster font builder, makes the .fon files from the bitmap
# strikes in Wine's fonts/*.ttf (FreeType reads them).
find_package(Freetype REQUIRED)
add_executable(m59_sfnt2fon "${WINE}/tools/sfnt2fon/sfnt2fon.c")
target_include_directories(m59_sfnt2fon PRIVATE "${widl_gen}" "${WINE}/tools" "${WINE}/include")
target_compile_definitions(m59_sfnt2fon PRIVATE HAVE_FREETYPE HAVE_FT2BUILD_H)
target_compile_options(m59_sfnt2fon PRIVATE -w "SHELL:-include ${widl_gen}/config.h")
target_link_libraries(m59_sfnt2fon PRIVATE Freetype::Freetype)
m59_host_tool(m59_sfnt2fon)

set(wine_generated "${CMAKE_CURRENT_BINARY_DIR}/wine-include")
file(MAKE_DIRECTORY "${wine_generated}")
set(wine_idl_headers commoncontrols msxml oaidl objidlbase objidl ocidl oleacc oleidl propidl servprov shtypes
  uiautomationclient uiautomationcore unknwn urlmon wtypes)
set(wine_generated_headers)
foreach(idl IN LISTS wine_idl_headers)
  add_custom_command(OUTPUT "${wine_generated}/${idl}.h"
    COMMAND m59_widl -I "${WINE}/include" -D__WINESRC__ -h -o "${wine_generated}/${idl}.h" "${WINE}/include/${idl}.idl"
    DEPENDS m59_widl "${WINE}/include/${idl}.idl" VERBATIM)
  list(APPEND wine_generated_headers "${wine_generated}/${idl}.h")
endforeach()
add_custom_target(m59_wine_headers DEPENDS ${wine_generated_headers})
add_dependencies(m59win32_domain m59_wine_headers)
add_dependencies(m59win32_adapter m59_wine_headers)
add_dependencies(m59win32_headless m59_wine_headers)

# Windows headers (Wine's), and the MSVC C runtime headers glibc and libc lack.
# Wine marks imported API hidden, for PE DLLs; here it lives in this shared
# library, so it is default visibility, which also exports the definitions.
target_compile_definitions(m59win32_api INTERFACE "DECLSPEC_IMPORT=__attribute__((visibility(\"default\")))")
# native/ wraps a few of them; it comes first.
target_include_directories(m59win32_api INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include/native"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/crt" "${CMAKE_CURRENT_SOURCE_DIR}/wine/port/include" "${wine_generated}"
  "${WINE}/include")
# The layer's own headers, from win32/ ("domain/user32/window.h").
target_include_directories(m59win32_domain PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(m59win32_adapter PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(m59win32_headless PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
# For the Windows sources: MSVC's C runtime extras (strcpy_s, _stricmp ...), which
# MSVC declares in its own standard headers, and their file calls redirected
# through the layer.  Not for the layer itself, which makes the real calls.
target_compile_options(m59win32 INTERFACE "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/include/crt/msvcrt.h")
if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  # Wine's rpcasync.h names a member HWND.
  target_compile_options(m59win32_api INTERFACE $<$<COMPILE_LANGUAGE:CXX>:-Wno-changes-meaning>)
endif()

# Wine's comctl32 (dlls/comctl32): Windows DLL code in C, built with 16-bit
# wchar_t as on Windows; their wide C runtime calls go to the layer's 16-bit
# versions (wine/port/wine_prelude.h).  No wcslen builtin: optimized, clang turns
# their 16-bit length loops into calls to the C library's, whose wchar_t is 32-bit.
set(comctl32_files animate button combo commctrl dpa dsa edit header imagelist listbox listview progress propsheet
  smoothscroll static string tab tooltips trackbar updown)
list(TRANSFORM comctl32_files PREPEND "${WINE}/dlls/comctl32/")
list(TRANSFORM comctl32_files APPEND ".c")
set(wine_sources ${comctl32_files} wine/port/m59_guids.c wine/port/m59_stubs.c)
target_sources(m59win32_domain PRIVATE ${wine_sources})
set_source_files_properties(${wine_sources} PROPERTIES
  COMPILE_OPTIONS "-fshort-wchar;-fno-builtin-wcslen;-include;${CMAKE_CURRENT_SOURCE_DIR}/wine/port/wine_prelude.h;-Wno-unused-parameter"
  COMPILE_DEFINITIONS "WINE_UNICODE_NATIVE;__WINESRC__;_COMCTL32_"
  INCLUDE_DIRECTORIES "${WINE}/dlls/comctl32")
# Each DLL's DllMain under its own name, called at startup.
set_source_files_properties("${WINE}/dlls/comctl32/commctrl.c" PROPERTIES COMPILE_DEFINITIONS
  "WINE_UNICODE_NATIVE;__WINESRC__;_COMCTL32_;DllMain=COMCTL32_DllMain")
# comctl32's resources (property sheet templates, bitmaps, cursors, icons),
# under its module handle.
m59_add_resources(m59win32 "${WINE}/dlls/comctl32/comctl32.rc"
  INCLUDES "${CMAKE_CURRENT_SOURCE_DIR}/wine/port/include" "${WINE}/include" MODULE "comctl32.dll")
# user32's system icons (IDI_HAND ...), Wine's, under its module handle.
set(user32_rc "${CMAKE_CURRENT_BINARY_DIR}/res-src/user32.rc")
file(RELATIVE_PATH ICONS "${CMAKE_CURRENT_BINARY_DIR}/res-src" "${WINE}/dlls/user32/resources")
configure_file(res/user32.rc.in "${user32_rc}" @ONLY)
m59_add_resources(m59win32 "${user32_rc}" MODULE "user32.dll")

# Wine's raster fonts (Windows' MS Sans Serif ...), in fonts/ next to the layer:
# file, source, and sfnt2fon's arguments, as Wine's fonts/*.sfd give them
# (#pragma makedep font).
set(raster_fonts
  "sserife.fon|ms_sans_serif|-d 129 13,1252,5 16,1252,7 20,1252,8"
  "vgasys.fon|system|-d 128 16,1252,7"
  "smalle.fon|small_fonts|-d 128 11,1252,5"
  "coure.fon|courier|-d 128 13,1252,8"
  "vgafix.fon|fixedsys|-d 128 15,1252,8")
set(raster_font_files)
foreach(entry IN LISTS raster_fonts)
  string(REPLACE "|" ";" entry "${entry}")
  list(GET entry 0 font)
  list(GET entry 1 ttf)
  list(GET entry 2 args)
  separate_arguments(args)
  add_custom_command(OUTPUT "${M59_RUN_DIR}/fonts/${font}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${M59_RUN_DIR}/fonts"
    COMMAND m59_sfnt2fon -q -o "${M59_RUN_DIR}/fonts/${font}" "${WINE}/fonts/${ttf}.ttf" ${args}
    DEPENDS m59_sfnt2fon "${WINE}/fonts/${ttf}.ttf" VERBATIM)
  list(APPEND raster_font_files "${M59_RUN_DIR}/fonts/${font}")
endforeach()
add_custom_target(m59_raster_fonts ALL DEPENDS ${raster_font_files})
add_dependencies(m59win32 m59_raster_fonts)

# WinINet's HTTP(S).
find_package(CURL REQUIRED)
target_link_libraries(m59win32_domain PRIVATE CURL::libcurl)
target_link_libraries(m59win32 PRIVATE CURL::libcurl)

# The toolkit: its headers and flags for the adapter alone, its libraries for
# the library the adapter is linked into.
if (APPLE)
  # Manual reference counting; OpenGL is deprecated on macOS but works.
  target_compile_options(m59win32_adapter PRIVATE
    $<$<COMPILE_LANGUAGE:OBJCXX>:-fno-objc-arc -Wno-deprecated-declarations>)
  target_link_libraries(m59win32 PRIVATE "-framework AppKit" "-framework Carbon" "-framework CoreText"
                        "-framework OpenGL")
  # The executable's WinMain and W32AppStart, which the layer's main calls (weak,
  # as on Linux).
  target_link_options(m59win32 PRIVATE "LINKER:-U,_WinMain" "LINKER:-U,_W32AppStart")
else()
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(GTK4 REQUIRED IMPORTED_TARGET gtk4 epoxy fontconfig harfbuzz)
  target_link_libraries(m59win32_adapter PRIVATE PkgConfig::GTK4)
  target_link_libraries(m59win32 PRIVATE PkgConfig::GTK4)
  target_link_libraries(m59win32 PUBLIC ${CMAKE_DL_LIBS})
endif()

# Small Win32 programs that exercise the layer without the game, each next to
# the code it covers: domain/<dll>/<name>_test.c is the test <dll>_<name>
# (domain/<dll>_test.c and domain/<dll>/<dll>_test.c just <dll>), and
# wine/tests/<name>_test.c, for Wine's comctl32, comctl32_<name>.  Built as
# test_<test>; testing/ has what they share.
option(M59_WIN32_TESTS "Build the Win32 layer's test programs" OFF)
if (M59_WIN32_TESTS)
  file(GLOB tests CONFIGURE_DEPENDS domain/*_test.c domain/*/*_test.c wine/tests/*_test.c)
  # What is about the toolkit itself runs on this system's adapter, on a real
  # display: the programs that put a window, a menu bar or Direct3D frames on
  # screen to be looked at, with nothing to check but that the adapter gets
  # them there.  The rest needs no desktop.
  set(native_tests user32_hello user32_menu d3d9_window)
  # The clipboard is the domain's, and its text the system's too: on both.
  set(both_hosts_tests user32_clipboard)
  foreach(test IN LISTS tests)
    get_filename_component(dir "${test}" DIRECTORY)
    get_filename_component(dll "${dir}" NAME)
    get_filename_component(base "${test}" NAME_WE)
    string(REGEX REPLACE "_test$" "" name "${base}")
    if (dll STREQUAL "tests")
      set(name "comctl32_${name}")
    elseif (NOT dll STREQUAL "domain" AND NOT dll STREQUAL name)
      set(name "${dll}_${name}")
    endif()
    set_source_files_properties("${test}" PROPERTIES LANGUAGE CXX)
    add_executable(test_${name} "${test}")
    target_link_libraries(test_${name} PRIVATE m59win32)
    target_include_directories(test_${name} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    set_target_properties(test_${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${M59_RUN_DIR}/tests")
    # ctest runs each from its directory; the interactive ones end after 2 s.
    # On the headless host (label headless), which needs no display; the
    # tests of native_tests on this system's adapter instead (label native),
    # and those of both_hosts_tests there too, as <test>_native.
    set(host headless)
    if (name IN_LIST native_tests)
      set(host native)
    endif()
    add_test(NAME ${name} COMMAND test_${name} WORKING_DIRECTORY "${M59_RUN_DIR}/tests")
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "M59_TEST_SECONDS=2;M59_HOST=${host}" TIMEOUT 300
                         LABELS ${host})
    if (name IN_LIST both_hosts_tests)
      add_test(NAME ${name}_native COMMAND test_${name} WORKING_DIRECTORY "${M59_RUN_DIR}/tests")
      # Alone: the system's clipboard is every program's.
      set_tests_properties(${name}_native PROPERTIES ENVIRONMENT "M59_TEST_SECONDS=2;M59_HOST=native" TIMEOUT 300
                           LABELS native RUN_SERIAL TRUE)
    endif()
    # <name>_test.rc beside it: the program's resources.
    if (EXISTS "${dir}/${base}.rc")
      m59_add_resources(test_${name} "${dir}/${base}.rc")
    endif()
  endforeach()
endif()
