# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      CMakeLists.txt
#       Purpose :   The runtime : an application, with the library, on the PC using SDL 3.
#       Date :      11th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       The runtime replaces the library's low level parts (the hardware : common, display,
#       usb, sound output, storage and net) with its own, in source/, and uses the rest of the
#       library as it is. To add a part that is the same on both, add its include directory
#       and its sources below.
#
cmake_minimum_required(VERSION 3.13)
project(runtime)

if (NOT CMAKE_BUILD_TYPE)                                                           # Optimised, unless asked otherwise
    set(CMAKE_BUILD_TYPE Release)                                                   # (-DCMAKE_BUILD_TYPE=Debug).
endif()

add_compile_definitions(RUNTIME)
add_compile_definitions(DEBUG)
#
#       The CPU debugger (F10) is always there, as on the board : the NABU has no
#       function keys, so F10 is free. -debug starts it stopped.
#
add_compile_definitions(CPU_DEBUGGER)
#
#       BACKSLASH=1 makes file names use \ instead of / (Windows). The makefiles pass it;
#       if not given, it is set from the platform.
#
if (NOT DEFINED BACKSLASH)
    if (WIN32)
        set(BACKSLASH 1)
    else()
        set(BACKSLASH 0)
    endif()
endif()
add_compile_definitions(BACKSLASH=${BACKSLASH})

add_compile_options(-Wall -Wno-unused-variable -Wno-unused-function -Werror -Wno-char-subscripts)
#
#       Include directories : the runtime's, and each part's.
#
include_directories(include)
set(LIBDIR ${ROOTDIR}/library)
include_directories(${LIBDIR}/include)
foreach(part common display usb keyboard hid sound storage net z80 tms9918 ay8910 hcca adaptor control nabu)
    include_directories(${LIBDIR}/${part}/include)
endforeach()

find_package(SDL3 REQUIRED CONFIG COMPONENTS SDL3)
find_package(CURL REQUIRED)                                                         # HTTP(S) : the adaptor's cloud
#
#       The runtime, the application, and the parts of the library that are the same on both.
#
file(GLOB_RECURSE RUNTIME_SOURCES "source/*.c")
file(GLOB APP_TOP_SOURCES "${APPDIR}/*.[csS]")
file(GLOB_RECURSE APP_SOURCES "${APPDIR}/app/*.[csS]")
include_directories(${APPDIR}/include)
#
#       --help : the runtime's options, then the application's, from help.txt in its directory
#       (if it has one), made into apphelp.h. Changing help.txt runs CMake again.
#
get_filename_component(APP_NAME ${APPDIR} NAME)
set(APP_HELP "")
if (EXISTS ${APPDIR}/help.txt)
    file(READ ${APPDIR}/help.txt APP_HELP)
    string(REPLACE "\\" "\\\\" APP_HELP "${APP_HELP}")
    string(REPLACE "\"" "\\\"" APP_HELP "${APP_HELP}")
    string(REPLACE "\n" "\\n\"\n    \"" APP_HELP "${APP_HELP}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${APPDIR}/help.txt)
endif()
file(WRITE ${CMAKE_BINARY_DIR}/apphelp.h.new "static const char APP_NAME[] = \"${APP_NAME}\";\nstatic const char APP_HELP[] =\n    \"${APP_HELP}\";\n")
configure_file(${CMAKE_BINARY_DIR}/apphelp.h.new ${CMAKE_BINARY_DIR}/generated/apphelp.h COPYONLY)
include_directories(${CMAKE_BINARY_DIR}/generated)
include_directories(${LIBDIR}/z80/debugger)

file(GLOB_RECURSE SHARED_LIB
    "${LIBDIR}/keyboard/src/*.c"
    "${LIBDIR}/hid/src/*.c"
    "${LIBDIR}/z80/src/*.c"
    "${LIBDIR}/tms9918/src/*.c"
    "${LIBDIR}/ay8910/src/*.c"
    "${LIBDIR}/hcca/src/*.c"
    "${LIBDIR}/adaptor/src/*.c"
    "${LIBDIR}/control/src/*.c"
    "${LIBDIR}/nabu/src/*.c")
file(GLOB debugger_sources "${LIBDIR}/z80/debugger/*.c")
list(APPEND SHARED_LIB ${debugger_sources})
list(APPEND SHARED_LIB
    ${LIBDIR}/display/src/draw.c
    ${LIBDIR}/sound/src/beep.c
    ${LIBDIR}/sound/src/sample.c
    ${LIBDIR}/storage/src/fileio/changedir.c)

#
#       The library parts are a static library, as they are on the board : an application
#       gets only the parts it uses .
#
add_library(shared STATIC ${SHARED_LIB})
target_link_libraries(shared PRIVATE SDL3::SDL3)
add_executable(runtime ${APP_TOP_SOURCES} ${APP_SOURCES} ${RUNTIME_SOURCES})
target_link_libraries(runtime PRIVATE shared SDL3::SDL3 CURL::libcurl m)
if (WIN32)
    target_link_libraries(runtime PRIVATE ws2_32)                                   # Sockets (the network)
endif()
