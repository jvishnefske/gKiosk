cmake_minimum_required(VERSION 3.20)
project(browser)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
option(sanitize OFF)
include(FindPkgConfig)
find_package(Boost REQUIRED COMPONENTS context)
find_package(Threads REQUIRED)
pkg_check_modules(GTK REQUIRED IMPORTED_TARGET gtk+-3.0)
pkg_check_modules(WEBKIT REQUIRED IMPORTED_TARGET webkit2gtk-4.1)

# Gamepad mapping and path logic without GTK/WebKit, so it can be unit tested.
add_library(kiosk_logic STATIC kiosk_logic.cc)
target_compile_features(kiosk_logic PUBLIC cxx_std_20)
target_compile_options(kiosk_logic PRIVATE -Werror=all -Werror=extra -Werror=pedantic)

add_executable(gKiosk main.cc)
target_link_libraries(gKiosk PRIVATE kiosk_logic PkgConfig::GTK PkgConfig::WEBKIT)
target_compile_options(gKiosk PRIVATE -Werror=all -Werror=extra -Werror=pedantic -Og -g)

enable_testing()
add_executable(kiosk_logic_test kiosk_logic_test.cc)
target_link_libraries(kiosk_logic_test PRIVATE kiosk_logic)
target_compile_options(kiosk_logic_test PRIVATE -Werror=all -Werror=extra -Werror=pedantic)
add_test(NAME kiosk_logic_test COMMAND kiosk_logic_test)

macro(sanitize TARGET)
    target_compile_options(${TARGET} PRIVATE -fsanitize=undefined -fsanitize=address)
    target_link_options(${TARGET} PRIVATE -fsanitize=undefined -fsanitize=address)
endmacro()

# Built against the system Boost (Asio's spawn() runs on Boost.Context).
add_executable(taskHelper taskHelper.cpp)
target_link_libraries(taskHelper PRIVATE Boost::context Threads::Threads)

if(sanitize)
    message(STATUS "sanitize enabled")
    sanitize(kiosk_logic)
    sanitize(gKiosk)
    sanitize(kiosk_logic_test)
    sanitize(taskHelper)
endif()