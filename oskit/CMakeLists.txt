# Builds a Mirage OS from a folder of 6809 modules and a project file
# (docs/os-builder.md). JUCE-free; used by mirage_cli and the unit tests.
add_library(mirage_oskit STATIC
  src/os_source.cpp
  src/os_build.cpp
  src/os_disk.cpp
  src/run_process.cpp
)
target_include_directories(mirage_oskit PUBLIC include)
target_link_libraries(mirage_oskit PUBLIC mirage_engine)
