# Copyright (c) 2026 The QtDMM developers
# SPDX-License-Identifier: GPL-3.0-or-later

## QtDMM Automation Editor: a block editor that writes Python scripts for
## QtDMM's Python package. Its own program next to qtdmm, with its own
## menu entry. qtdmm_core links qtdmm_automation_ui, never the other way:
## the editor stays usable without QtDMM.
##
## qtdmm_automation_core  the blocks, the model, the Python generator (QtCore only)
## qtdmm_automation_ui    the editor's window, resources and translations
##                        (Qt Widgets, no qtdmm_core: QtDMM will host it, and
##                        it can move to its own repository; automation.h)
## qtdmm-automation-editor  the program around it (main.cpp)

add_library(qtdmm_automation_core STATIC
	src/automation/core/block.cpp src/automation/core/block.h
	src/automation/core/blockdefinition.cpp src/automation/core/blockdefinition.h
	src/automation/core/blockmodel.cpp src/automation/core/blockmodel.h
	src/automation/core/blockregistry.cpp src/automation/core/blockregistry.h
	src/automation/core/blocktexts.cpp src/automation/core/blocktexts.h
	src/automation/core/pythongenerator.cpp src/automation/core/pythongenerator.h
)
target_include_directories(qtdmm_automation_core PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(qtdmm_automation_core PUBLIC Qt6::Core)

## the block sets and samples; AUTORCC is off in this project
qt_add_resources(QTDMM_AUTOMATION_RES assets/automation/automation.qrc)

## translations (AUTOMATION_TRANSLATIONS, CMakeLists.txt): the .qm into the
## program, :/automation/i18n/automation_<lang>.qm
qt_add_translation(AUTOMATION_QM ${AUTOMATION_TRANSLATIONS})
set(_qrc "<RCC>\n  <qresource prefix=\"/automation/i18n\">\n")
foreach(qm ${AUTOMATION_QM})
	get_filename_component(_name ${qm} NAME)
	string(APPEND _qrc "    <file alias=\"${_name}\">${qm}</file>\n")
endforeach()
string(APPEND _qrc "  </qresource>\n</RCC>\n")
file(WRITE ${CMAKE_BINARY_DIR}/automation_i18n.qrc "${_qrc}")
qt_add_resources(QTDMM_AUTOMATION_I18N ${CMAKE_BINARY_DIR}/automation_i18n.qrc)

add_library(qtdmm_automation_ui STATIC
	src/automation/ui/automation.cpp src/automation/ui/automation.h
	src/automation/ui/automationdocument.cpp src/automation/ui/automationdocument.h
	src/automation/ui/automationwindow.cpp src/automation/ui/automationwindow.h
	src/automation/ui/findbar.cpp src/automation/ui/findbar.h
	src/automation/ui/blockitem.cpp src/automation/ui/blockitem.h
	src/automation/ui/blockmetrics.h
	src/automation/ui/flyoutview.cpp src/automation/ui/flyoutview.h
	src/automation/ui/newscriptdlg.cpp src/automation/ui/newscriptdlg.h
	src/automation/ui/snapshotcommand.cpp src/automation/ui/snapshotcommand.h
	src/automation/ui/workspaceview.cpp src/automation/ui/workspaceview.h
	## used by QtDMM too: the text of a script and its colours, the tiles
	## (QtDMM's Add device and New script)
	src/automation/ui/codeedit.cpp src/automation/ui/codeedit.h
	src/automation/ui/pythonhighlighter.cpp src/automation/ui/pythonhighlighter.h
	src/automation/ui/tilebutton.cpp src/automation/ui/tilebutton.h
	## kept alive by Automation::initResources()
	${QTDMM_AUTOMATION_RES}
	${QTDMM_AUTOMATION_I18N}
)
target_link_libraries(qtdmm_automation_ui PUBLIC qtdmm_automation_core Qt6::Widgets)
## QtDMM's script editor hosts the editor's parts (CodeEdit, FindBar, …)
target_link_libraries(qtdmm_core PUBLIC qtdmm_automation_ui)

add_executable(qtdmm-automation-editor WIN32 MACOSX_BUNDLE
	src/automation/main.cpp
	## QtDMM's icon for the .exe and the bundle (CMakeLists.txt)
	${WIN_RESOURCES}
	${MAC_RESOURCES}
)
target_link_libraries(qtdmm-automation-editor PRIVATE qtdmm_automation_ui)

if (QTDMM_WARNING_FLAGS)
	target_compile_options(qtdmm_automation_core PRIVATE ${QTDMM_WARNING_FLAGS})
	target_compile_options(qtdmm_automation_ui PRIVATE ${QTDMM_WARNING_FLAGS})
	target_compile_options(qtdmm-automation-editor PRIVATE ${QTDMM_WARNING_FLAGS})
endif()

if(APPLE)
	## its own bundle next to QtDMM's: "QtDMM Automation Editor.app" in the .dmg
	set_target_properties(qtdmm-automation-editor PROPERTIES
		MACOSX_BUNDLE_BUNDLE_NAME "QtDMM Automation Editor"
		MACOSX_BUNDLE_GUI_IDENTIFIER "org.qtdmm.automation"
		MACOSX_BUNDLE_ICON_FILE qtdmm.icns)
endif()

install(TARGETS qtdmm-automation-editor
	BUNDLE DESTINATION .
	RUNTIME DESTINATION bin
)
if(WIN32)
	## the Qt DLLs and plugins it needs, into the same bin\ as QtDMM's
	## (windeployqt; cpack runs it, with the menu entry from cmake/deploy.cmake)
	qt_generate_deploy_app_script(
		TARGET qtdmm-automation-editor
		OUTPUT_SCRIPT automation_deploy_script
		NO_UNSUPPORTED_PLATFORM_ERROR
	)
	install(SCRIPT ${automation_deploy_script})
endif()
if (UNIX AND NOT APPLE)
	install(FILES assets/io.github.qtdmm.qtdmm.automation.desktop DESTINATION share/applications)
endif()

if (BUILD_TESTING)
	## the blocks, the model and the generated Python; with python3 every
	## block alone must parse, and the form's arguments are read back the way
	## QtDMM reads them (QTDMM_DESCRIBE)
	add_executable(test_automation tests/test_automation.cpp ${QTDMM_AUTOMATION_RES})
	target_link_libraries(test_automation PRIVATE qtdmm_automation_core Qt6::Test)
	if (QTDMM_WARNING_FLAGS)
		target_compile_options(test_automation PRIVATE ${QTDMM_WARNING_FLAGS})
	endif()
	add_test(NAME automation COMMAND test_automation)
	## the editor's tabs (offscreen)
	add_executable(test_automation_ui tests/test_automation_ui.cpp)
	target_link_libraries(test_automation_ui PRIVATE qtdmm_automation_ui Qt6::Test)
	if (QTDMM_WARNING_FLAGS)
		target_compile_options(test_automation_ui PRIVATE ${QTDMM_WARNING_FLAGS})
	endif()
	add_test(NAME automation_ui COMMAND test_automation_ui -platform offscreen)
	## blocktexts.cpp has every text of the block sets (for lupdate)
	find_package(Python3 COMPONENTS Interpreter)
	if (Python3_Interpreter_FOUND)
		add_test(NAME automation_texts COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/tools/automation_texts.py" --check)
	endif()
	set_tests_properties(automation PROPERTIES ENVIRONMENT "QTDMM_PY=${CMAKE_SOURCE_DIR}/tools/qtdmm-py")
endif()
