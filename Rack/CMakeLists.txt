cmake_minimum_required(VERSION 3.20)
project(Rack LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# CRT estática: el .exe funciona sin instalar los redistribuibles de Visual C++.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Optimizar por tamaño en Release.
if(MSVC)
    string(REPLACE "/O2" "/O1" CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE}")
else()
    string(REPLACE "-O3" "-Os" CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE}")
endif()

add_executable(Rack WIN32
    src/main.cpp
    src/ButtonWindow.cpp
    src/RackPanel.cpp
    src/ShellMenu.cpp
    src/NameTip.cpp
    src/OptionsWindow.cpp
    res/app.rc
)

target_include_directories(Rack PRIVATE src res)
target_compile_definitions(Rack PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX
    _WIN32_WINNT=0x0A00 WINVER=0x0A00
)
target_link_libraries(Rack PRIVATE gdiplus user32 gdi32 shell32 ole32 uuid comdlg32 comctl32 dwmapi shlwapi advapi32 version)

if(MSVC)
    # Control Flow Guard: dificulta aprovechar un fallo de memoria.
    target_compile_options(Rack PRIVATE /W4 /utf-8 /permissive- /guard:cf)
    # El manifiesto ya va dentro de app.rc; evita que el enlazador añada otro.
    target_link_options(Rack PRIVATE /MANIFEST:NO /guard:cf)
    # Las DLL de Windows se cargan solo de System32, nunca de la carpeta del .exe, que puede
    # ser Descargas.
    target_link_options(Rack PRIVATE /DEPENDENTLOADFLAG:0x800)
    if(CMAKE_CXX_COMPILER_ARCHITECTURE_ID MATCHES "^(x64|X86)$")
        target_link_options(Rack PRIVATE /CETCOMPAT) # pila protegida por el procesador
    endif()
elseif(MINGW)
    target_compile_options(Rack PRIVATE -Wall -Wextra)
    target_link_options(Rack PRIVATE -municode -static)
endif()

# Rack.exe.sha256, para publicarlo junto al ejecutable.
add_custom_command(TARGET Rack POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E sha256sum $<TARGET_FILE_NAME:Rack> > $<TARGET_FILE_NAME:Rack>.sha256
    WORKING_DIRECTORY $<TARGET_FILE_DIR:Rack>
    VERBATIM)
