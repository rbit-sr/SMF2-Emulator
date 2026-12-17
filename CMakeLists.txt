cmake_minimum_required(VERSION 3.21)
project(SMF2 VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

function(smf2_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8 /MP)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

# Core game logic (simulation only: no rendering, audio or input devices).
add_library(smf2core STATIC
    src/smf2/Actor.cpp
    src/smf2/Blocks.cpp
    src/smf2/Effects.cpp
    src/smf2/Koopas.cpp
    src/smf2/Items.cpp
    src/smf2/Platforms.cpp
    src/smf2/Chucks.cpp
    src/smf2/Plants.cpp
    src/smf2/Koopas2.cpp
    src/smf2/Critters.cpp
    src/smf2/Goals.cpp
    src/smf2/Castle.cpp
    src/smf2/Water.cpp
    src/smf2/Platforms2.cpp
    src/smf2/Ghosts.cpp
    src/smf2/Switch.cpp
    src/smf2/Sky.cpp
    src/smf2/Bosses.cpp
    src/smf2/Yoshi.cpp
    src/smf2/Camera.cpp
    src/smf2/CodeText.cpp
    src/smf2/Game.cpp
    src/smf2/Layer.cpp
    src/smf2/LevelData.cpp
    src/smf2/LevelCode.cpp
    src/smf2/Mario.cpp
    src/smf2/Objects.cpp
    src/smf2/Enemies.cpp
    src/smf2/Tiles.cpp
)
target_include_directories(smf2core PUBLIC src)
smf2_warnings(smf2core)

# --- Optional: OpenGL renderer + playable build ------------------------------
# Nothing above depends on this. Turn it off to build only the simulation.
option(SMF2_BUILD_RENDERER "Build the OpenGL renderer and smf2_play (needs the bundled GLFW/GLEW)" ON)

if(SMF2_BUILD_RENDERER)
    if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR "The bundled GLFW/GLEW libraries are MSVC x64 builds; "
                            "configure x64 with MSVC or set SMF2_BUILD_RENDERER=OFF.")
    endif()
    find_package(OpenGL REQUIRED)

    # GLEW, static (glew32s.lib needs GLEW_STATIC).
    add_library(smf2_glew STATIC IMPORTED)
    set_target_properties(smf2_glew PROPERTIES
        IMPORTED_LOCATION "${CMAKE_SOURCE_DIR}/lib/Release/x64/glew32s.lib"
        INTERFACE_INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/include"
        INTERFACE_COMPILE_DEFINITIONS GLEW_STATIC
        INTERFACE_LINK_LIBRARIES OpenGL::GL)

    # GLFW, static (built against the release DLL runtime, /MD).
    add_library(smf2_glfw STATIC IMPORTED)
    set_target_properties(smf2_glfw PROPERTIES
        IMPORTED_LOCATION "${CMAKE_SOURCE_DIR}/lib-vc2022/glfw3.lib"
        INTERFACE_INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/include"
        INTERFACE_LINK_LIBRARIES "OpenGL::GL;gdi32;user32;shell32")

    # The default game paths, as constants (src/config/DefaultPaths.h.in).
    set(SMF2_GENERATED_DIR "${CMAKE_BINARY_DIR}/generated")
    configure_file(src/config/DefaultPaths.h.in "${SMF2_GENERATED_DIR}/config/DefaultPaths.h" @ONLY)

    add_library(smf2render STATIC
        src/render/GlRenderer.cpp
        src/render/Screenshot.cpp
        src/render/SpriteAssets.cpp
        src/render/SwfBounds.cpp
        src/render/StbImage.cpp
    )
    target_include_directories(smf2render PUBLIC src PRIVATE third_party)
    target_link_libraries(smf2render PUBLIC smf2core PRIVATE smf2_glew)
    smf2_warnings(smf2render)

    # The programs with a window: Windows programs in release builds (no console
    # window opens with them), console programs in debug builds (their log
    # shows). Entered at main() either way.
    function(smf2_windowed target)
        set_target_properties(${target} PROPERTIES WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>)
        target_link_options(${target} PRIVATE /ENTRY:mainCRTStartup)
    endfunction()

    # Audio: miniaudio (third_party/miniaudio.h) decodes the MP3s and plays them.
    add_library(smf2_miniaudio STATIC src/audio/miniaudio_impl.cpp)
    target_include_directories(smf2_miniaudio PUBLIC third_party)
    target_compile_options(smf2_miniaudio PRIVATE /W0 /utf-8)
    add_library(smf2audio STATIC src/audio/Audio.cpp)
    target_include_directories(smf2audio PUBLIC src)
    target_link_libraries(smf2audio PUBLIC smf2core PRIVATE smf2_miniaudio)
    smf2_warnings(smf2audio)

    add_executable(smf2_play
        src/play/Play.cpp
        src/play/Recorder.cpp
    )
    target_link_libraries(smf2_play PRIVATE smf2render smf2audio smf2_glew smf2_glfw)
    target_include_directories(smf2_play PRIVATE ${SMF2_GENERATED_DIR})
    # The prebuilt libs ask for other CRTs (glew32s: static LIBCMT, glfw3: MSVCRT);
    # link only the one this build uses. LNK4099: glew32s ships without its PDB.
    target_link_options(smf2_play PRIVATE /NODEFAULTLIB:LIBCMT /IGNORE:4099
                                          $<$<CONFIG:Debug>:/NODEFAULTLIB:MSVCRT>)
    smf2_warnings(smf2_play)
    smf2_windowed(smf2_play)

    # The level editor.
    add_executable(smf2_edit
        src/editor/Editor.cpp
        src/editor/Font.cpp
        src/editor/Palette.cpp
        src/editor/Platform.cpp
        src/editor/Trails.cpp
        src/editor/Variants.cpp
    )
    target_link_libraries(smf2_edit PRIVATE smf2render smf2_glew smf2_glfw comdlg32 gdi32 ole32)
    # windows.h without its min/max macros; glfw3native.h with the Win32 parts.
    target_compile_definitions(smf2_edit PRIVATE NOMINMAX GLFW_EXPOSE_NATIVE_WIN32)
    target_include_directories(smf2_edit PRIVATE ${SMF2_GENERATED_DIR})
    target_link_options(smf2_edit PRIVATE /NODEFAULTLIB:LIBCMT /IGNORE:4099
                                          $<$<CONFIG:Debug>:/NODEFAULTLIB:MSVCRT>)
    smf2_warnings(smf2_edit)
    smf2_windowed(smf2_edit)

    # The launcher: a title screen with every option of smf2_play and smf2_edit.
    add_executable(smf2_launcher
        src/launcher/Launcher.cpp
        src/editor/Font.cpp
        src/editor/Platform.cpp
    )
    target_link_libraries(smf2_launcher PRIVATE smf2render smf2_glew smf2_glfw comdlg32 gdi32 ole32 shell32)
    target_compile_definitions(smf2_launcher PRIVATE NOMINMAX GLFW_EXPOSE_NATIVE_WIN32)
    target_include_directories(smf2_launcher PRIVATE ${SMF2_GENERATED_DIR})
    target_link_options(smf2_launcher PRIVATE /NODEFAULTLIB:LIBCMT /IGNORE:4099
                                              $<$<CONFIG:Debug>:/NODEFAULTLIB:MSVCRT>)
    smf2_warnings(smf2_launcher)
    smf2_windowed(smf2_launcher)
    # Both programs it starts sit next to it.
    add_dependencies(smf2_launcher smf2_play smf2_edit)

    # --- The release package (package.ps1: build, then cpack) -----------------
    # One folder, SMF2-emulator/, with the programs and what they read next to
    # them (src/config/DefaultPaths.h.in looks there first):
    #   smf2_launcher.exe smf2_play.exe smf2_edit.exe  and the Visual C++ runtime
    #   SMF2/<version>/     the parts of each decompiled game version that are
    #                       read: scripts, sprites, shapes, sounds, symbolClass
    #                       (sound names) and the SWF (registration points)
    #   levels/             empty: where the editor saves levels/level.txt
    # Not included: ffmpeg.exe (for recording videos; put it next to the
    # programs, or set it in the launcher's Config).
    # The atlas cache is not included: it is built on the first start, in cache/.
    install(TARGETS smf2_launcher smf2_play smf2_edit RUNTIME DESTINATION .)
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION .)
    set(CMAKE_INSTALL_UCRT_LIBRARIES OFF) # part of Windows 10 and later
    include(InstallRequiredSystemLibraries)
    file(GLOB smf2_game_versions LIST_DIRECTORIES true CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/SMF2/*")
    foreach(version_dir IN LISTS smf2_game_versions)
        if(NOT IS_DIRECTORY "${version_dir}")
            continue()
        endif()
        get_filename_component(version "${version_dir}" NAME)
        foreach(part scripts sprites shapes sounds symbolClass)
            if(IS_DIRECTORY "${version_dir}/${part}")
                install(DIRECTORY "${version_dir}/${part}" DESTINATION "SMF2/${version}")
            endif()
        endforeach()
        file(GLOB swf_files CONFIGURE_DEPENDS "${version_dir}/*.swf")
        install(FILES ${swf_files} DESTINATION "SMF2/${version}")
    endforeach()
    install(DIRECTORY DESTINATION levels) # an empty folder

    set(CPACK_GENERATOR ZIP)
    set(CPACK_PACKAGE_NAME "SMF2-emulator")
    set(CPACK_PACKAGE_FILE_NAME "SMF2-emulator") # the zip, and the one folder in it
    set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON)
    set(CPACK_PACKAGE_DIRECTORY "${CMAKE_BINARY_DIR}/package")
    set(CPACK_ARCHIVE_THREADS 0) # all cores
    include(CPack)
endif()

enable_testing()
add_executable(smf2_tests tests/smf2_tests.cpp)
target_link_libraries(smf2_tests PRIVATE smf2core)
smf2_warnings(smf2_tests)
add_test(NAME smf2_tests COMMAND smf2_tests)
