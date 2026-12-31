#include "mirage/os_build.h"

#include <cctype>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <optional>
#include <random>
#include <regex>
#include <sstream>

#include "run_process.h"

namespace mirage::os {
namespace {

constexpr int kBase = 0x8000, kCodeLimit = kBase + kOsBytes, kVariableLimit = 0xBF00;
constexpr std::chrono::seconds kTimeLimit{20};

class TempFolder {
 public:
  TempFolder() {
    std::random_device random;
    do {
      char name[32];
      std::snprintf(name, sizeof name, "mirage-os-%08x", unsigned(random()));
      path = std::filesystem::temp_directory_path() / name;
    } while (!std::filesystem::create_directory(path));
  }
  ~TempFolder() {
    std::error_code ec;
    std::filesystem::remove_all(path, ec);
  }
  TempFolder(const TempFolder&) = delete;
  TempFolder& operator=(const TempFolder&) = delete;
  std::filesystem::path path;
};

std::string readAll(const std::filesystem::path& path) {
  std::ifstream f(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

// The assembler's own words, plus the source line it points at.
BuildError assemblerError(const std::filesystem::path& dir, std::string output) {
  while (!output.empty() && std::isspace(static_cast<unsigned char>(output.back())))
    output.pop_back();
  if (output.size() > 2000) output.resize(2000);
  static const std::regex place(R"(((?:modules/)?[a-z0-9_]+\.(?:asm|inc)):(\d{1,6}))");
  std::smatch m;
  if (!std::regex_search(output, m, place))
    return {"", output.empty() ? "the assembler failed without a message" : output};
  const std::string file = m[1];
  std::istringstream text(readAll(dir / file));
  std::string line;
  for (int n = std::stoi(m[2]); n > 0 && std::getline(text, line); --n) {
  }
  if (const auto a = line.find_first_not_of(" \t\r"); a != line.npos)
    output += "\n  " + line.substr(a, line.find_last_not_of(" \t\r") - a + 1);
  return {file, output};
}

// The value of `name` in asm6809's symbol file: name TAB equ TAB decimal.
std::optional<int> symbol(const std::string& symbols, const std::string& name) {
  std::istringstream in(symbols);
  std::string label, equ;
  int value;
  while (in >> label >> equ >> value)
    if (label == name) return value;
  return std::nullopt;
}

}  // namespace

std::string generateInclude(const OsSource& source, const Project& project) {
  std::string out = "; Generated from the project file.\n";
  const auto equ = [&](const std::string& name, int value) {
    out += name + " EQU " + std::to_string(value) + "\n";
  };
  const auto options = [&](const std::vector<Option>& list) {
    for (const Option& o : list) {
      const auto v = project.values.find(o.symbol);
      equ(o.symbol, v == project.values.end() ? o.value : v->second);
    }
  };
  equ("SHOW_LEFT", glyphIndex(project.show.at(0)));
  equ("SHOW_RIGHT", glyphIndex(project.show.at(1)));
  options(source.settings);
  std::string calls[kHookCount];
  for (const std::string& id : project.modules)
    for (const Module& m : source.modules) {
      if (m.id != id) continue;
      options(m.options);
      for (const auto& [hook, routine] : m.hooks) calls[size_t(hook)] += " JSR " + routine + "\n";
    }
  for (int h = 0; h < kHookCount; ++h)
    out += std::string("HOOK_") + hookName(Hook(h)) + " MACRO\n" + calls[h] + " ENDM\n";
  return out;
}

BuildResult buildOs(const OsSource& source, const Project& project,
                    const std::filesystem::path& assembler) {
  checkProject(source, project);

  // asm6809 takes 8-bit file names, so it only ever sees names relative to this folder.
  const TempFolder temp;
  const auto dir = temp.path / "os";
  std::filesystem::copy(source.dir, dir, std::filesystem::copy_options::recursive);
  {
    std::ofstream f(dir / "gen.inc", std::ios::binary);
    f << generateInclude(source, project);
    f.close();
    if (!f) throw std::runtime_error("the temporary folder cannot be written");
  }
  std::filesystem::remove(dir / "os.bin");
  std::filesystem::remove(dir / "os.sym");

  std::vector<std::string> args{"-B", "-o", "os.bin", "-s", "os.sym", "gen.inc", "core.asm"};
  for (const std::string& id : project.modules) args.push_back("modules/" + id + ".asm");
  args.push_back("tail.asm");
  const ProcessResult run = runProcess(assembler, args, dir, kTimeLimit);
  if (run.timedOut)
    throw BuildError("", "the assembler was stopped: it had not finished after " +
                             std::to_string(kTimeLimit.count()) + " seconds");
  if (run.exitCode != 0) throw assemblerError(dir, run.output);

  const std::string symbols = readAll(dir / "os.sym"), code = readAll(dir / "os.bin");
  const auto codeEnd = symbol(symbols, "codeend"), varEnd = symbol(symbols, "varend");
  if (!codeEnd || !varEnd)
    throw BuildError("tail.asm", std::string("tail.asm must define the label ") +
                                     (codeEnd ? "varend" : "codeend"));
  if (*codeEnd > kCodeLimit)
    throw BuildError("", "the OS is " + std::to_string(*codeEnd - kCodeLimit) +
                             " bytes too big; leave a module out");
  if (*varEnd > kVariableLimit)
    throw BuildError("", "the variables end " + std::to_string(*varEnd - kVariableLimit) +
                             " bytes too far, in the stack; leave a module out");
  constexpr char kJmp = 0x7E;
  if (int(code.size()) != *codeEnd - kBase || code.size() < 17 || code[8] != kJmp ||
      code[11] != kJmp || code[14] != kJmp)
    throw BuildError("core.asm",
                     "core.asm must start with ORG $8000 and RZB 8, then JMPs at $8008, $800B and "
                     "$800E, and no file may use ORG after that");

  BuildResult result;
  result.ram.assign(code.begin(), code.end());
  result.ram.resize(kOsBytes);
  result.codeBytes = int(code.size());
  result.freeBytes = kOsBytes - result.codeBytes;
  return result;
}

std::filesystem::path findAssembler() { return findProgram("asm6809"); }

}  // namespace mirage::os
