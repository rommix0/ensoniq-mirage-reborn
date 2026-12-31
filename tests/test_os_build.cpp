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

// asm6809 stops at such a character, drops the rest of the file and reports success.
TEST_CASE("os: a file that would be cut short is refused") {
  REQUIRE_ASSET(kAssembler);
  ToyCopy toy;
  const std::string head = ";@ name: Odd\n ; caf\xC3\xA9 is fine here\n FCC \"\xC3\xA9;\"\n";
  toy.write("modules/odd.asm", head + " NOP\n");
  CHECK_NOTHROW(buildToy("odd", toy.dir));
  SECTION("a pasted space") {
    toy.write("modules/odd.asm", head + "\xC2\xA0 NOP\n RTS\n");
    const auto e = failure("odd", toy.dir);
    CHECK(e.file == "modules/odd.asm");
    CHECK_THAT(e.what(), ContainsSubstring("modules/odd.asm:4") && ContainsSubstring("NOP"));
  }
  SECTION("an included file") {
    toy.write("inc.asm", " NOP\n INCA \xE2\x80\x93 add\n");
    toy.write("modules/odd.asm", head + " INCLUDE \"inc.asm\"\n RTS\n");
    CHECK_THAT(failure("odd", toy.dir).what(), ContainsSubstring("inc.asm:2"));
  }
  SECTION("an unused file does not matter") {
    toy.write("inc.asm", "\xE2\x80\x93\n");
    CHECK_NOTHROW(buildToy("odd", toy.dir));
  }
  SECTION("a stray END") {
    toy.write("modules/odd.asm", head + " END\n RTS\n");
    const auto e = failure("odd", toy.dir);
    CHECK(e.file == "modules/odd.asm");
    CHECK_THAT(e.what(), ContainsSubstring("END"));
  }
}

TEST_CASE("os: a byte-order mark changes nothing") {
  REQUIRE_ASSET(kAssembler);
  ToyCopy toy;
  toy.replace("modules/octave.asm", "; SPDX", "\xEF\xBB\xBF; SPDX");
  toy.replace("core.asm", "; SPDX", "\xEF\xBB\xBF; SPDX");
  CHECK(buildToy("octave", toy.dir).ram == buildToy("octave").ram);
}

TEST_CASE("os: a module may end with its own variables") {
  REQUIRE_ASSET(kAssembler);
  ToyCopy toy;
  toy.write("modules/v.asm", ";@ name: V\n NOP\nv_count RMB 2\n");
  const auto last = buildToy("octave, v", toy.dir), first = buildToy("v, octave", toy.dir);
  CHECK(last.codeBytes == first.codeBytes);
  CHECK(last.codeBytes == buildToy("octave").codeBytes + 3);
  CHECK(last.ram.size() == 15872);
}

TEST_CASE("os: symbols that are not whole numbers do not matter") {
  REQUIRE_ASSET(kAssembler);
  ToyCopy toy;
  toy.write("modules/e.asm", ";@ name: E\nAAA EQU 1.5\nAAB EQU \"hi there\"\n");
  CHECK_NOTHROW(buildToy("e", toy.dir));
}

TEST_CASE("os: hidden and read-only files leave nothing behind") {
  REQUIRE_ASSET(kAssembler);
  namespace fs = std::filesystem;
  ToyCopy toy;
  const auto temp = toy.dir.parent_path() / "temp";
  fs::create_directories(temp);
  fs::create_directories(toy.dir / ".git");
  toy.write(".git/object", "x");
  toy.write("gen.inc", "old");
  toy.write("notes.txt", "x");
  const fs::path locked[] = {toy.dir / ".git/object", toy.dir / "gen.inc", toy.dir / "notes.txt"};
  for (const auto& p : locked) fs::permissions(p, fs::perms::owner_read);
#ifdef _WIN32
  const std::string variable = "TMP", old = fs::temp_directory_path().string();
  const auto set = [&](const std::string& v) { _putenv_s(variable.c_str(), v.c_str()); };
#else
  const std::string variable = "TMPDIR", old = fs::temp_directory_path().string();
  const auto set = [&](const std::string& v) { setenv(variable.c_str(), v.c_str(), 1); };
#endif
  set(temp.string());
  CHECK_NOTHROW(buildToy("octave", toy.dir));
  set(old);
  CHECK(fs::is_empty(temp));
  for (const auto& p : locked) fs::permissions(p, fs::perms::owner_all);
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
