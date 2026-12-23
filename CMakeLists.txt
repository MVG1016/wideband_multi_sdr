cmake_minimum_required(VERSION 3.21)
project(bladerf_usrp_hackrf CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(WIN32)
    set(BLADERF_DIR "C:/Program Files/bladeRF" CACHE PATH "bladeRF install dir")
    file(GLOB QT_DIRS "C:/Qt/6.*/msvc*_64")
    list(APPEND CMAKE_PREFIX_PATH ${QT_DIRS})
elseif(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
find_package(Qt6 REQUIRED COMPONENTS Widgets)
find_package(Threads REQUIRED)

add_executable(bladerf_usrp_hackrf WIN32
    src/main.cpp
    src/MainWindow.cpp
    src/SdrDevice.cpp
    src/BladeRfDevice.cpp
    src/Scanner.cpp
    src/Spectrum.cpp
    src/Recorder.cpp
    src/FmRadio.cpp
    src/Transmitter.cpp)
target_link_libraries(bladerf_usrp_hackrf PRIVATE Qt6::Widgets Threads::Threads)
set_target_properties(bladerf_usrp_hackrf PROPERTIES OUTPUT_NAME sdr_wideband)

if(WIN32)
    target_compile_definitions(bladerf_usrp_hackrf PRIVATE UNICODE _UNICODE NOMINMAX _CRT_SECURE_NO_WARNINGS)
    target_compile_options(bladerf_usrp_hackrf PRIVATE /utf-8 /W3)
    target_include_directories(bladerf_usrp_hackrf PRIVATE "${BLADERF_DIR}/include")
    target_link_libraries(bladerf_usrp_hackrf PRIVATE "${BLADERF_DIR}/x64/bladeRF.lib" winmm)
    file(GLOB BLADERF_DLLS "${BLADERF_DIR}/x64/*.dll")
    add_custom_command(TARGET bladerf_usrp_hackrf POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${BLADERF_DLLS} $<TARGET_FILE_DIR:bladerf_usrp_hackrf>
        COMMAND Qt6::windeployqt $<TARGET_FILE:bladerf_usrp_hackrf>)
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(BLADERF REQUIRED IMPORTED_TARGET libbladeRF)
    target_link_libraries(bladerf_usrp_hackrf PRIVATE PkgConfig::BLADERF)
endif()

# Поддержка USRP (UHD). Без неё: -DWITH_USRP=OFF
option(WITH_USRP "USRP B2xx support" ON)
if(WITH_USRP)
    target_sources(bladerf_usrp_hackrf PRIVATE src/UsrpDevice.cpp)
    target_compile_definitions(bladerf_usrp_hackrf PRIVATE WITH_USRP)
    if(WIN32)
        set(UHD_ROOT "C:/Program Files/UHD" CACHE PATH "UHD install dir")
        # заголовки UHD используют Boost; достаточно распакованного архива, собирать его не нужно
        file(GLOB BOOST_DIRS "C:/local/boost_*" "C:/boost_*" "C:/boost/boost_*")
        find_path(BOOST_INCLUDE_DIR boost/version.hpp HINTS ENV BOOST_ROOT PATHS ${BOOST_DIRS})
        if(NOT BOOST_INCLUDE_DIR)
            message(FATAL_ERROR "Boost not found. Unpack it to C:/local or set "
                "-DBOOST_INCLUDE_DIR=path (the folder that contains boost/version.hpp). "
                "To build without USRP: -DWITH_USRP=OFF")
        endif()
        target_compile_definitions(bladerf_usrp_hackrf PRIVATE BOOST_ALL_NO_LIB)
        target_include_directories(bladerf_usrp_hackrf PRIVATE "${UHD_ROOT}/include" "${BOOST_INCLUDE_DIR}")
        target_link_libraries(bladerf_usrp_hackrf PRIVATE "${UHD_ROOT}/lib/uhd.lib")
        add_custom_command(TARGET bladerf_usrp_hackrf POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${UHD_ROOT}/bin/uhd.dll" $<TARGET_FILE_DIR:bladerf_usrp_hackrf>)
    else()
        find_package(UHD REQUIRED)
        target_include_directories(bladerf_usrp_hackrf PRIVATE ${UHD_INCLUDE_DIRS})
        target_link_libraries(bladerf_usrp_hackrf PRIVATE ${UHD_LIBRARIES})
    endif()
endif()

# значок: файлы лежат в корне проекта
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/icon.png")
    qt_add_resources(bladerf_usrp_hackrf icons PREFIX "/" FILES icon.png)
endif()
if(WIN32 AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/app.rc")
    target_sources(bladerf_usrp_hackrf PRIVATE app.rc)
endif()

# Поддержка HackRF One (libhackrf). Без неё: -DWITH_HACKRF=OFF
option(WITH_HACKRF "HackRF One support" ON)
if(WITH_HACKRF)
    target_sources(bladerf_usrp_hackrf PRIVATE src/HackRfDevice.cpp)
    target_compile_definitions(bladerf_usrp_hackrf PRIVATE WITH_HACKRF)
    if(WIN32)
        set(HACKRF_ROOT "C:/Program Files/PothosSDR" CACHE PATH "Folder with libhackrf")
        find_path(HACKRF_INCLUDE_DIR hackrf.h HINTS "${HACKRF_ROOT}"
                  PATH_SUFFIXES include/libhackrf include/hackrf include)
        find_library(HACKRF_LIBRARY hackrf HINTS "${HACKRF_ROOT}" PATH_SUFFIXES lib lib/x64)
        if(NOT HACKRF_INCLUDE_DIR OR NOT HACKRF_LIBRARY)
            message(FATAL_ERROR "libhackrf not found. Install PothosSDR or set -DHACKRF_ROOT=folder. "
                "To build without HackRF: -DWITH_HACKRF=OFF")
        endif()
        target_include_directories(bladerf_usrp_hackrf PRIVATE "${HACKRF_INCLUDE_DIR}")
        target_link_libraries(bladerf_usrp_hackrf PRIVATE "${HACKRF_LIBRARY}")
        # только DLL самой библиотеки и pthread; чужая libusb не должна заменить ту, что уже рядом
        file(GLOB HACKRF_DLLS "${HACKRF_ROOT}/bin/hackrf.dll" "${HACKRF_ROOT}/bin/pthread*.dll")
        if(HACKRF_DLLS)
            add_custom_command(TARGET bladerf_usrp_hackrf POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different ${HACKRF_DLLS} $<TARGET_FILE_DIR:bladerf_usrp_hackrf>)
        endif()
    else()
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(HACKRF REQUIRED IMPORTED_TARGET libhackrf)
        target_link_libraries(bladerf_usrp_hackrf PRIVATE PkgConfig::HACKRF)
    endif()
endif()
