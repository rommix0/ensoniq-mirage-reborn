#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <string>

#include "mirage/os_source.h"

using namespace mirage::os;
using Catch::Matchers::ContainsSubstring;

TEST_CASE("os: a module header is read") {
  auto m = parseModule("bend",
                       ";@ name: Pitch bend\n;@ about: Follows the wheel.\n"
                       ";@ option: BEND_RANGE \"Range\" 0..12 = 2\n;@ hook: PITCH bend_pitch\n"
                       ";@ needs: a, b\n;@ conflicts: c\n RTS\n");
  CHECK(m.id == "bend");
  CHECK(m.name == "Pitch bend");
  CHECK(m.about == "Follows the wheel.");
  REQUIRE(m.options.size() == 1);
  CHECK(m.options[0].symbol == "BEND_RANGE");
  CHECK(m.options[0].label == "Range");
  CHECK((m.options[0].min == 0 && m.options[0].max == 12 && m.options[0].value == 2));
  REQUIRE(m.hooks.size() == 1);
  CHECK(m.hooks[0] == std::pair{Hook::Pitch, std::string("bend_pitch")});
  CHECK(m.needs == std::vector<std::string>{"a", "b"});
  CHECK(m.conflicts == std::vector<std::string>{"c"});
}

TEST_CASE("os: header mistakes name the file and line") {
  CHECK_THROWS_WITH(parseModule("x", ";@ name: X\n;@ hook: NOPE f\n"),
                    "x.asm:2: unknown hook NOPE");
  CHECK_THROWS_WITH(parseModule("x", ";@ name: X\n;@ option: A \"a\" 5..1 = 3\n"),
                    "x.asm:2: the range 5..1 is empty");
  CHECK_THROWS_WITH(parseModule("x", ";@ name: X\r\n;@ option: A \"a\" 1..5 = 9\r\n"),
                    "x.asm:2: the default 9 is outside 1..5");
  CHECK_THROWS_WITH(parseModule("x", ";@ name: X\n;@ option: A 1..5 = 9\n"),
                    ContainsSubstring("x.asm:2: write an option as"));
  CHECK_THROWS_WITH(parseModule("x", ";@ name: X\n;@ option: SHOW_LEFT \"a\" 1..5 = 1\n"),
                    ContainsSubstring("SHOW_LEFT is reserved"));
  CHECK_THROWS_WITH(parseModule("x", ";@ nmae: X\n"), "x.asm:1: unknown header line nmae");
  CHECK_THROWS_WITH(parseModule("x", " RTS\n"), "x.asm: no \";@ name:\" line");
}

TEST_CASE("os: a project survives Windows editing and a round trip") {
  auto p = parseProject(
      "\xEF\xBB\xBFshow = n1 \r\nmodules = octave , trill\r\n# note\r\nOCT_SHIFT = 2\r\n");
  CHECK(p.show == "n1");
  CHECK(p.modules == std::vector<std::string>{"octave", "trill"});
  CHECK(p.values.at("OCT_SHIFT") == 2);
  const auto again = parseProject(formatProject(p));
  CHECK(again.show == p.show);
  CHECK(again.modules == p.modules);
  CHECK(again.values == p.values);
  CHECK(parseProject("modules =\n").modules.empty());
}

TEST_CASE("os: project mistakes name the line") {
  CHECK_THROWS_WITH(parseProject("show = n1\nmodules\n"), ContainsSubstring("line 2"));
  CHECK_THROWS_WITH(parseProject("OCT_SHIFT = two\n"), "line 1: OCT_SHIFT needs a whole number, not two");
  CHECK_THROWS_WITH(parseProject("A = 99999999999999\n"), ContainsSubstring("line 1"));
  CHECK_THROWS_WITH(parseProject("A = 1\nA = 2\n"), "line 2: A is set twice");
}

TEST_CASE("os: the toy folder loads") {
  const auto s = loadSource(MIRAGE_TOY_OS);
  REQUIRE(s.settings.size() == 1);
  CHECK(s.settings[0].symbol == "CORE_TUNE");
  REQUIRE(s.modules.size() == 2);
  CHECK(s.modules[0].id == "octave");
  CHECK(s.modules[1].id == "trill");
  CHECK_THROWS_WITH(loadSource("no-such-folder"), ContainsSubstring("core.asm"));
}

TEST_CASE("os: checkProject refuses") {
  auto s = loadSource(MIRAGE_TOY_OS);
  Project p{"n1", {"octave"}, {}};
  REQUIRE_NOTHROW(checkProject(s, p));
  SECTION("an unknown module") {
    p.modules = {"octave", "nope"};
    CHECK_THROWS_WITH(checkProject(s, p), ContainsSubstring("nope"));
  }
  SECTION("an unknown setting") {
    p.values["NOPE"] = 1;
    CHECK_THROWS_WITH(checkProject(s, p), ContainsSubstring("NOPE"));
  }
  SECTION("a value outside its range") {
    p.values["OCT_SHIFT"] = 3;
    CHECK_THROWS_WITH(checkProject(s, p), ContainsSubstring("Octaves") && ContainsSubstring("0..2"));
  }
  SECTION("a module listed twice") {
    p.modules = {"octave", "octave"};
    CHECK_THROWS_WITH(checkProject(s, p), ContainsSubstring("twice"));
  }
  SECTION("a missing need") {
    s.modules[0].needs = {"trill"};
    CHECK_THROWS_WITH(checkProject(s, p), ContainsSubstring("Octave up") && ContainsSubstring("Trill"));
  }
  SECTION("a conflict") {
    s.modules[0].conflicts = {"trill"};
    p.modules = {"trill", "octave"};
    CHECK_THROWS_WITH(checkProject(s, p), ContainsSubstring("Octave up") && ContainsSubstring("Trill"));
  }
  SECTION("a display text that is not two glyphs") {
    for (const char* bad : {"n", "n12", "nX", ""}) {
      p.show = bad;
      CHECK_THROWS_WITH(checkProject(s, p), ContainsSubstring("show"));
    }
  }
  SECTION("a symbol two modules define") {
    s.modules[1].options = s.modules[0].options;
    p.modules = {"octave", "trill"};
    CHECK_THROWS_WITH(checkProject(s, p), ContainsSubstring("octave.asm") &&
                                              ContainsSubstring("trill.asm") &&
                                              ContainsSubstring("OCT_SHIFT"));
  }
  SECTION("a symbol the core defines") {
    s.modules[0].options[0].symbol = "CORE_TUNE";
    CHECK_THROWS_WITH(checkProject(s, p),
                      ContainsSubstring("octave.asm") && ContainsSubstring("core.asm"));
  }
}

TEST_CASE("os: display characters map to the ROM font") {
  CHECK(glyphIndex('0') == 0);
  CHECK(glyphIndex('A') == 10);
  CHECK(glyphIndex('n') == 17);
  CHECK(glyphIndex('~') == 24);
  CHECK(glyphIndex('u') == 26);
  CHECK(glyphIndex('X') == -1);
  CHECK(glyphIndex('\0') == -1);
}
