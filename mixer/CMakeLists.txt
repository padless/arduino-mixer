cmake_minimum_required(VERSION 3.16)
project(arduino_mixer C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

add_executable(arduino_mixer WIN32
    src/main.c
    src/audio.c
    src/gui.c
    src/gui_icons.c
    src/arduino.c
)

target_include_directories(arduino_mixer PRIVATE src)

target_link_libraries(arduino_mixer PRIVATE
    ole32
    uuid
    psapi
    gdi32
    user32
    shell32
    version
    msimg32
)

if(MSVC)
    target_compile_definitions(arduino_mixer PRIVATE _CRT_SECURE_NO_WARNINGS UNICODE _UNICODE)
    target_compile_options(arduino_mixer PRIVATE /W4)
else()
    target_compile_options(arduino_mixer PRIVATE -Wall -Wextra)
endif()
