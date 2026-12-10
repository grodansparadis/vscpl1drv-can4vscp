cmake_minimum_required(VERSION 3.20)

# Calendar versioning: YY.MM.patch — patch is the number of commits in the current month
string(TIMESTAMP VERSION_YEAR "%y" UTC)
string(TIMESTAMP VERSION_MONTH "%m" UTC)
string(TIMESTAMP VERSION_MONTH_START "%Y-%m-01T00:00:00Z" UTC)

find_package(Git QUIET)
if(GIT_FOUND AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git")
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" rev-list --count --since=${VERSION_MONTH_START} HEAD
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        OUTPUT_VARIABLE VERSION_PATCH
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
endif()
if(NOT VERSION_PATCH)
    set(VERSION_PATCH 0)
endif()

project(vscpl1drv-can4vscp VERSION ${VERSION_YEAR}.${VERSION_MONTH}.${VERSION_PATCH} LANGUAGES C CXX)

# Third-party sources (formerly git submodules)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/dependencies.cmake)
message(STATUS "Driver version: ${PROJECT_VERSION}")

include(GNUInstallDirs)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(DRIVER_TARGET vscpl1drv-can4vscp)
set(DRIVER_SOVERSION 1)

set(VSCP_DIR ${THIRD_PARTY_VSCP_DIR})
set(VSCP_COMMON_DIR ${VSCP_DIR}/src/common)
set(VSCP_VSCP_COMMON_DIR ${VSCP_DIR}/src/vscp/common)

# src/common/com-win32.h and com_win32.h forward to VSCP's com-win32.h
add_compile_definitions("VSCP_COM_WIN32_HEADER=\"${VSCP_COMMON_DIR}/com-win32.h\"")
set(VSCP_SPDLOG_DIR ${THIRD_PARTY_SPDLOG_DIR})
set(DRIVER_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src)

if(EXISTS ${VSCP_SPDLOG_DIR}/include)
    add_library(vscp_spdlog_header_only INTERFACE)
    target_include_directories(vscp_spdlog_header_only SYSTEM INTERFACE
        ${VSCP_SPDLOG_DIR}/include
    )
    set(SPDLOG_TARGET vscp_spdlog_header_only)
else()
    message(FATAL_ERROR "Vendored spdlog headers were not found at ${VSCP_SPDLOG_DIR}/include")
endif()

set(DRIVER_SOURCES
    src/common/can4vscpobj.cpp
    ${VSCP_VSCP_COMMON_DIR}/vscp-can4vscp-serial.cpp
    src/common/can4vscp-log.cpp
    src/common/can4vscp-serial-speed.cpp
    ${VSCP_COMMON_DIR}/crc8.c
    ${VSCP_COMMON_DIR}/dllist.c
)

if(WIN32)
    list(APPEND DRIVER_SOURCES
        src/windows/can4vscpdrv.cpp
        src/windows/can4vscpdrv.def # exports the CANAL functions
        src/common/dlldrvobj.cpp
        ${VSCP_COMMON_DIR}/com-win32.cpp
    )
else()
    list(APPEND DRIVER_SOURCES
        src/linux/vscpl1drv-can4vscp.cpp
        ${VSCP_COMMON_DIR}/com-linux.cpp
    )
endif()

add_library(${DRIVER_TARGET} SHARED ${DRIVER_SOURCES})

if(WIN32)
    target_compile_definitions(${DRIVER_TARGET} PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
endif()

target_include_directories(${DRIVER_TARGET}
    PRIVATE
        ${DRIVER_SOURCE_DIR}/common
        ${DRIVER_SOURCE_DIR}/linux
        ${DRIVER_SOURCE_DIR}/windows
        ${VSCP_COMMON_DIR}
        ${VSCP_VSCP_COMMON_DIR}
)

if(APPLE)
    target_include_directories(${DRIVER_TARGET} PRIVATE ${DRIVER_SOURCE_DIR}/compat)
    # VSCP com.cpp uses Linux-specific ioctl request constants that are not
    # available on macOS. Define them to harmless placeholders for Darwin.
    target_compile_definitions(${DRIVER_TARGET} PRIVATE TCFLSH=0 TIOCSERGETLSR=0)
    if(CMAKE_C_COMPILER_ID MATCHES "Clang")
        set_source_files_properties(${VSCP_COMMON_DIR}/dllist.c PROPERTIES COMPILE_OPTIONS "-Wno-parentheses-equality")
    endif()
endif()

target_compile_definitions(${DRIVER_TARGET} PRIVATE _REENTRANT)

if(WIN32)
    target_compile_definitions(${DRIVER_TARGET} PRIVATE WIN32 _WINDOWS UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS CAN4VSCPDRV_EXPORTS)
    if(MSVC)
        target_compile_options(${DRIVER_TARGET} PRIVATE /utf-8)
    endif()
    target_link_libraries(${DRIVER_TARGET} PRIVATE ${SPDLOG_TARGET} odbc32 odbccp32 ws2_32)
else()
    target_link_libraries(${DRIVER_TARGET} PRIVATE ${SPDLOG_TARGET} m pthread dl)
endif()

set_target_properties(${DRIVER_TARGET} PROPERTIES
    OUTPUT_NAME ${DRIVER_TARGET}
    PREFIX ""
#    VERSION ${PROJECT_VERSION}
#    SOVERSION ${DRIVER_SOVERSION}
)

if(WIN32)
    install(TARGETS ${DRIVER_TARGET}
        RUNTIME DESTINATION drivers/level1
        LIBRARY DESTINATION drivers/level1
    )
else()
    install(TARGETS ${DRIVER_TARGET}
        LIBRARY DESTINATION var/lib/vscp/drivers/level1
    )

    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/man/vscpl1drv-can4vscp.1)
        install(FILES man/vscpl1drv-can4vscp.1 DESTINATION ${CMAKE_INSTALL_MANDIR}/man1)
    endif()
endif()

# Test application for the CCan4VSCPObj class (POSIX only, uses a pty
# to emulate a CAN4VSCP adapter)
option(BUILD_DRIVER_TESTS "Build the CCan4VSCPObj test application" ON)
if(UNIX AND BUILD_DRIVER_TESTS)
    enable_testing()

    add_executable(test-can4vscpobj
        tests/test-can4vscpobj.cpp
        src/common/can4vscpobj.cpp
        ${VSCP_VSCP_COMMON_DIR}/vscp-can4vscp-serial.cpp
        src/common/can4vscp-log.cpp
        src/common/can4vscp-serial-speed.cpp
        ${VSCP_COMMON_DIR}/crc8.c
        ${VSCP_COMMON_DIR}/dllist.c
        ${VSCP_COMMON_DIR}/com-linux.cpp
    )

    target_include_directories(test-can4vscpobj
        PRIVATE
            ${DRIVER_SOURCE_DIR}/common
            ${DRIVER_SOURCE_DIR}/linux
            ${VSCP_COMMON_DIR}
            ${VSCP_VSCP_COMMON_DIR}
    )

    target_compile_definitions(test-can4vscpobj PRIVATE _REENTRANT DEBUG_CAN4VSCP_RECEIVE)

    if(APPLE)
        target_include_directories(test-can4vscpobj PRIVATE ${DRIVER_SOURCE_DIR}/compat)
        target_compile_definitions(test-can4vscpobj PRIVATE TCFLSH=0 TIOCSERGETLSR=0)
        if(CMAKE_C_COMPILER_ID MATCHES "Clang")
            set_source_files_properties(${VSCP_COMMON_DIR}/dllist.c PROPERTIES COMPILE_OPTIONS "-Wno-parentheses-equality")
        endif()
    endif()

    target_link_libraries(test-can4vscpobj PRIVATE ${SPDLOG_TARGET} m pthread dl)

    add_test(NAME can4vscpobj COMMAND test-can4vscpobj)

    # The Python helper tool, tested against an emulated adapter on a pty
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        add_test(NAME can4vscp-tool
                 COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test-can4vscp-tool.py)

        # driverinfo.h must match the XML files it is generated from
        add_test(NAME driverinfo
                 COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/gen-driverinfo.py --check)
    endif()
endif()

set(CPACK_PACKAGE_NAME "vscpl1drv-can4vscp")
set(CPACK_PACKAGE_VENDOR "Grodans Paradis AB")
set(CPACK_PACKAGE_CONTACT "Ake Hedman <akhe@grodansparadis.com>")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "VSCP Level I CAN4VSCP Serial Driver")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_RESOURCE_FILE_LICENSE ${VSCP_DIR}/LICENSE)
set(CPACK_RESOURCE_FILE_README ${CMAKE_CURRENT_SOURCE_DIR}/README.md)
set(CPACK_PACKAGE_CHECKSUM "SHA256")

