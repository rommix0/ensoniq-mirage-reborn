# mirage_cli build-os, end to end: build the toy OS, boot it, refuse to overwrite the disk the
# sounds come from or the project file, build on that disk into a new file, report a bad setting.
#   cmake -DCLI=<exe> -DSOURCE=<toy OS folder> -DASM=<asm6809> -DDIR=<scratch dir>
#         -P cli_build_os.cmake
if(NOT EXISTS "${ASM}")
  message("SKIP: missing asset ${ASM}")
  return()
endif()
file(MAKE_DIRECTORY "${DIR}/sub")
file(REMOVE "${DIR}/a.img" "${DIR}/b.EDM")
file(WRITE "${DIR}/bad.txt" "modules = octave\nOCT_SHIFT = 9\n")
file(WRITE "${DIR}/my.txt" "modules = octave\n")

# Runs the CLI and requires an exit code and a regex on "stdout stderr" (line breaks as "/").
function(cli rc regex)
  execute_process(COMMAND "${CLI}" ${ARGN} RESULT_VARIABLE got OUTPUT_VARIABLE out
                  ERROR_VARIABLE err)
  string(REGEX REPLACE "\r?\n" "/" text "${out} ${err}")
  if(NOT got STREQUAL rc OR NOT text MATCHES "${regex}")
    message(FATAL_ERROR "${ARGN}\nexpected ${rc} and ${regex}\ngot ${got}: ${text}")
  endif()
endfunction()
set(build build-os "${SOURCE}/both.txt" --source "${SOURCE}" --asm "${ASM}")

cli(0 "^os: [0-9]+ bytes, [0-9]+ free/wrote .*a.img/ $" ${build} --out "${DIR}/a.img")
file(SIZE "${DIR}/a.img" size)
if(NOT size EQUAL 450560)
  message(FATAL_ERROR "a.img has ${size} bytes")
endif()
cli(0 "illegal: 0/" run --disk "${DIR}/a.img" --seconds 7)

file(SHA1 "${DIR}/a.img" before)
cli(1 "would overwrite the disk the sounds come from" ${build}
    --sounds-from "${DIR}/a.img" --out "${DIR}/sub/../a.img")
cli(0 "wrote .*b.EDM" ${build} --sounds-from "${DIR}/a.img" --out "${DIR}/b.EDM")
file(SHA1 "${DIR}/a.img" after)
if(NOT before STREQUAL after)
  message(FATAL_ERROR "the disk the sounds come from was changed")
endif()
file(READ "${DIR}/b.EDM" head LIMIT 13 HEX)
if(NOT head STREQUAL "0d0a4d6972616765204469736b")
  message(FATAL_ERROR "b.EDM is not a Giebler image: ${head}")
endif()

# An existing file is replaced only if it is a disk image.
foreach(mine my.txt mine.asm)
  file(WRITE "${DIR}/${mine}" "modules = octave\n")
  cli(1 "${mine} already exists and is not a disk image" build-os "${DIR}/my.txt"
      --source "${SOURCE}" --asm "${ASM}" --out "${DIR}/sub/../${mine}")
  file(READ "${DIR}/${mine}" text)
  if(NOT text STREQUAL "modules = octave\n")
    message(FATAL_ERROR "${mine} was overwritten")
  endif()
endforeach()
cli(0 "wrote .*a.img" ${build} --out "${DIR}/a.img")
cli(1 "bad.txt: Octaves .OCT_SHIFT. is 9; it must be in 0..2" build-os "${DIR}/bad.txt"
    --source "${SOURCE}" --asm "${ASM}" --out "${DIR}/c.img")
message("ok")
