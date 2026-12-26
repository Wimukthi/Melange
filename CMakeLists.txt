# Read-only.  New source files are picked up by name: src/core/sim_*.cpp, src/core/sch_*.cpp, src/app/*.cpp
cmake_minimum_required(VERSION 3.25)
project(Melange CXX RC)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreaded)
add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/W4> $<$<COMPILE_LANGUAGE:CXX>:/utf-8> $<$<COMPILE_LANGUAGE:CXX>:/permissive->)
add_compile_definitions(NOMINMAX UNICODE _UNICODE WIN32_LEAN_AND_MEAN)
add_compile_definitions("$<$<COMPILE_LANGUAGE:CXX>:MELANGE_SOURCE=\"${CMAKE_SOURCE_DIR}\">")  # for the tests only
file(GLOB SIM CONFIGURE_DEPENDS src/core/sim_*.cpp)
file(GLOB SCH CONFIGURE_DEPENDS src/core/sch_*.cpp)
file(GLOB APP CONFIGURE_DEPENDS src/app/*.cpp src/app/*.rc)
if(EXISTS ${CMAKE_SOURCE_DIR}/src/core/sim_sparse.cpp)
  add_executable(sparse_tests tests/main.cpp tests/test_sparse.cpp tests/alloc_count.cpp src/core/sim_sparse.cpp)
endif()
if(SIM)
  add_executable(sim_tests tests/main.cpp tests/test_circuit.cpp tests/test_robust.cpp tests/test_digital.cpp tests/test_mcu.cpp tests/test_c.cpp tests/test_sketch.cpp tests/test_micro.cpp tests/test_types.cpp tests/alloc_count.cpp ${SIM} src/core/sch_code.cpp)
  add_executable(analysis_tests tests/main.cpp tests/files_lib.cpp tests/test_analysis.cpp tests/test_expr.cpp tests/test_spice.cpp tests/test_spice_subckt.cpp tests/test_library.cpp tests/test_parts.cpp tests/test_parts_digital.cpp tests/test_converters.cpp tests/test_reference.cpp tests/test_jobs.cpp tests/test_measure.cpp tests/test_step.cpp tests/test_montecarlo.cpp tests/test_noise.cpp tests/test_tf.cpp tests/test_fourier.cpp tests/test_sens.cpp tests/test_sources.cpp tests/test_delay.cpp ${SIM})
endif()
if(SIM AND SCH)
  add_executable(sch_tests tests/main.cpp tests/files_all.cpp tests/test_schematic.cpp tests/test_subcircuit.cpp tests/test_spice_write.cpp tests/test_sch_analysis.cpp tests/test_sch_step.cpp tests/test_sch_spread.cpp tests/test_sheets.cpp tests/test_kicad.cpp tests/test_ltspice.cpp tests/test_real.cpp tests/test_component.cpp tests/test_kinds.cpp tests/test_drawn.cpp tests/test_answer.cpp tests/test_service.cpp tests/test_examples_known.cpp ${SIM} ${SCH})
endif()
file(GLOB LOGIC CONFIGURE_DEPENDS src/app/editor*.cpp src/app/engine*.cpp)
if(SIM AND SCH AND LOGIC)
  add_executable(app_tests tests/main.cpp tests/files_all.cpp tests/test_app.cpp tests/test_app_library.cpp tests/test_annotate.cpp ${SIM} ${SCH} ${LOGIC})
  add_executable(melange_bench tests/bench.cpp tests/files_all.cpp ${SIM} ${SCH} ${LOGIC})   # not a test: timings
  if(WIN32)
    target_link_libraries(melange_bench dbghelp winmm)
  endif()
endif()
set(UI ${APP})
list(FILTER UI EXCLUDE REGEX "/(main|window[a-z_]*)[.]cpp$|[.]rc$")
if(EXISTS ${CMAKE_SOURCE_DIR}/src/app/app.cpp)
  file(GLOB AI_TESTS CONFIGURE_DEPENDS tests/test_ai_*.cpp)
  add_executable(ui_tests tests/main.cpp tests/files_all.cpp tests/test_ui.cpp tests/test_ui_analysis.cpp tests/test_viewer.cpp tests/test_probe.cpp tests/test_ui_annotate.cpp tests/test_ui_menu.cpp tests/test_ui_float.cpp tests/test_ui_dock.cpp tests/test_ui_messages.cpp tests/test_ui_finder.cpp tests/test_ui_gallery.cpp tests/test_ui_explorer.cpp tests/test_ui_component.cpp tests/test_ui_kind.cpp tests/test_ui_drawn.cpp tests/test_ui_ask.cpp tests/test_ui_ai.cpp tests/test_ui_sheets.cpp tests/test_ui_settings.cpp tests/test_ui_scope.cpp tests/test_ui_trigger.cpp tests/test_ui_measure.cpp tests/test_ui_cursors.cpp tests/test_ui_values.cpp tests/test_ui_repeat.cpp tests/test_ui_math.cpp tests/test_ui_tabs.cpp tests/test_ui_frame.cpp tests/test_ui_speed.cpp tests/test_ui_page.cpp tests/test_layouts.cpp tests/test_ui_analyze.cpp tests/test_ui_step.cpp tests/test_ui_spread.cpp tests/test_ui_stress.cpp tests/test_ui_light.cpp tests/test_ui_code.cpp tests/test_ui_sketch.cpp tests/test_ui_lists.cpp tests/test_update.cpp tests/test_export.cpp ${AI_TESTS} ${SIM} ${SCH} ${UI})
  target_link_libraries(ui_tests bcrypt d2d1 dwrite windowscodecs ole32)
  add_executable(ai_try tests/ai_try.cpp tests/files_all.cpp src/app/window_ai.cpp src/app/window_pdf.cpp ${SIM} ${SCH} ${UI})   # not a test: tries the menu AI's features
  target_link_options(ai_try PRIVATE /ENTRY:wmainCRTStartup)
  target_link_libraries(ai_try bcrypt winhttp d2d1 dwrite windowscodecs ole32 advapi32 user32 shlwapi)
endif()
if(EXISTS ${CMAKE_SOURCE_DIR}/src/app/main.cpp)
  add_executable(Melange WIN32 ${SIM} ${SCH} ${APP})
  target_link_options(Melange PRIVATE /MANIFEST:NO)  # app.rc has the manifest; a second one from the linker would hide it
  target_link_libraries(Melange bcrypt winhttp d2d1 dwrite windowscodecs comctl32 comdlg32 dwmapi uxtheme ole32 shell32 shlwapi)
  add_custom_command(TARGET Melange POST_BUILD COMMAND ${CMAKE_COMMAND} -E rm -rf $<TARGET_FILE_DIR:Melange>/examples
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/examples $<TARGET_FILE_DIR:Melange>/examples
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/schemes $<TARGET_FILE_DIR:Melange>/schemes
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/layouts $<TARGET_FILE_DIR:Melange>/layouts
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/kinds $<TARGET_FILE_DIR:Melange>/kinds
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/lib $<TARGET_FILE_DIR:Melange>/lib)
  # A changed file of these folders is copied also when nothing is compiled.
  file(GLOB_RECURSE BESIDE CONFIGURE_DEPENDS examples/*.ohm schemes/*.ini layouts/*.ini kinds/*.txt lib/*.lib lib/*.txt lib/*.c lib/*.h)
  set_property(TARGET Melange APPEND PROPERTY LINK_DEPENDS ${BESIDE})
endif()
