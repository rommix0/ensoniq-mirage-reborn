#pragma once
#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

namespace mirage::os {

struct ProcessResult {
  int exitCode = 0;
  bool timedOut = false;
  std::string output;  // stdout and stderr, first 64 KB
};

// Runs `exe` with `args` (UTF-8) in `cwd`, without a shell or a window. After
// `limit` the program and whatever it started are killed. Throws
// std::runtime_error if it cannot be started.
ProcessResult runProcess(const std::filesystem::path& exe, const std::vector<std::string>& args,
                         const std::filesystem::path& cwd, std::chrono::milliseconds limit);

// `name` (without .exe) in this program's own folder, else on the PATH, else empty.
std::filesystem::path findProgram(const std::string& name);

}  // namespace mirage::os
