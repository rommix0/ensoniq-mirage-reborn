#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "mirage/os_source.h"

namespace mirage::os {

inline constexpr int kOsBytes = 15872;  // $8000-$BDFF, loaded by the boot ROM

struct BuildResult {
  std::vector<uint8_t> ram;          // kOsBytes, from $8000, zero-padded
  int codeBytes = 0, freeBytes = 0;  // up to `codeend`, and from there to $BDFF
};

// gen.inc: option values, start-up display and hook macros. The project must
// have passed checkProject.
std::string generateInclude(const OsSource&, const Project&);

// Assembles the project with asm6809 in a temporary folder. Throws BuildError
// for a mistake in the project or the source, std::runtime_error if the
// assembler cannot be run.
BuildResult buildOs(const OsSource&, const Project&, const std::filesystem::path& assembler);

// asm6809 in this program's own folder, else on the PATH, else empty.
std::filesystem::path findAssembler();

}  // namespace mirage::os
