# Copyright (c) 2025 The QtDMM developers
# SPDX-License-Identifier: GPL-3.0-or-later

if (BUILD_TESTING)

	enable_testing()

	## All sources of the program (except main.cpp) are compiled once, in the
	## object library qtdmm_core (CMakeLists.txt). A test is just its own
	## tests/test_*.cpp linked against it.
	##
	## qtdmm_test_exe(<target> <source>)
	##     executable <target> from <source>, linked with qtdmm_core and QtTest;
	##     QTDMM_WERROR: warnings in the tests fail the build, too
	## qtdmm_add_test(<test name> <target> <source> [args...])
	##     the same, plus one ctest test running it with the args
	##
	## A test that needs the compiled resources (:/Help, :/icons, :/devices,
	## the .qm files) adds: target_link_libraries(<target> PRIVATE qtdmm_resources)

	function(qtdmm_test_exe target source)
		add_executable(${target} MACOSX_BUNDLE ${source})
		target_link_libraries(${target} PRIVATE qtdmm_core Qt6::Test)
		if (MSVC)   # a crash says where
			target_sources(${target} PRIVATE tests/crashtrace_win.cpp)
			target_link_libraries(${target} PRIVATE dbghelp)
			target_link_options(${target} PRIVATE /DEBUG)
		endif()
		if (QTDMM_WARNING_FLAGS)
			target_compile_options(${target} PRIVATE ${QTDMM_WARNING_FLAGS})
		endif()
	endfunction()

	function(qtdmm_add_test name target source)
		qtdmm_test_exe(${target} ${source})
		add_test(NAME ${name} COMMAND ${target} ${ARGN})
	endfunction()

	set(TEST_DATA "${CMAKE_SOURCE_DIR}/tests/data")

	## decoders: protocol table, meter keys, device types, then one test per fixture
	qtdmm_test_exe(test_decoder tests/test_decoder.cpp)
	add_test(NAME protocol_table COMMAND test_decoder --table)
	add_test(NAME meter_keys     COMMAND test_decoder --keys)
	add_test(NAME device_types   COMMAND test_decoder --types)

	file(GLOB TEST_FILES CONFIGURE_DEPENDS "${TEST_DATA}/decoder/*.json")
	foreach(test_file ${TEST_FILES})
		get_filename_component(name ${test_file} NAME_WE)
		add_test(NAME ${name} COMMAND test_decoder ${test_file})
	endforeach()

	## the core's base types and ReadingAdapter (the decoder fixtures check the ports too)
	qtdmm_add_test(reading_adapter test_adapter tests/test_adapter.cpp)

	## the recorder's store on its own
	qtdmm_add_test(recording_store test_recordingstore tests/test_recordingstore.cpp "${TEST_DATA}/graph")
	qtdmm_add_test(recording_export test_recordingexport tests/test_recordingexport.cpp)
	qtdmm_add_test(recording_import test_recordingimport tests/test_recordingimport.cpp)

	qtdmm_add_test(buffered_device test_buffereddevice tests/test_buffereddevice.cpp)
	qtdmm_add_test(modbus test_modbus tests/test_modbus.cpp)

	## the recorder against readings with given times: the grid export, the
	## integral and the triggers, as recorded with the 100 ms sample clock
	qtdmm_add_test(recording_golden test_recording_golden tests/test_recording_golden.cpp "${TEST_DATA}/recording")

	## the handbook: same compiled resources as the application, so the test
	## sees exactly the pages the user gets under :/Help/
	qtdmm_add_test(handbook test_help tests/test_help.cpp)
	target_link_libraries(test_help PRIVATE qtdmm_resources)

	## the analog meter: angle mapping, full-scale derivation, ballistics and
	## a headless render check
	qtdmm_add_test(analog_meter test_meter tests/test_meter.cpp)

	## the MDI window arrangement: automatic layout, order, title bars
	qtdmm_add_test(mdi_arranger test_mdiarranger tests/test_mdiarranger.cpp)

	## the digital display: glyph table and a headless render check
	qtdmm_add_test(digital_display test_display tests/test_display.cpp)
	qtdmm_add_test(psu_lcd test_psu_lcd tests/test_psu_lcd.cpp)
	qtdmm_add_test(power_supply test_powersupply tests/test_powersupply.cpp)
	qtdmm_add_test(electronic_load test_electronicload tests/test_electronicload.cpp)
	qtdmm_add_test(function_generator test_functiongenerator tests/test_functiongenerator.cpp)
	qtdmm_add_test(gen_lcd test_gen_lcd tests/test_gen_lcd.cpp)
	qtdmm_add_test(gen_panel test_gen_panel tests/test_gen_panel.cpp)
	qtdmm_add_test(relay_card test_relaycard tests/test_relaycard.cpp)
	qtdmm_add_test(relay_panel test_relay_panel tests/test_relay_panel.cpp)
	qtdmm_add_test(elided_label test_elidedlabel tests/test_elidedlabel.cpp)
	qtdmm_add_test(devantech test_devantech tests/test_devantech.cpp)
	qtdmm_add_test(dcttech test_dcttech tests/test_dcttech.cpp)
	qtdmm_add_test(icstation test_icstation tests/test_icstation.cpp)
	qtdmm_add_test(lcus test_lcus tests/test_lcus.cpp)
	qtdmm_add_test(modbusrelay test_modbusrelay tests/test_modbusrelay.cpp)
	qtdmm_add_test(load_panel test_load_panel tests/test_load_panel.cpp)
	qtdmm_add_test(output_registry test_outputregistry tests/test_outputregistry.cpp)
	qtdmm_add_test(device_link test_devicelink tests/test_devicelink.cpp)
	qtdmm_add_test(output_device test_outputdevice tests/test_outputdevice.cpp)
	qtdmm_add_test(all_off test_alloff tests/test_alloff.cpp)
	## the same in the status bar and before closing, without the main window
	qtdmm_add_test(output_guard test_outputguard tests/test_outputguard.cpp)
	## an output goes on only when its setpoints are read, also after a silence
	qtdmm_test_exe(test_outputreading tests/test_outputreading.cpp)
	foreach(part back settling late gone unknown rest)
		add_test(NAME output_reading_${part} COMMAND test_outputreading ${part})
		set_tests_properties(output_reading_${part} PROPERTIES TIMEOUT 240)
	endforeach()

	## whatever switches an output on against whatever switches it off, and the
	## emergency off against devices with a fault
	qtdmm_test_exe(test_outputmatrix tests/test_outputmatrix.cpp)
	foreach(part settled at-once silent-here silent-remote leaves node channels faults)
		add_test(NAME output_matrix_${part} COMMAND test_outputmatrix ${part})
		set_tests_properties(output_matrix_${part} PROPERTIES TIMEOUT 240)
	endforeach()
	qtdmm_add_test(safe_file test_safefile tests/test_safefile.cpp)
	qtdmm_add_test(graph_autofill test_graphautofill tests/test_graphautofill.cpp)
	qtdmm_add_test(scpi_text test_scpitext tests/test_scpitext.cpp)
	qtdmm_add_test(scpi_description test_scpidescription tests/test_scpidescription.cpp "${CMAKE_SOURCE_DIR}/assets/scpi-devices" "${TEST_DATA}/testcontroller/expected")
	qtdmm_add_test(scpi_supply test_scpisupply tests/test_scpisupply.cpp "${TEST_DATA}/scpi_supplies.txt")
	qtdmm_add_test(scpi_load_device test_scpiload tests/test_scpiload.cpp)
	qtdmm_add_test(jds6600_generator test_jds6600 tests/test_jds6600.cpp)
	qtdmm_add_test(siglent_generator test_siglentsdg tests/test_siglentsdg.cpp)
	qtdmm_add_test(scpi_generator test_scpigenerator tests/test_scpigenerator.cpp "${TEST_DATA}/scpi_generators.txt")
	qtdmm_add_test(sim_psu test_simpsu tests/test_simpsu.cpp)
	qtdmm_add_test(sim_gen test_simgen tests/test_simgen.cpp)

	## the meter's settings widget (DeviceSettings): keys in and out, "Advanced", groups per kind of meter
	qtdmm_add_test(device_settings test_devicesettings tests/test_devicesettings.cpp)

	## how to open a meter from its keys alone (MeterSetup), for every model as the settings page has it
	qtdmm_add_test(meter_setup test_metersetup tests/test_metersetup.cpp)

	## companion programs (OWON VDS software): desktop entry, local address, started on open() once
	qtdmm_add_test(companion test_companion tests/test_companion.cpp)

	## a second start with the same settings: the running instance comes to the front (InstanceChannel)
	qtdmm_add_test(instance_channel test_instancechannel tests/test_instancechannel.cpp)

	## desktop integration of a start without a package (AppImage): desktop file, file types, icon
	if (UNIX AND NOT APPLE)
		qtdmm_add_test(desktop_integration test_desktopintegration tests/test_desktopintegration.cpp)
		target_link_libraries(test_desktopintegration PRIVATE qtdmm_resources)
	endif()

	## profiles: QtDMMs with settings of their own, a new one from the default settings without the bench
	qtdmm_add_test(profiles test_profiles tests/test_profiles.cpp)

	## the meters of one process (DeviceSession): opened from My devices without a window, SCPI QTDMM:DEVice
	qtdmm_add_test(device_session test_devicesession tests/test_devicesession.cpp)

	## logic nodes: the common form, a node as a source of the session (triggered, inputs missing or old, bypass, loops)
	qtdmm_add_test(logic_node test_logicnode tests/test_logicnode.cpp)
	qtdmm_add_test(setpoint_node test_setpointnode tests/test_setpointnode.cpp)
	## the update check and its banner, on the feed of tools/make-update-feed.py
	qtdmm_add_test(update_check test_update tests/test_update.cpp "${TEST_DATA}/update")
	## Update and build for builds from the sources, on a git repository of its own
	qtdmm_add_test(source_build test_sourcebuild tests/test_sourcebuild.cpp "${CMAKE_COMMAND}")
	qtdmm_add_test(formula_node_dialog test_formulanodedlg tests/test_formulanodedlg.cpp)
	qtdmm_add_test(setpoint_node_dialog test_setpointnodedlg tests/test_setpointnodedlg.cpp)
	qtdmm_add_test(script_node_dialog test_scriptnodedlg tests/test_scriptnodedlg.cpp "${CMAKE_SOURCE_DIR}/tools/qtdmm-py/examples/nodes")
	qtdmm_add_test(legacy_nodes test_legacynodes tests/test_legacynodes.cpp)

	## the program itself, offscreen: a meter in the window and two with --also, read over SCPI TCP
	## (Unix only: the console and the end of a GUI process on Windows)
	if(NOT WIN32)
		qtdmm_add_test(process_e2e test_process_e2e tests/test_process_e2e.cpp $<TARGET_FILE:${PROJECT_NAME}>)
		target_link_libraries(test_process_e2e PRIVATE Qt6::Network)
		add_dependencies(test_process_e2e ${PROJECT_NAME})
		set_tests_properties(process_e2e PROPERTIES TIMEOUT 60)
	endif()

	## the assistant "Add device": pages per connection, models, name, Next, the
	## buttons that finish it; draws the device symbols (:/devices)
	qtdmm_add_test(add_device test_adddevice tests/test_adddevice.cpp)
	target_link_libraries(test_adddevice PRIVATE qtdmm_resources)

	## the pictures made from the templates and manufacturer-colors.json
	qtdmm_add_test(device_symbols test_devicesymbol tests/test_devicesymbol.cpp
	               "${CMAKE_SOURCE_DIR}/assets/devices/manufacturer-colors.json")
	target_link_libraries(test_devicesymbol PRIVATE qtdmm_resources)

	## the sidebar "Devices": My devices in order, the one in use, click, rename, when it is shown; Settings of an entry; the instances
	qtdmm_add_test(device_sidebar test_devicesidebar tests/test_devicesidebar.cpp)
	target_link_libraries(test_devicesidebar PRIVATE qtdmm_resources)   # the pictures, the makers' websites

	## the meter's keys under the display: which a meter has, what a click sends, the states
	qtdmm_add_test(control_bar test_controlbar tests/test_controlbar.cpp)

	## one meter's front: its LCD follows the meter of its value, keys only where the meter has them
	qtdmm_add_test(front_panel test_frontpanel tests/test_frontpanel.cpp)

	## the menu of a value: the LCD place on the meter's front panel, graph axis, analog meter, table
	qtdmm_add_test(value_menu test_valuemenu tests/test_valuemenu.cpp)

	## "Sources..." of a view: the open meters' values, several or one;
	## "Values..." of a front panel
	qtdmm_add_test(sources_dialog test_sourcesdlg tests/test_sourcesdlg.cpp)

	## the application's log and its window
	qtdmm_add_test(app_log test_applog tests/test_applog.cpp)

	## a meter's frames captured with what it showed, exported as spec vectors
	qtdmm_add_test(capture test_capture tests/test_capture.cpp)

	## the settings pages: keys through the pages, fields with their choice,
	## the recording length asked by Record
	qtdmm_add_test(settings_pages test_settingspages tests/test_settingspages.cpp)

	## the keys of the main window's commands and the page Keyboard
	qtdmm_add_test(shortcuts test_shortcuts tests/test_shortcuts.cpp)

	## the formula evaluator of calculated instances
	qtdmm_add_test(calc_expression test_calc tests/test_calc.cpp)

	## HID cable chips: report layouts and chip detection, no hardware needed
	qtdmm_add_test(hid_cable test_hid tests/test_hid.cpp "${TEST_DATA}/hid_cables.json")
	## HID reader: only its thread touches the hidapi handle (R32-01); the
	## test defines hid_* itself, which replaces a shared hidapi on ELF only
	if (UNIX AND NOT APPLE)
		qtdmm_add_test(hid_reader test_hidreader tests/test_hidreader.cpp)
	endif()

	## DMM connection state machine (Connecting/Connected/Timeout/Error/reconnect)
	## against a fake RFC 2217 server
	qtdmm_add_test(dmm_link_state test_dmm tests/test_dmm.cpp)

	## MeterController behind its SCPI server: what a command asks of the UI
	## runs after it, once (review R10-05)
	qtdmm_add_test(meter_controller test_metercontroller tests/test_metercontroller.cpp)

	## RFC 2217 client against a fake server: negotiation, telnet filtering, IAC escaping
	qtdmm_add_test(rfc2217_client test_rfc2217 tests/test_rfc2217.cpp)

	## USB-TMC framing without a device: headers, bTag, padding, answers in
	## several reads, without EOM, the late answer of an earlier question
	qtdmm_add_test(usbtmc_framing test_usbtmcframing tests/test_usbtmcframing.cpp)

	## Instrument port entries: VISA resource names and the short forms
	qtdmm_add_test(instrument_address test_instrumentaddress tests/test_instrumentaddress.cpp)

	## An instrument over a raw SCPI socket against one on localhost
	qtdmm_add_test(instrument_net test_instrumentnet tests/test_instrumentnet.cpp)

	## The VXI-11 client against QtDMM's own server and an awkward instrument
	qtdmm_add_test(instrument_vxi11 test_vxi11link tests/test_vxi11link.cpp)

	## The HiSLIP client against QtDMM's own server and an awkward instrument
	qtdmm_add_test(instrument_hislip test_hisliplink tests/test_hisliplink.cpp)

	## The SCPI terminal against an instrument on localhost: answers, order, silence, SYST:ERR?, the window and its history
	qtdmm_add_test(scpi_terminal_session test_scpiterminalsession tests/test_scpiterminalsession.cpp)
	target_link_libraries(test_scpiterminalsession PRIVATE qtdmm_resources)   # the command files

	## The terminal's command catalog: model keys, shipped and own files, short and long forms
	qtdmm_add_test(scpi_commands test_scpicommands tests/test_scpicommands.cpp)
	target_link_libraries(test_scpicommands PRIVATE qtdmm_resources)

	## USB-TMC transport against a pseudo terminal as the instrument: a question
	## and its answer, a command without one, an instrument that goes away
	if (CMAKE_SYSTEM_NAME STREQUAL "Linux")
		qtdmm_add_test(usbtmc test_usbtmc tests/test_usbtmc.cpp)
		target_link_libraries(test_usbtmc PRIVATE util)   # openpty()
	endif()

	## the recorder's CSV formats, without widgets
	qtdmm_add_test(recording_file test_recording tests/test_recording.cpp "${TEST_DATA}/graph")
	target_link_libraries(test_recording PRIVATE qtdmm_resources)   # the LabPlot templates
	qtdmm_add_test(labplot_live test_labplotlive tests/test_labplotlive.cpp)
	target_link_libraries(test_labplotlive PRIVATE qtdmm_resources)   # the LabPlot templates

	## the export dialog: formats, where to, the last choice
	qtdmm_add_test(export_dialog test_exportdlg tests/test_exportdlg.cpp)

	## the project basket: its folder, copies under free names
	qtdmm_add_test(basket test_basket tests/test_basket.cpp)

	## the phone's photos: HTTP server, token, QR code (the page is a resource)
	qtdmm_add_test(photo_server test_photoserver tests/test_photoserver.cpp)
	target_link_libraries(test_photoserver PRIVATE qtdmm_resources)

	## the web view: token, page, picture once per interval, status, viewers
	qtdmm_add_test(web_view test_webview tests/test_webview.cpp)
	target_link_libraries(test_webview PRIVATE qtdmm_resources)

	## the readings table model, without its widget
	qtdmm_add_test(reading_log test_readinglog tests/test_readinglog.cpp)

	## Victron Instant Readout: advertisement parsing, AES-CTR, the decoder
	qtdmm_add_test(victron_instant_readout test_victronble tests/test_victronble.cpp)

	## mDNS browsing for qtdmm-bridge announcements
	qtdmm_add_test(mdns_browse test_mdns tests/test_mdns.cpp
		"${TEST_DATA}/mdns" "${CMAKE_SOURCE_DIR}/tools/qtdmm-bridge")

	## scripts as processes of their own: environment, output, stop
	qtdmm_add_test(script_runner test_scriptrunner tests/test_scriptrunner.cpp "${CMAKE_SOURCE_DIR}/tools/qtdmm-py")
	set_tests_properties(script_runner PROPERTIES SKIP_RETURN_CODE 77)   # no python3
	## the script node: a Python process computes a logic node's values
	qtdmm_add_test(script_node test_scriptnode tests/test_scriptnode.cpp "${CMAKE_SOURCE_DIR}/tools/qtdmm-py")
	set_tests_properties(script_node PROPERTIES SKIP_RETURN_CODE 77)   # no python3
	## the script editor: indenting, comments, highlighter, saving, reading again, tracebacks
	qtdmm_add_test(script_editor test_scripteditor tests/test_scripteditor.cpp "${CMAKE_SOURCE_DIR}/tools/qtdmm-py")

	## SCPI server: command interpreter, TCP round trip, mDNS announcement
	qtdmm_add_test(scpi_server test_scpi tests/test_scpi.cpp)
	## another QtDMM as a device: MeterConnection reads a ScpiServer on localhost
	qtdmm_add_test(remote_instance test_qtdmm_remote tests/test_qtdmm_remote.cpp)

	## HiSLIP (VISA over LAN) in front of the SCPI interpreter, over TCP on localhost
	qtdmm_add_test(scpi_hislip test_hislip tests/test_hislip.cpp)

	## VXI-11 over TCP/UDP on localhost: own portmapper on a high port, links, locks,
	## limits, abort channel, and the registration with a (fake) system rpcbind
	qtdmm_add_test(scpi_vxi11 test_vxi11 tests/test_vxi11.cpp)

	## alarms: conditions, duration, hysteresis, acknowledge, JSON
	qtdmm_add_test(alarms test_alarm tests/test_alarm.cpp)
	## limit test (PASS/FAIL): limits, verdict, deviation, JSON
	qtdmm_add_test(limit_test test_limittest tests/test_limittest.cpp)
	## alarm sounds: once, N times, while raised, stopping; the built-in WAVs
	qtdmm_add_test(alarm_sound test_alarmsound tests/test_alarmsound.cpp)
	target_link_libraries(test_alarmsound PRIVATE qtdmm_resources)
	## the rules of every open meter: sounds, one banner, Acknowledge for all, the
	## front panel's colour, the window's rules moving into its entry
	qtdmm_add_test(alarm_service test_alarmservice tests/test_alarmservice.cpp)
	target_link_libraries(test_alarmservice PRIVATE qtdmm_resources)
	## a window switching between two of My devices takes over exactly the entry's keys
	qtdmm_add_test(switch_device test_switchdevice tests/test_switchdevice.cpp)
	target_link_libraries(test_switchdevice PRIVATE qtdmm_resources)

	## XLSX/ODS writer, read back with LibreOffice when installed
	qtdmm_add_test(spreadsheet test_spreadsheet tests/test_spreadsheet.cpp)

	## the min/max memory: kept across range changes, afresh on another port
	## (header only: nothing to link but QtCore)
	add_executable(test_minmax MACOSX_BUNDLE tests/test_minmax.cpp)
	target_include_directories(test_minmax PRIVATE src)
	target_link_libraries(test_minmax PRIVATE Qt6::Core)
	if (QTDMM_WARNING_FLAGS)
		target_compile_options(test_minmax PRIVATE ${QTDMM_WARNING_FLAGS})
	endif()
	add_test(NAME minmax_memory COMMAND test_minmax)

	## which value of which meter a view follows: text and JSON forms, matching
	## (header only: nothing to link but QtCore)
	add_executable(test_valueref MACOSX_BUNDLE tests/test_valueref.cpp)
	target_include_directories(test_valueref PRIVATE src)
	target_link_libraries(test_valueref PRIVATE Qt6::Core)
	if (QTDMM_WARNING_FLAGS)
		target_compile_options(test_valueref PRIVATE ${QTDMM_WARNING_FLAGS})
	endif()
	add_test(NAME value_ref COMMAND test_valueref)

	## the Poincaré plot's values: pairs, SD1/SD2, gaps, port changes
	qtdmm_add_test(poincare_series test_poincare tests/test_poincare.cpp)
	qtdmm_add_test(plot_axis test_plotaxis tests/test_plotaxis.cpp)

	## the heatmap: cells averaged, no-data colour, hold, colour scale, clear
	qtdmm_add_test(heatmap test_heatmap tests/test_heatmap.cpp)
	qtdmm_add_test(qcp_xy test_qcpxy tests/test_qcpxy.cpp)
	qtdmm_add_test(qcp_local test_qcplocal tests/test_qcplocal.cpp)
	qtdmm_add_test(histogram test_histogram tests/test_histogram.cpp)

	## the thinning of a series for drawing: buckets, minimum/maximum, gaps
	qtdmm_add_test(series_decimator test_seriesdecimator tests/test_seriesdecimator.cpp)

	## the graph on QCustomPlot: the curve against the store, gaps, axes, hold, scrolling, zoom, files
	qtdmm_add_test(graph test_graph tests/test_graph.cpp "${TEST_DATA}/graph")

	## the drawing clock of the views: wanted, off, slower when ticks cost too much
	qtdmm_add_test(frame_clock test_frameclock tests/test_frameclock.cpp)

	## "My devices": the meter keys, devices.conf, the stable port name
	qtdmm_add_test(device_library test_devicelibrary tests/test_devicelibrary.cpp)

	## workspace files: version 2 (JSON) and 1 (ini), refused ones, unknown keys kept
	qtdmm_add_test(workspace_file test_workspacefile tests/test_workspacefile.cpp)

	## the workspaces used last: newest first, once each, shared through a file
	qtdmm_add_test(recent_files test_recentfiles tests/test_recentfiles.cpp)

	## "Find device": families, adapters, access check, udev rules; nothing is opened
	qtdmm_add_test(device_discovery test_discovery tests/test_discovery.cpp "${CMAKE_SOURCE_DIR}")

	## symbol sets: under "System" QtDMM's own symbols from the plain set
	qtdmm_add_test(icon_sets test_icons tests/test_icons.cpp)
	target_link_libraries(test_icons PRIVATE qtdmm_resources)

	## generated documents must match their sources (device table from the
	## decoders, README from docs/)
	find_package(Python3 COMPONENTS Interpreter)

	if (Python3_Interpreter_FOUND)
		add_test(NAME docs_generated COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/tests/generate_docs.py" --check)
		## the decoder fixtures must match their protocol specs (tests/generate_fixtures.py,
		## docs/protocols/spec/*.yaml): a spec changed without regenerating fails here.
		## Needs PyYAML; where it is missing the test is left out
		execute_process(COMMAND ${Python3_EXECUTABLE} -c "import yaml" RESULT_VARIABLE _qtdmm_no_yaml OUTPUT_QUIET ERROR_QUIET)
		if (_qtdmm_no_yaml EQUAL 0)
			add_test(NAME fixtures_generated COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/tests/generate_fixtures.py" --check)
		else()
			message(STATUS "PyYAML not found - test fixtures_generated left out")
		endif()
		## the converter for TestController's device files (tools/testcontroller2qtdmm.py); scpi_description reads what it makes
		add_test(NAME testcontroller_converter COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/tests/test_testcontroller.py")
		## latest.json for the update check, from GitHub's release list (tools/make-update-feed.py)
		add_test(NAME update_feed COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/tests/test_update_feed.py")

		## the network bridge (tools/qtdmm-bridge) has its own unittest suite, no pyserial needed
		if (Python3_VERSION VERSION_GREATER_EQUAL 3.11)
			add_test(NAME qtdmm_bridge COMMAND ${Python3_EXECUTABLE} -m unittest discover -s tests WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/tools/qtdmm-bridge")
		endif()
		## the Python package for scripts (tools/qtdmm-py) and its examples, against a stand-in server
		if (Python3_VERSION VERSION_GREATER_EQUAL 3.9)
			add_test(NAME python_client COMMAND ${Python3_EXECUTABLE} -m unittest discover -s tests WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/tools/qtdmm-py")
		endif()
	endif()

	## the version scheme YY.N[.P][-rcK]: tags and dev builds -> version strings
	add_test(NAME version_scheme COMMAND ${CMAKE_COMMAND} -P "${CMAKE_SOURCE_DIR}/tests/test_version.cmake")

	## desktop entry and AppStream metadata, when the validators are installed
	## (desktop-file-utils, appstream); no network: screenshot URLs aren't fetched
	find_program(DESKTOP_FILE_VALIDATE desktop-file-validate)
	if (DESKTOP_FILE_VALIDATE)
		add_test(NAME desktop_entry COMMAND ${DESKTOP_FILE_VALIDATE} "${CMAKE_SOURCE_DIR}/assets/io.github.qtdmm.qtdmm.desktop")
	endif()

	find_program(APPSTREAMCLI appstreamcli)
	if (APPSTREAMCLI)
		add_test(NAME appstream_metadata COMMAND ${APPSTREAMCLI} validate --no-net "${CMAKE_SOURCE_DIR}/assets/appimage/qtdmm.appdata.xml")
	endif()

	## Alt letters used twice in a menu or among the widgets shown together
	## (and doubled keys), in the real program in every language: it starts
	## offscreen with a config of its own (it writes one, a missing one would
	## greet with a dialog), checks and quits. The locale comes from LANG only
	## on Linux and the BSDs; elsewhere this checks the system language. A
	## dialog waiting for a click must not hold CI: a timeout.
	foreach(lang en_US de_DE es_ES fr_FR pl_PL)
		set(_dir "${CMAKE_BINARY_DIR}/mnemonics/${lang}")
		file(MAKE_DIRECTORY "${_dir}")
		add_test(NAME mnemonics_${lang} COMMAND ${PROJECT_NAME} --check-mnemonics --config-dir "${_dir}" --config-id check)
		set_tests_properties(mnemonics_${lang} PROPERTIES TIMEOUT 120 ENVIRONMENT
			"QT_FORCE_STDERR_LOGGING=1;QT_LOGGING_TO_CONSOLE=1;QT_QPA_PLATFORM=offscreen;LANG=${lang}.UTF-8;LC_ALL=${lang}.UTF-8;LANGUAGE=")
	endforeach()

	## the tests report through qWarning()/qInfo(); on Windows Qt sends those
	## to the debugger instead of stderr unless told otherwise, and ctest's
	## --output-on-failure would show nothing. Last, so it reaches every test
	## (the ones added after it said nothing on Windows); a test with an
	## environment of its own keeps it
	get_property(ALL_TESTS DIRECTORY PROPERTY TESTS)
	foreach(_test ${ALL_TESTS})
		get_test_property(${_test} ENVIRONMENT _env)
		if (NOT _env)
			set_tests_properties(${_test} PROPERTIES ENVIRONMENT "QT_FORCE_STDERR_LOGGING=1;QT_LOGGING_TO_CONSOLE=1;PYTHONDONTWRITEBYTECODE=1")
		endif()
	endforeach()

endif()
