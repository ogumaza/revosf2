# SPDX-License-Identifier: MIT

# The helpers of the scripts that run revosf2 in script mode and check what it does. The script that includes this file
# sets REVOSF2, the program, TITLE, the input, and OUTPUT, the folder for the runs. With BESIDE or TWICE, `beside` is
# the folder that revosf2 writes beside the title.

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
