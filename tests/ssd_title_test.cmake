# SPDX-License-Identifier: MIT

# Checks how revosf2 converts a title that has both songs on SSD and a sound archive, in script mode:
#
#     cmake -DREVOSF2=<revosf2> -DTITLE=<folder> -DOUTPUT=<folder> -P ssd_title_test.cmake
#
# TITLE is the title that `revosf2_test --ssd-title` writes. Its song and its sound archive both give the output folder
# "bgm". The script runs revosf2 on the title and checks the files, the reports and the exit status: the songs' folder
# takes another name than the archive's, a blank line separates their reports, the list gives the archive's name, and a
# failure of the songs or of the archive alone gives exit status 1. Without --output, the files go in a folder beside
# the title. A title given twice doesn't convert over its files. The script writes to OUTPUT and to that folder.
cmake_minimum_required(VERSION 3.20)

cmake_path(GET TITLE FILENAME title)
set(beside "${TITLE}_revosf2")
file(REMOVE_RECURSE "${OUTPUT}" "${beside}")

# Fails the test when `actual` isn't `expected`.
function(revosf2_expect what actual expected)
  if(NOT actual STREQUAL expected)
    message(SEND_ERROR "${what}: expected\n${expected}\ngot\n${actual}")
  endif()
endfunction()

# Runs revosf2 with the arguments after `run` on the title, writing to the folder `run` of OUTPUT. With BESIDE, revosf2
# gets no --output and writes beside the title. With TWICE, it gets the title twice, also without --output, which
# accepts one input only. Sets `${run}_status`, `${run}_out` (stdout), `${run}_errors` (stderr) and `${run}_files`, the
# MIDI files that it writes, by their paths in the folder.
function(revosf2_run run)
  cmake_parse_arguments(PARSE_ARGV 1 arg "BESIDE;TWICE" "" "")
  set(folder "${OUTPUT}/${run}")
  set(arguments ${arg_UNPARSED_ARGUMENTS} -o "${folder}")
  if(arg_BESIDE OR arg_TWICE)
    set(folder "${beside}")
    set(arguments ${arg_UNPARSED_ARGUMENTS})
  endif()
  if(arg_TWICE)
    list(APPEND arguments "${TITLE}")
  endif()

  execute_process(COMMAND "${REVOSF2}" ${arguments} "${TITLE}"
                  RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE errors)
  string(REPLACE "\r" "" out "${out}")
  message("revosf2 ${ARGN}: exit status ${status}\n${out}${errors}")

  file(GLOB_RECURSE files RELATIVE "${folder}" "${folder}/*.mid")
  list(SORT files)
  set(${run}_status "${status}" PARENT_SCOPE)
  set(${run}_out "${out}" PARENT_SCOPE)
  set(${run}_errors "${errors}" PARENT_SCOPE)
  set(${run}_files "${files}" PARENT_SCOPE)
endfunction()

# The whole title: a folder for the archive and another for the songs, and a blank line between their reports, with
# the songs' report first.
revosf2_run(whole)
revosf2_expect("the exit status of a conversion" "${whole_status}" 0)
revosf2_expect("the files of a conversion" "${whole_files}" "bgm/SEQ_TEST.mid;bgm_2/song.mid")
set(songs_report "${title}/sound/bgm: 1 sequences -> [^\n]*bgm_2\n([^\n]+\n)+")
set(archive_report "bgm\\.brsar: 1 sequences -> [^\n]*bgm\n([^\n]+\n)+")
if(NOT whole_out MATCHES "^${songs_report}\n${archive_report}$")
  message(SEND_ERROR "The reports aren't the songs' and the archive's with a blank line between them:\n${whole_out}")
endif()

# The list: the same blank line, and the archive's name before its sequences.
revosf2_run(list --list)
revosf2_expect("the exit status of a list" "${list_status}" 0)
revosf2_expect("the list" "${list_out}" "${title}/sound/bgm:\n  song\n\nbgm.brsar:\n  SEQ_TEST\n")
revosf2_expect("the files of a list" "${list_files}" "")

# No report, and so no blank line, with --quiet.
revosf2_run(quiet --quiet)
revosf2_expect("the exit status with --quiet" "${quiet_status}" 0)
revosf2_expect("the reports with --quiet" "${quiet_out}" "")
revosf2_expect("the files with --quiet" "${quiet_files}" "bgm/SEQ_TEST.mid;bgm_2/song.mid")

# The songs alone, and the archive alone: the other has nothing to convert, which is a failure.
revosf2_run(songs --only "^song$")
revosf2_expect("the exit status of the songs alone" "${songs_status}" 1)
revosf2_expect("the files of the songs alone" "${songs_files}" "bgm_2/song.mid")
revosf2_run(archive --only "^SEQ_TEST$")
revosf2_expect("the exit status of the archive alone" "${archive_status}" 1)
revosf2_expect("the files of the archive alone" "${archive_files}" "bgm/SEQ_TEST.mid")

# Without --output: the folder beside the title.
revosf2_run(default BESIDE --quiet)
revosf2_expect("the exit status without --output" "${default_status}" 0)
revosf2_expect("the files without --output" "${default_files}" "bgm/SEQ_TEST.mid;bgm_2/song.mid")

# The title twice: the second conversion stops at the songs' folder, which the first one wrote.
revosf2_run(twice TWICE)
revosf2_expect("the exit status of a title given twice" "${twice_status}" 1)
if(NOT twice_errors MATCHES "not converted: output would overwrite files from ${title} in [^\n]*bgm_2")
  message(SEND_ERROR "The second conversion doesn't stop at the songs' folder:\n${twice_errors}")
endif()
if(NOT twice_out MATCHES "^${songs_report}\n${archive_report}\n?$")
  message(SEND_ERROR "The reports of a title given twice aren't those of one conversion:\n${twice_out}")
endif()
