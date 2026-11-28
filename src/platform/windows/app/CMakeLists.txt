# enkey.exe (x64; CMake target 'bogotiengviet'): UI, tray, broker, SQLite, speech, screenshot.
# The output file name comes from resources/app_info.h (APPINFO_EXE_NAME).
file(STRINGS ${CMAKE_SOURCE_DIR}/resources/app_info.h BGTV_EXE_LINE REGEX "^#define APPINFO_EXE_NAME ")
string(REGEX REPLACE ".*\"(.+)\.exe\".*" "\\1" BGTV_EXE_BASE "${BGTV_EXE_LINE}")
file(READ ${CMAKE_SOURCE_DIR}/database/schema.sql BGTV_SCHEMA_SQL)
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/gen/schema_sql.h
  "#pragma once\n// Generated from database/schema.sql at configure time.\nstatic const char kSchemaSql[] = R\"BGTVSQL(${BGTV_SCHEMA_SQL})BGTVSQL\";\n")

add_library(bgtv_storage STATIC db.cpp)
target_include_directories(bgtv_storage PUBLIC ${CMAKE_CURRENT_BINARY_DIR}/gen)
target_link_libraries(bgtv_storage PUBLIC bgtv_core bgtv_i18n sqlite3 ole32)

if(BGTV_BUILD_TESTS)
  add_executable(bgtv_db_tests ${CMAKE_SOURCE_DIR}/tests/windows/db_tests.cpp)
  target_link_libraries(bgtv_db_tests PRIVATE bgtv_storage)
  add_test(NAME db COMMAND bgtv_db_tests)
  add_executable(bgtv_speech_tests ${CMAKE_SOURCE_DIR}/tests/windows/speech_tests.cpp speech.cpp)
  target_link_libraries(bgtv_speech_tests PRIVATE bgtv_core bgtv_win_common winhttp crypt32 winmm ws2_32 ole32)
  add_test(NAME speech COMMAND bgtv_speech_tests)
  # Screenshot core + graphics services (no UI windows): geometry, colour, DIB, compositor, WIC, clipboard.
  add_executable(bgtv_shot_tests ${CMAKE_SOURCE_DIR}/tests/windows/shot_tests.cpp screenshot/shot_core.cpp screenshot/shot_gfx.cpp)
  target_include_directories(bgtv_shot_tests PRIVATE ${CMAKE_SOURCE_DIR}/src/common screenshot)
  target_link_libraries(bgtv_shot_tests PRIVATE bgtv_i18n d2d1 dwrite windowscodecs shcore dwmapi ole32 oleaut32 user32 gdi32)
  add_test(NAME shot COMMAND bgtv_shot_tests)
endif()

if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/main.cpp)
  add_executable(bogotiengviet WIN32
    main.cpp controller.cpp tsf_bridge.cpp speech.cpp ui_kit.cpp main_window.cpp pages.cpp dialogs.cpp lessons.cpp teacher_style_page.cpp capture_page.cpp about_window.cpp website.cpp ../tsf/registration.cpp
    screenshot/shot_core.cpp screenshot/shot_gfx.cpp screenshot/shot_session.cpp screenshot/shot_ui.cpp screenshot/shot_module.cpp
    app.rc)
  set_target_properties(bogotiengviet PROPERTIES OUTPUT_NAME ${BGTV_EXE_BASE})
  target_include_directories(bogotiengviet PRIVATE ${CMAKE_SOURCE_DIR}/resources)
  target_link_libraries(bogotiengviet PRIVATE bgtv_storage bgtv_win_common d2d1 dwrite comctl32 shell32 shlwapi uxtheme dwmapi
    winhttp crypt32 winmm oleaut32 uuid advapi32 version imm32 comdlg32 windowscodecs shcore)
  set_target_properties(bogotiengviet PROPERTIES LINK_FLAGS "/MANIFEST:NO")
endif()
