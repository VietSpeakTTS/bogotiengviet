# Windows adapters, registration helper and the broker/UI executable.
# UI language table (Vietnamese source strings -> English).
add_library(bgtv_i18n STATIC common/i18n.cpp)
target_include_directories(bgtv_i18n PUBLIC common)

add_library(bgtv_win_common STATIC common/bgtv_win.cpp common/teacher_painter.cpp)
target_include_directories(bgtv_win_common PUBLIC common)
target_link_libraries(bgtv_win_common PUBLIC bgtv_core bgtv_i18n shell32 ole32 d2d1 dwrite)

set(BGTV_VERSION_RC ${CMAKE_SOURCE_DIR}/resources/version.rc)

# ---- TSF text service (built for x64 and x86 from the same source) ----
add_library(bgtv_tsf SHARED
  tsf/dllmain.cpp
  tsf/text_service.cpp
  tsf/overlay.cpp
  tsf/langbar.cpp
  tsf/registration.cpp
  tsf/bgtv_tsf.def
  ${BGTV_VERSION_RC})
target_compile_definitions(bgtv_tsf PRIVATE BGTV_RC_FILENAME="bgtv_tsf.dll" BGTV_RC_INTERNAL="bgtv_tsf" BGTV_RC_COMMENTS="TSF text service" BGTV_RC_DLL=1)
target_link_libraries(bgtv_tsf PRIVATE bgtv_core bgtv_win_common oleaut32 user32 gdi32 advapi32 uuid imm32)

# ---- Registration helper (same bitness as the DLL it registers) ----
add_executable(bgtv_register register/main.cpp tsf/registration.cpp ${BGTV_VERSION_RC})
target_compile_definitions(bgtv_register PRIVATE BGTV_RC_FILENAME="bgtv_register.exe" BGTV_RC_INTERNAL="bgtv_register" BGTV_RC_COMMENTS="TSF registration helper")
target_link_libraries(bgtv_register PRIVATE bgtv_win_common advapi32 uuid)
set_target_properties(bgtv_register PROPERTIES LINK_FLAGS "/MANIFESTUAC:\"level='requireAdministrator' uiAccess='false'\"")

if(BGTV_BUILD_APP AND BGTV_ARCH STREQUAL "x64" AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/app/CMakeLists.txt)
  add_subdirectory(app)
endif()

if(BGTV_BUILD_TESTS)
  add_executable(bgtv_tsf_e2e ${CMAKE_SOURCE_DIR}/tests/windows/tsf_e2e.cpp)
  target_link_libraries(bgtv_tsf_e2e PRIVATE bgtv_win_common ole32 uuid user32)
  add_executable(bgtv_shot_e2e ${CMAKE_SOURCE_DIR}/tests/windows/shot_e2e.cpp)
  target_link_libraries(bgtv_shot_e2e PRIVATE bgtv_win_common ole32 uuid user32 shell32 psapi advapi32)
endif()


if(BGTV_BUILD_TESTS)
  add_executable(bgtv_app_e2e ${CMAKE_SOURCE_DIR}/tests/windows/app_e2e.cpp)
  target_link_libraries(bgtv_app_e2e PRIVATE bgtv_win_common ole32 uuid user32)
endif()

