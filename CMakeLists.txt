cmake_minimum_required(VERSION 3.16)
project(wtf-guardian VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Static MSVC runtime: one standalone .exe with no redistributable DLLs.
if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

add_executable(wtf-guardian
  src/main.cpp
  src/self_test.cpp
  src/common.cpp
  src/wow_discover.cpp
  src/wtf_audit.cpp
  src/wtf_backup.cpp
)
target_include_directories(wtf-guardian PRIVATE src)

if(MSVC)
  target_compile_options(wtf-guardian PRIVATE /W4 /utf-8)
  target_compile_definitions(wtf-guardian PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
else()
  target_compile_options(wtf-guardian PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(WIN32)
  target_link_libraries(wtf-guardian PRIVATE)
endif()

install(TARGETS wtf-guardian RUNTIME DESTINATION bin)
