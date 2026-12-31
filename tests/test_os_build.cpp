#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <chrono>
#include <cstdlib>

#include "asset_paths.h"
#include "run_process.h"
#include "toy_os.h"

using namespace mirage::os;
using Catch::Matchers::ContainsSubstring;
using namespace std::chrono_literals;

namespace {
// The BuildError a build of `dir` ends in; fails the test if it succeeds.
BuildError failure(const std::string& modules, const std::filesystem::path& dir) {
  try {
    buildToy(modules, dir);
  } catch (const BuildError& e) {
    return e;
  }
  FAIL("the build succeeded");
  return {"", ""};
}
}  // namespace

TEST_CASE("os: the generated include defines every hook") {
  const auto source = loadSource(kToyOs);
  auto inc = generateInclude(source, parseProject("show = n1\nmodules = octave\nOCT_SHIFT = 2\n"));
  CHECK(inc.find("OCT_SHIFT EQU 2") != std::string::npos);
  CHECK(inc.find("CORE_TUNE EQU 50") != std::string::npos);
  CHECK(inc.find("SHOW_LEFT EQU 17") != std::string::npos);
  CHECK(inc.find("SHOW_RIGHT EQU 1\n") != std::string::npos);
  CHECK(inc.find("HOOK_TICK MACRO\n JSR oct_tick\n ENDM") != std::string::npos);
  CHECK(inc.find("HOOK_KEY MACRO\n ENDM") != std::string::npos);
  // Hooks are called in the project's order.
  inc = generateInclude(source, parseProject("modules = trill, octave\n"));
  CHECK(inc.find("HOOK_TICK MACRO\n JSR trl_tick\n JSR oct_tick\n ENDM") != std::string::npos);
}

TEST_CASE("os: a module left out takes no space") {
  REQUIRE_ASSET(kAssembler);
  auto plain = buildToy(""), oct = buildToy("octave"), tri = buildToy("trill"),
       both = buildToy("octave, trill");
  CHECK(plain.ram.size() == 15872);
  CHECK(plain.ram[8] == 0x7E);
  CHECK(plain.ram[14] == 0x7E);
  CHECK(plain.codeBytes + plain.freeBytes == 15872);
  CHECK(oct.codeBytes > plain.codeBytes);
  CHECK(both.codeBytes - plain.codeBytes ==
        (oct.codeBytes - plain.codeBytes) + (tri.codeBytes - plain.codeBytes));
}

TEST_CASE("os: a mistake is reported by file and line") {
  REQUIRE_ASSET(kAssembler);
  ToyCopy toy;
  toy.replace("modules/trill.asm", "        RTS", "        RTX");
  const auto e = failure("octave, trill", toy.dir);
  CHECK(e.file == "modules/trill.asm");
  CHECK_THAT(e.what(), ContainsSubstring("RTX") && ContainsSubstring("modules/trill.asm:8"));
}

TEST_CASE("os: too big is refused") {
  REQUIRE_ASSET(kAssembler);
  ToyCopy toy;
  const int used = buildToy("").codeBytes;
  toy.write("modules/big.asm", ";@ name: Big\n RZB 16000\n");
  CHECK_THAT(failure("big", toy.dir).what(),
             ContainsSubstring(std::to_string(used + 16000 - 15872) + " bytes too big"));
}

TEST_CASE("os: a misplaced core is refused") {
  REQUIRE_ASSET(kAssembler);
  ToyCopy toy;
  toy.replace("core.asm", "RZB 8 ", "RMB 8 ");
  CHECK_THAT(failure("", toy.dir).what(), ContainsSubstring("$8008"));
}

TEST_CASE("os: variables may not reach the stack") {
  REQUIRE_ASSET(kAssembler);
  ToyCopy toy;
  toy.replace("tail.asm", "ticks   RMB 1", "ticks   RMB 16000");
  CHECK_THAT(failure("", toy.dir).what(), ContainsSubstring("variables"));
}

TEST_CASE("os: missing end labels are refused") {
  REQUIRE_ASSET(kAssembler);
  ToyCopy toy;
  toy.replace("tail.asm", "varend", "");
  CHECK_THAT(failure("", toy.dir).what(), ContainsSubstring("varend"));
}

TEST_CASE("os: it builds in a folder with spaces and accents") {
  REQUIRE_ASSET(kAssembler);
  ToyCopy toy(std::filesystem::path(u8"J\u00F6rg OS"));
  CHECK(buildToy("octave", toy.dir).ram == buildToy("octave").ram);
}

TEST_CASE("os: a program is found on the PATH") {
  ToyCopy toy;
#ifdef _WIN32
  toy.write("zz-tool.exe", "");
  _putenv_s("PATH", toy.dir.string().c_str());
#else
  toy.write("zz-tool", "");
  std::filesystem::permissions(toy.dir / "zz-tool", std::filesystem::perms::owner_all);
  setenv("PATH", toy.dir.c_str(), 1);
#endif
  CHECK(findProgram("zz-tool").parent_path() == toy.dir);
  CHECK(findProgram("zz-other").empty());
}

TEST_CASE("os: a missing assembler is reported") {
  CHECK_THROWS_WITH(buildOs(loadSource(kToyOs), Project{}, "no-such-asm6809.exe"),
                    ContainsSubstring("no-such-asm6809.exe"));
}

TEST_CASE("os: a stuck assembler is stopped") {
  const auto start = std::chrono::steady_clock::now();
  const auto r = runProcess(MIRAGE_CMAKE, {"-E", "sleep", "30"}, kToyOs, 500ms);
  CHECK(r.timedOut);
  CHECK(std::chrono::steady_clock::now() - start < 5s);
}

TEST_CASE("os: a flood of output neither blocks nor piles up") {
  ToyCopy toy;
  toy.write("flood.txt", std::string(1 << 20, 'x'));
  const auto r = runProcess(MIRAGE_CMAKE, {"-E", "cat", "flood.txt"}, toy.dir, 20s);
  CHECK_FALSE(r.timedOut);
  CHECK(r.exitCode == 0);
  CHECK(r.output == std::string(65536, 'x'));
}

TEST_CASE("os: arguments and the exit code pass through unchanged") {
  const auto r = runProcess(MIRAGE_CMAKE, {"-E", "echo", "a b", "c\"d", "e\\", "", "f\\\" g"},
                            kToyOs, 20s);
  CHECK(r.exitCode == 0);
  CHECK_THAT(r.output, ContainsSubstring("a b c\"d e\\  f\\\" g"));
  CHECK(runProcess(MIRAGE_CMAKE, {"-E", "false"}, kToyOs, 20s).exitCode == 1);
}
