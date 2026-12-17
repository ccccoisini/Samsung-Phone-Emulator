cmake_minimum_required(VERSION 3.20)

project(Dm2qEmulator CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(CMAKE_CXX_FLAGS_RELEASE "-O3 -g")
set(CMAKE_CXX_FLAGS_DEBUG "-O0 -g")

add_compile_options(
    -fno-exceptions
    -fno-rtti
    -Wall
    -Wextra
    -Wno-unused-parameter
)

find_package(Threads REQUIRED)

file(GLOB EMULATOR_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)
list(REMOVE_ITEM EMULATOR_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/Main.cpp)

if(NOT APPLE OR NOT CMAKE_SYSTEM_PROCESSOR MATCHES "arm64|aarch64")
    message(FATAL_ERROR "The emulator requires macOS on Apple silicon")
endif()
enable_language(OBJCXX ASM)
set(CMAKE_OBJCXX_STANDARD 20)
add_compile_options(-mcpu=native $<$<CONFIG:Release>:-flto=thin>)
add_link_options($<$<CONFIG:Release>:-flto=thin>)
list(APPEND EMULATOR_SOURCES
    src/Platform/HvfMac.cpp
    src/Platform/Arm32Hvf.cpp
    src/Platform/Arm32Jit.cpp
    src/Platform/Arm32JitArm.cpp
    src/Platform/Arm32JitOps.cpp
    src/Platform/Arm32JitThumb.cpp
    src/Platform/JitMemory.cpp
    src/Platform/HostVideoMac.cpp
    src/Platform/MetalGpu.mm
    src/Platform/GpuMetal.mm
    src/Platform/Ir3MslHost.mm
    src/Platform/MacInput.mm
    src/Platform/MacDisplay.mm)

add_library(dm2q-core STATIC ${EMULATOR_SOURCES})
target_link_libraries(dm2q-core PUBLIC "-framework Hypervisor" "-framework AppKit" "-framework Metal" "-framework VideoToolbox" "-framework CoreMedia"
    "-framework CoreVideo" "-framework CoreFoundation" "-framework QuartzCore" "-framework IOSurface" "-framework Accelerate" compression)
target_include_directories(dm2q-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src/Include)
target_link_libraries(dm2q-core PUBLIC Threads::Threads)

if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/src/Main.cpp)
    add_executable(dm2q-emu ${CMAKE_CURRENT_SOURCE_DIR}/src/Main.cpp)
    target_link_libraries(dm2q-emu PRIVATE dm2q-core)
    add_custom_command(TARGET dm2q-emu POST_BUILD COMMAND codesign --force --sign -
        --entitlements ${CMAKE_CURRENT_SOURCE_DIR}/tools/macos/entitlements.plist $<TARGET_FILE:dm2q-emu>)
endif()
