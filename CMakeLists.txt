cmake_minimum_required(VERSION 3.20)
project(PopkaLauncher VERSION 2.0.0 LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "Popka Launcher currently targets Windows 10/11.")
endif()

add_executable(PopkaLauncher WIN32 src/main.cpp)
target_compile_features(PopkaLauncher PRIVATE cxx_std_20)
target_compile_definitions(PopkaLauncher PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(PopkaLauncher PRIVATE winhttp comctl32 shell32)
if(MSVC)
    target_compile_options(PopkaLauncher PRIVATE /W4 /permissive- /EHsc)
endif()
