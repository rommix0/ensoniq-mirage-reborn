# JUCE-free host-side support: queues, MIDI parsing, panel layout, ROM identity,
# RealtimeHost (the Machine on the audio thread) and DiskSession (disk files).
# Linked by the unit tests and by the JUCE app.
add_library(mirage_host STATIC
  src/midi_byte_parser.cpp
  src/midi_in_feeder.cpp
  src/panel_layout.cpp
  src/boot_rom.cpp
  src/realtime_host.cpp
  src/disk_session.cpp
)
target_include_directories(mirage_host PUBLIC include)

# The built-in boot ROM's bytes, as the initialiser list src/boot_rom.cpp includes.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${MIRAGE_BUILT_IN_ROM}")
file(READ "${MIRAGE_BUILT_IN_ROM}" rom_hex HEX)
string(REGEX REPLACE "(..)" "0x\\1," rom_hex "${rom_hex}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/boot_rom_data.inc" CONTENT "${rom_hex}\n")
target_include_directories(mirage_host PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(mirage_host PUBLIC mirage_engine)
