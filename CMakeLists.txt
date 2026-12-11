# SPDX-License-Identifier: MIT

cmake_minimum_required(VERSION 3.20)
# The version is revosf2 --version's, and the one in the file properties of the Windows program and the Info.plist of
# the macOS app. A release changes it here and adds its notes in docs/release-notes/.
project(revosf2 VERSION 1.9.0 LANGUAGES CXX)

# seqlib writes the MIDI and SoundFont files. xsflib contains the code that the converters share with the PSF players.
# ntdlib contains the Nintendo formats and sequence_export, the conversion of their sequences. All three are submodules.
# xsflib's XsflibProject.cmake sets the C++ standard, a release build by default, the static C runtime and the compiler
# options that keep the output the same on every platform. Among them, -ffp-contract=off keeps NW4R SND's
# single-precision arithmetic without fused multiply-adds, and so the game's rounding. seqlib comes first: ntdlib's
# sequence_export uses it. ntdlib builds on xsflib and comes last.
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/externals/xsflib/CMakeLists.txt")
  message(FATAL_ERROR "externals/xsflib is missing. Run: git submodule update --init")
endif()
include(externals/xsflib/cmake/XsflibProject.cmake)
xsflib_project(WARNINGS_ON_EVERY_TARGET)
set(NTDLIB_SEQUENCE_EXPORT ON)
xsflib_add_libraries(seqlib xsflib ntdlib)

# ntdlib's disc library reads games: disc images, extracted discs and WiiWare titles, and the CPK archives in them. It
# requires no other library. xsflib's rip library returns a game's path, its first bytes and the name of its output
# folder. It also names each archive's folder in the game's output folder. ntdlib's sequence_export_jaudio converts the
# games that play their sound with JAudio, and sequence_export_dse the WiiWare titles that play their music on SSD.
add_library(revosf2_core STATIC src/games.cpp src/profiles.cpp src/snd_build.cpp)
target_include_directories(revosf2_core PUBLIC src)
target_link_libraries(revosf2_core PUBLIC ntdlib::disc ntdlib::rsar ntdlib::sequence_export ntdlib::sequence_export_rvl
                                          xsflib::common xsflib::rip)

add_executable(revosf2 src/main.cpp)
target_link_libraries(revosf2 PRIVATE revosf2_core ntdlib::sequence_export_dse ntdlib::sequence_export_jaudio xsflib::rip)
xsflib_add_version(revosf2 VERSION ${PROJECT_VERSION} DEFINE REVOSF2_VERSION
                   DESCRIPTION "Nintendo Wii sound archive converter" PRODUCT revosf2
                   COPYRIGHT "Copyright (c) 2026 the revosf2 authors. MIT licence.")

# Windows: UTF-8 as the code page. An archive or a folder whose name the system's code page can't represent then opens.
xsflib_add_utf8_manifest(revosf2)

# Finder cannot drop files onto a command-line executable. Package it in a macOS droplet app, with the version in its
# Info.plist.
xsflib_add_droplet_tool(revosf2 APP_NAME Revosf2 VERSION ${PROJECT_VERSION}
                        DESCRIPTION "Drop Wii sound archives (.brsar) or JAudio start-up archives (.baa or .aaf) here to convert them to MIDI, SoundFont and SFZ. Output goes in a folder beside each archive."
                        PROMPT "Choose Wii sound archives (.brsar) or JAudio start-up archives (.baa or .aaf) to convert:" TRUNCATED)

include(CTest)
if(BUILD_TESTING)
  # The program reports its version, and it rejects --var 32=1. -DREVOSF2_TEST_ARCHIVE=path/to/archive.brsar also
  # converts and checks every sequence of an archive with tests/revosf2_test.cpp. revosf2_test --jaudio writes a Wii
  # game that plays its music with JAudio: its start-up archive with its other sound files in jaudio/archive, and the
  # same files in an extracted disc in jaudio/disc. revosf2 converts the start-up archive (revosf2_jaudio_archive).
  xsflib_add_converter_tests(revosf2 EXTENSION .brsar VERSION ${PROJECT_VERSION}
                             LIBRARIES revosf2_core ntdlib::flipper ntdlib::testing
                             GENERATED_FILES jaudio GENERATED_ARCHIVE archive/test.baa)
  add_test(NAME revosf2_units COMMAND revosf2_test)

  # It rejects a --dol file without AX's microcode, before it converts anything.
  add_test(NAME revosf2_dol_check COMMAND revosf2 --dol "${PROJECT_SOURCE_DIR}/LICENSE" missing.brsar)
  set_tests_properties(revosf2_dol_check PROPERTIES PASS_REGULAR_EXPRESSION "holds no AX microcode")

  # It rejects a weather and a museum arrangement that Animal Crossing: City Folk doesn't have.
  add_test(NAME revosf2_weather_check COMMAND revosf2 --weather hail missing.brsar)
  add_test(NAME revosf2_museum_check COMMAND revosf2 --museum 0 missing.brsar)
  set_tests_properties(revosf2_weather_check PROPERTIES
                       PASS_REGULAR_EXPRESSION "--weather requires fine, rain or snow, not hail")
  set_tests_properties(revosf2_museum_check PROPERTIES PASS_REGULAR_EXPRESSION "--museum 0 is out of range")

  # The messages that fail a conversion: a file that revosf2 can't read, or a count of failures.
  set(revosf2_fails "can't read| [1-9][0-9]* failed")

  # It also converts the JAudio game from the extracted disc, which contains the game's sound files and no sound
  # archive. ctest ignores the exit code of a test with a pass expression. The conversion therefore also fails if
  # revosf2 reports a failure.
  add_test(NAME revosf2_jaudio_game COMMAND revosf2 ./disc/. WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/jaudio)
  set_tests_properties(revosf2_jaudio_game PROPERTIES FIXTURES_REQUIRED revosf2_jaudio
                       PASS_REGULAR_EXPRESSION "test\\.baa: 1 sequences -> [^\n]*jaudio.disc_revosf2.test"
                       FAIL_REGULAR_EXPRESSION "${revosf2_fails}")

  # revosf2_test --ssd-title writes a WiiWare title that has both a song on SSD and a sound archive. The script runs
  # revosf2 on the title, and checks the folders, the reports and the exit status.
  set(revosf2_ssd_title ${CMAKE_CURRENT_BINARY_DIR}/ssd-title)
  add_test(NAME revosf2_ssd_title_files COMMAND revosf2_test --ssd-title ${revosf2_ssd_title}/title)
  add_test(NAME revosf2_ssd_title
           COMMAND ${CMAKE_COMMAND} -DREVOSF2=$<TARGET_FILE:revosf2> -DTITLE=${revosf2_ssd_title}/title
                   -DOUTPUT=${revosf2_ssd_title}/output -P ${PROJECT_SOURCE_DIR}/tests/ssd_title_test.cmake)
  set_tests_properties(revosf2_ssd_title_files PROPERTIES FIXTURES_SETUP revosf2_ssd_title)
  set_tests_properties(revosf2_ssd_title PROPERTIES FIXTURES_REQUIRED revosf2_ssd_title)

  # Load local_tests.cmake from each immediate subdirectory to register tests that use locally supplied files.
  xsflib_include_local_tests()
endif()