# Use "x64" instead of amd64/x86_64/AMD64 in package file names
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
    set(PACKAGE_ARCH "x64")
else()
    set(PACKAGE_ARCH "${CMAKE_SYSTEM_PROCESSOR}")
endif()

# All packages use the same naming format: name-version-System-arch.ext
set(CPACK_PACKAGE_FILE_NAME "${CPACK_PACKAGE_NAME}-${PROJECT_VERSION}-${CMAKE_SYSTEM_NAME}-${PACKAGE_ARCH}")

if(UNIX AND NOT APPLE)
    set(CPACK_GENERATOR "DEB;RPM;TGZ")
    set(CPACK_PACKAGING_INSTALL_PREFIX "/")
    set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Ake Hedman")
    set(CPACK_DEBIAN_FILE_NAME "${CPACK_PACKAGE_FILE_NAME}.deb")
    set(CPACK_DEBIAN_PACKAGE_SECTION "libs")
    set(CPACK_DEBIAN_PACKAGE_DEPENDS "libc6")
    set(CPACK_RPM_PACKAGE_LICENSE "MIT")
    set(CPACK_RPM_FILE_NAME "${CPACK_PACKAGE_FILE_NAME}.rpm")
elseif(WIN32)
    set(CPACK_GENERATOR "NSIS;ZIP")
    set(CPACK_NSIS_DISPLAY_NAME "VSCP L1 Driver CAN4VSCP")
    set(CPACK_NSIS_PACKAGE_NAME "vscpl1drv-can4vscp")
    set(CPACK_NSIS_CONTACT "akhe@grodansparadis.com")
elseif(APPLE)
    set(CPACK_GENERATOR "TGZ")
endif()


include(CPack)
