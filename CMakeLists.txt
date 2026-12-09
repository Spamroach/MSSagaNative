cmake_minimum_required(VERSION 3.24)
project(MSSagaWindows LANGUAGES CXX)
if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_VS_PLATFORM_NAME STREQUAL "x64")
    message(FATAL_ERROR "Configure with a Visual Studio generator and -A x64")
endif()

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
include(FetchContent)
FetchContent_Declare(sdl_sdk
    URL https://github.com/libsdl-org/SDL/releases/download/release-3.2.28/SDL3-devel-3.2.28-VC.zip
    URL_HASH SHA256=dc8328a923643a19a53e54ca418e8e2ac49f3cf6c95e90bbebf758cd3a00c2fb
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(sdl_sdk)
set(SDL_CPU_X64 TRUE)
find_package(SDL3 CONFIG REQUIRED PATHS "${sdl_sdk_SOURCE_DIR}/cmake" NO_DEFAULT_PATH)


add_executable(MSSagaPC game.rc preferences.cpp main.cpp assets.cpp title.cpp name_entry.cpp opening.cpp sound.cpp field.cpp field_scene.cpp gpu_field.cpp dungeon_events.cpp battle.cpp checkpoint.cpp)
target_include_directories(MSSagaPC PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/recovered")
target_compile_features(MSSagaPC PRIVATE cxx_std_20)
target_compile_options(MSSagaPC PRIVATE /W4 /utf-8)
target_link_options(MSSagaPC PRIVATE /STACK:8388608)
target_link_libraries(MSSagaPC PRIVATE SDL3::SDL3-shared d3d11 d3dcompiler ole32)
add_custom_command(TARGET MSSagaPC POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:SDL3::SDL3-shared>" "$<TARGET_FILE_DIR:MSSagaPC>"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${sdl_sdk_SOURCE_DIR}/LICENSE.txt" "$<TARGET_FILE_DIR:MSSagaPC>/SDL-LICENSE.txt"
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:MSSagaPC>/mods/afs")

add_executable(MSSagaLauncher WIN32 preferences.cpp assets.cpp launcher.cpp launcher.rc)
target_compile_features(MSSagaLauncher PRIVATE cxx_std_20)
target_link_libraries(MSSagaLauncher PRIVATE SDL3::SDL3-shared comctl32 ole32 shell32 uuid)
add_dependencies(MSSagaLauncher MSSagaPC)

FetchContent_Declare(ffmpeg_sdk
    URL https://github.com/System233/ffmpeg-msvc-prebuilt/releases/download/n7.1-241205/ffmpeg-n7.1-241205-lgpl-amd64-shared.zip
    URL_HASH SHA256=b985887dbca8c0a9a4c47f9d2bac7ec3ab994335b1b7fe7000bdb1dcd772ac68
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(ffmpeg_sdk)
target_include_directories(MSSagaPC PRIVATE "${ffmpeg_sdk_SOURCE_DIR}/include")
foreach(component avformat avcodec avutil)
    target_link_libraries(MSSagaPC PRIVATE "${ffmpeg_sdk_SOURCE_DIR}/bin/${component}.lib")
endforeach()
file(GLOB ffmpeg_dlls "${ffmpeg_sdk_SOURCE_DIR}/bin/*.dll")
add_custom_command(TARGET MSSagaPC POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${ffmpeg_dlls} "$<TARGET_FILE_DIR:MSSagaPC>"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${ffmpeg_sdk_SOURCE_DIR}/licenses" "$<TARGET_FILE_DIR:MSSagaPC>/ffmpeg-licenses")

add_executable(LauncherTests EXCLUDE_FROM_ALL launcher_tests.cpp preferences.cpp assets.cpp launcher.rc)
target_compile_features(LauncherTests PRIVATE cxx_std_20)
target_link_libraries(LauncherTests PRIVATE SDL3::SDL3-shared comctl32 ole32 shell32 uuid)
add_dependencies(LauncherTests MSSagaLauncher)
