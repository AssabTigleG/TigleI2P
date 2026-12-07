cmake_minimum_required(VERSION 3.20)
project(TigleI2P LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_definitions(-DUNICODE -D_UNICODE)

set(SOURCES
    src/main.cpp
    src/pdf_writer.cpp
    src/crt_stubs.cpp
    src/resource.rc
)

add_executable(TigleI2P WIN32 ${SOURCES})

target_link_libraries(TigleI2P PRIVATE
    kernel32
    user32
    gdi32
    comctl32
    shell32
    comdlg32
    ole32
    shlwapi
    dwmapi
    advapi32
    uxtheme
)

if(MSVC)
    set_source_files_properties(src/crt_stubs.cpp PROPERTIES COMPILE_FLAGS "/GL-")
    target_compile_options(TigleI2P PRIVATE /O1 /Oi /GS- /Gs65536 /GR- /GL /Gy /W4 /permissive- /utf-8)
    set_target_properties(TigleI2P PROPERTIES
        LINK_FLAGS "/SUBSYSTEM:WINDOWS /NODEFAULTLIB /ENTRY:wWinMainCRTStartup /LTCG /OPT:REF /OPT:ICF"
    )
endif()
