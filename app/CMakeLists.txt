cmake_minimum_required(VERSION 3.21)
project(AudioStreamer VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.8 REQUIRED COMPONENTS Quick QuickControls2 Multimedia Test)
qt_standard_project_setup(REQUIRES 6.8)

set(QML_FILES
  qml/Main.qml qml/HomePage.qml qml/MicPage.qml qml/BeamPage.qml qml/SettingsPage.qml qml/SoundPage.qml qml/FunPage.qml qml/EqualiserPage.qml qml/PresetsPage.qml
  qml/Card.qml qml/Chip.qml qml/ModeChips.qml qml/LabeledSlider.qml qml/LevelMeter.qml
  qml/NavButton.qml qml/Toggle.qml qml/SoundButton.qml qml/PresetButton.qml qml/Theme.qml qml/Voices.qml)
foreach(f ${QML_FILES})
  get_filename_component(name ${f} NAME)
  set_source_files_properties(${f} PROPERTIES QT_RESOURCE_ALIAS ${name})
endforeach()
set_source_files_properties(qml/Theme.qml qml/Voices.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_library(streamer STATIC)
qt_add_qml_module(streamer
  URI Streamer
  QML_FILES ${QML_FILES}
  SOURCES
    src/audioengine.cpp src/audioengine.h
    src/beampattern.cpp src/beampattern.h
    src/board.cpp src/board.h
    src/eqcurve.cpp src/eqcurve.h
    src/hidlink.h src/miccapture.h
    src/signalview.cpp src/signalview.h
    src/speaker.h
    src/spscring.h)
target_include_directories(streamer PUBLIC src ../firmware/src) # beam_table.h, equaliser.h
target_link_libraries(streamer PUBLIC Qt6::Quick Qt6::QuickControls2 Qt6::Multimedia)

option(PORTABLE_AUDIO "On Windows: use the sound code for Linux, to test it" OFF)
if(WIN32)
  target_sources(streamer PRIVATE src/hidlink_windows.cpp)
  target_compile_definitions(streamer PUBLIC NOMINMAX UNICODE _UNICODE)
  target_link_libraries(streamer PRIVATE hid setupapi ole32 avrt)
else()
  target_sources(streamer PRIVATE src/hidlink_linux.cpp)
endif()
if(WIN32 AND NOT PORTABLE_AUDIO)
  target_sources(streamer PRIVATE src/endpoint.cpp src/endpoint.h src/miccapture_windows.cpp src/speaker_windows.cpp)
else()
  target_sources(streamer PRIVATE src/miccapture_qt.cpp src/speaker_pactl.cpp)
  target_compile_definitions(streamer PRIVATE STREAMER_PORTABLE_AUDIO)
endif()
if(MSVC)
  target_compile_options(streamer PRIVATE /W4 /wd4702) # 4702: from Qt headers
else()
  target_compile_options(streamer PRIVATE -Wall -Wextra)
endif()

qt_add_executable(AudioStreamer WIN32 src/main.cpp)
target_link_libraries(AudioStreamer PRIVATE streamer streamerplugin)

qt_add_executable(ui_test tests/ui_test.cpp)
target_link_libraries(ui_test PRIVATE streamer streamerplugin Qt6::Test)
