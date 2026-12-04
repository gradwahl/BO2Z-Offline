cmake_minimum_required(VERSION 3.22)
project(SteamworksReference LANGUAGES CXX)
if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
  message(FATAL_ERROR "Configure this separate reference test with MSVC and -A Win32.")
endif()
set(STEAMWORKS_SDK_ROOT "" CACHE PATH "Extracted official Valve Steamworks SDK sdk directory")
foreach(required public/steam/steam_api.h redistributable_bin/steam_api.lib redistributable_bin/steam_api.dll)
  if(NOT EXISTS "${STEAMWORKS_SDK_ROOT}/${required}")
    message(FATAL_ERROR "Official SDK file missing: ${required}. Set STEAMWORKS_SDK_ROOT to the extracted sdk directory.")
  endif()
endforeach()
add_executable(steamworks_reference main.cpp)
target_compile_features(steamworks_reference PRIVATE cxx_std_17)
target_include_directories(steamworks_reference PRIVATE "${STEAMWORKS_SDK_ROOT}/public")
target_link_libraries(steamworks_reference PRIVATE "${STEAMWORKS_SDK_ROOT}/redistributable_bin/steam_api.lib")
add_custom_command(TARGET steamworks_reference POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${STEAMWORKS_SDK_ROOT}/redistributable_bin/steam_api.dll"
    "$<TARGET_FILE_DIR:steamworks_reference>/steam_api.dll"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/steam_appid.txt"
    "$<TARGET_FILE_DIR:steamworks_reference>/steam_appid.txt"
  VERBATIM)
