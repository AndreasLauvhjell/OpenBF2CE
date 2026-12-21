# Modern menu (RmlUi) for the Windows client. Included once from the root CMakeLists.txt, after the
# bf2_client target.
if(NOT MSVC OR NOT WIN32)
    return()
endif()

set(BF2_MODERN_MENU_DIR "${BF2_ROOT}/Menu/Modern")
set(BF2_RMLUI_DIR "${BF2_EXTERNAL_ROOT}/rmlui")
set(BF2_FREETYPE_DIR "${BF2_EXTERNAL_ROOT}/freetype")

# FreeType 2.14.3, only the modules that TrueType and OpenType fonts need.
set(bf2_freetype_sources
    base/ftbase.c base/ftbbox.c base/ftbitmap.c base/ftdebug.c base/ftglyph.c base/ftinit.c
    base/ftmm.c base/ftsynth.c base/ftsystem.c
    autofit/autofit.c cff/cff.c gzip/ftgzip.c psaux/psaux.c pshinter/pshinter.c psnames/psnames.c
    sfnt/sfnt.c smooth/smooth.c truetype/truetype.c)
list(TRANSFORM bf2_freetype_sources PREPEND "${BF2_FREETYPE_DIR}/src/")
add_library(bf2_freetype STATIC EXCLUDE_FROM_ALL ${bf2_freetype_sources})
target_include_directories(bf2_freetype PUBLIC "${BF2_FREETYPE_DIR}/include")
target_compile_definitions(bf2_freetype PRIVATE FT2_BUILD_LIBRARY _CRT_SECURE_NO_WARNINGS)
target_compile_options(bf2_freetype PRIVATE /W0)

# RmlUi 6.3 core and the RmlUi side of the modern menu. RmlUi needs C++17; the rest of the client
# stays C++14, so only ModernMenuUi.h crosses between them.
file(GLOB bf2_rmlui_sources
    "${BF2_RMLUI_DIR}/Source/Core/*.cpp"
    "${BF2_RMLUI_DIR}/Source/Core/Elements/*.cpp"
    "${BF2_RMLUI_DIR}/Source/Core/Layout/*.cpp"
    "${BF2_RMLUI_DIR}/Source/Core/FontEngineDefault/*.cpp")
add_library(bf2_modernmenu_ui STATIC EXCLUDE_FROM_ALL
    ${bf2_rmlui_sources}
    "${BF2_MODERN_MENU_DIR}/ModernMenuFonts.cpp"
    "${BF2_MODERN_MENU_DIR}/ModernMenuRenderer.cpp"
    "${BF2_MODERN_MENU_DIR}/ModernMenuUi.cpp"
    "${BF2_MODERN_MENU_DIR}/ModernMenuVideoFile.cpp")
target_include_directories(bf2_modernmenu_ui PRIVATE "${BF2_RMLUI_DIR}/Include")
target_compile_features(bf2_modernmenu_ui PRIVATE cxx_std_17)
# The same iterator level as the client: std::string crosses ModernMenuUi.h.
target_compile_definitions(bf2_modernmenu_ui PRIVATE
    RMLUI_STATIC_LIB RMLUI_FONT_ENGINE_FREETYPE "RMLUI_VERSION=\"6.3\""
    _ITERATOR_DEBUG_LEVEL=0 _CRT_SECURE_NO_WARNINGS)
target_compile_options(bf2_modernmenu_ui PRIVATE /EHsc /bigobj /utf-8 /wd4996)
# Media Foundation itself is loaded at run time; mfuuid holds only GUID values.
target_link_libraries(bf2_modernmenu_ui PRIVATE bf2_freetype mfuuid ole32)
foreach(target bf2_freetype bf2_modernmenu_ui)
    bf2_add_compile_debug_info(${target})
    bf2_use_static_msvc_runtime(${target})
endforeach()

# The engine side, compiled like the other client objects, and the switch for the hooks.
target_sources(bf2_client_objects PRIVATE
    "${BF2_MODERN_MENU_DIR}/ModernMenuBridge.cpp" "${BF2_MODERN_MENU_DIR}/ModernMenuData.cpp"
    "${BF2_MODERN_MENU_DIR}/ModernMenuExtras.cpp"
    "${BF2_MODERN_MENU_DIR}/ModernMenuPlay.cpp"
    "${BF2_MODERN_MENU_DIR}/ModernMenuStats.cpp")
target_compile_definitions(bf2_client_objects PRIVATE BF2_MODERN_MENU)
target_link_libraries(bf2_client PRIVATE bf2_modernmenu_ui bf2_freetype)

# The default pages, beside BF2.exe. A mod overrides them with <mod>/ModernMenu/.
add_custom_command(TARGET bf2_client POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${BF2_MODERN_MENU_DIR}/pages" "${BF2_CLIENT_OUTPUT_DIR}/ModernMenu"
    COMMENT "Copying the modern menu pages"
    VERBATIM)

# The same pages as a client zip: modern_menu_client.zip holds the page files at its root and is
# mounted at "ModernMenu" in ClientArchives.con; see docs/modern-menu-modding.md. The list is made
# when CMake configures, so a new page file needs a CMake run.
file(GLOB_RECURSE BF2_MODERN_MENU_PAGE_FILES RELATIVE "${BF2_MODERN_MENU_DIR}/pages"
     "${BF2_MODERN_MENU_DIR}/pages/*")
add_custom_command(TARGET bf2_client POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E tar cf "${BF2_CLIENT_OUTPUT_DIR}/modern_menu_client.zip" --format=zip
            ${BF2_MODERN_MENU_PAGE_FILES}
    WORKING_DIRECTORY "${BF2_MODERN_MENU_DIR}/pages"
    COMMENT "Packing modern_menu_client.zip"
    VERBATIM)
