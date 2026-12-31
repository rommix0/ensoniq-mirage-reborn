#pragma once
#include <cstdint>
#include <filesystem>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The parts an OS is built from (docs/os-builder.md): module headers, the OS
// folder and project files. All text is UTF-8.
namespace mirage::os {

struct BuildError : std::runtime_error {  // what() is fit to show the user
  BuildError(std::string f, const std::string& message)
      : std::runtime_error(message), file(std::move(f)) {}
  std::string file;  // the file at fault relative to the OS folder, or empty
};

enum class Hook : uint8_t { Init, Tick, NoteOn, NoteOff, Control, Voice, Pitch, Filter, Volume, Key };
inline constexpr int kHookCount = 10;
const char* hookName(Hook);  // "INIT", "NOTE_ON", ...

struct Option {
  std::string symbol, label;
  int min = 0, max = 0, value = 0;  // value: the default
};
struct Module {
  std::string id, name, about;  // id: file name without .asm
  std::vector<Option> options;
  std::vector<std::pair<Hook, std::string>> hooks;  // hook and the routine it calls
  std::vector<std::string> needs, conflicts;        // ids
};
struct OsSource {
  std::filesystem::path dir;
  std::vector<Option> settings;  // core.asm's options
  std::vector<Module> modules;   // sorted by id
};
struct Project {
  std::string show = "--";           // start-up display, two characters
  std::vector<std::string> modules;  // ids, in assembly and calling order
  std::map<std::string, int> values;
};

// All of these throw BuildError.
Module parseModule(const std::string& id, std::string_view text);
OsSource loadSource(const std::filesystem::path& dir);
Project parseProject(std::string_view text);
void checkProject(const OsSource&, const Project&);

std::string formatProject(const Project&);
int glyphIndex(char c);  // the boot ROM font's index, or -1

}  // namespace mirage::os
