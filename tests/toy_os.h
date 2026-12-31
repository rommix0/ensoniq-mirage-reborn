#pragma once
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "mirage/os_build.h"

// The toy OS of tests/fixtures/toy_os, and a scratch copy of it to break.
inline const std::filesystem::path kToyOs = MIRAGE_TOY_OS;
inline const std::filesystem::path kAssembler = MIRAGE_ASM6809;

inline mirage::os::BuildResult buildToy(const std::string& modules,
                                        const std::filesystem::path& dir = kToyOs) {
  return mirage::os::buildOs(mirage::os::loadSource(dir),
                             mirage::os::parseProject("show = n1\nmodules = " + modules + "\n"),
                             kAssembler);
}

class ToyCopy {
 public:
  // `name` is the folder's own name, inside a unique scratch folder.
  explicit ToyCopy(const std::filesystem::path& name = "toy") {
    static std::atomic<int> count{0};
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    root_ = std::filesystem::temp_directory_path() /
            ("mirage_toy_" + std::to_string(stamp) + "_" + std::to_string(++count));
    std::filesystem::create_directories(root_);
    dir = root_ / name;
    std::filesystem::copy(kToyOs, dir, std::filesystem::copy_options::recursive);
  }
  ~ToyCopy() {
    std::error_code ec;
    std::filesystem::remove_all(root_, ec);
  }
  ToyCopy(const ToyCopy&) = delete;
  ToyCopy& operator=(const ToyCopy&) = delete;

  void replace(const std::string& file, const std::string& from, const std::string& to) const {
    std::ifstream in(dir / file, std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    in.close();
    const auto at = text.find(from);
    if (at == text.npos) throw std::runtime_error("toy OS: no \"" + from + "\" in " + file);
    text.replace(at, from.size(), to);
    write(file, text);
  }
  void write(const std::string& file, const std::string& text) const {
    std::ofstream(dir / file, std::ios::binary) << text;
  }

  std::filesystem::path dir;

 private:
  std::filesystem::path root_;
};
