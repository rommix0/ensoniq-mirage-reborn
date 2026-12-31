#include "mirage/os_source.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <regex>
#include <set>

namespace mirage::os {
namespace {

constexpr const char* kHooks[kHookCount] = {"INIT",  "TICK",  "NOTE_ON", "NOTE_OFF", "CONTROL",
                                            "VOICE", "PITCH", "FILTER",  "VOLUME",   "KEY"};

std::string trim(std::string_view s) {
  const auto a = s.find_first_not_of(" \t\r");
  if (a == s.npos) return {};
  return std::string(s.substr(a, s.find_last_not_of(" \t\r") - a + 1));
}

std::vector<std::string> splitList(std::string_view s) {
  std::vector<std::string> out;
  while (!s.empty()) {
    const auto comma = std::min(s.find(','), s.size());
    if (auto item = trim(s.substr(0, comma)); !item.empty()) out.push_back(std::move(item));
    s.remove_prefix(std::min(comma + 1, s.size()));
  }
  return out;
}

// Calls f(line, number) for each line of `text`, trimmed.
template <typename F>
void eachLine(std::string_view text, F f) {
  if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
  for (int n = 1; !text.empty(); ++n) {
    const auto end = std::min(text.find('\n'), text.size());
    f(trim(text.substr(0, end)), n);
    text.remove_prefix(std::min(end + 1, text.size()));
  }
}

bool isId(const std::string& s) {
  static const std::regex re("[a-z][a-z0-9_]{0,31}");
  return std::regex_match(s, re);
}
bool isSymbol(const std::string& s) {
  static const std::regex re("[A-Za-z_][A-Za-z0-9_]{0,31}");
  return std::regex_match(s, re);
}

Option parseOption(const std::string& text) {
  static const std::regex re(
      R"re((\S+)\s+"([^"]+)"\s+(-?\d{1,5})\.\.(-?\d{1,5})\s*=\s*(-?\d{1,5}))re");
  std::smatch m;
  if (!std::regex_match(text, m, re) || !isSymbol(m[1]))
    throw std::runtime_error("write an option as: SYMBOL \"Label\" 0..12 = 2");
  Option o{m[1], m[2], std::stoi(m[3]), std::stoi(m[4]), std::stoi(m[5])};
  if (o.symbol == "SHOW_LEFT" || o.symbol == "SHOW_RIGHT" || o.symbol == "show" ||
      o.symbol == "modules")
    throw std::runtime_error("the name " + o.symbol + " is reserved");
  const std::string range = std::to_string(o.min) + ".." + std::to_string(o.max);
  if (o.min > o.max) throw std::runtime_error("the range " + range + " is empty");
  if (o.value < o.min || o.value > o.max)
    throw std::runtime_error("the default " + std::to_string(o.value) + " is outside " + range);
  return o;
}

// Fills `m` from the ";@ key: value" lines. `label` names the file in messages.
void parseHeader(Module& m, const std::string& file, const std::string& label,
                 std::string_view text, bool core) {
  eachLine(text, [&](const std::string& line, int number) {
    if (!line.starts_with(";@")) return;
    try {
      const auto colon = std::min(line.find(':'), line.size());
      const std::string key = trim(std::string_view(line).substr(2, colon - 2));
      const std::string value =
          colon < line.size() ? trim(std::string_view(line).substr(colon + 1)) : std::string();
      if (key == "option") {
        m.options.push_back(parseOption(value));
      } else if (core) {
        throw std::runtime_error("only option lines are allowed here, not " + key);
      } else if (key == "name") {
        m.name = value;
      } else if (key == "about") {
        m.about = value;
      } else if (key == "hook") {
        const auto space = std::min(value.find_first_of(" \t"), value.size());
        const std::string hook = value.substr(0, space), routine = trim(value.substr(space));
        const auto it = std::find(std::begin(kHooks), std::end(kHooks), hook);
        if (it == std::end(kHooks)) throw std::runtime_error("unknown hook " + hook);
        if (!isSymbol(routine)) throw std::runtime_error("write a hook as: " + hook + " routine");
        m.hooks.emplace_back(Hook(it - std::begin(kHooks)), routine);
      } else if (key == "needs" || key == "conflicts") {
        for (auto& id : splitList(value)) {
          if (!isId(id)) throw std::runtime_error(id + " is not a module's file name");
          (key == "needs" ? m.needs : m.conflicts).push_back(std::move(id));
        }
      } else {
        throw std::runtime_error("unknown header line " + key);
      }
    } catch (const std::runtime_error& e) {
      throw BuildError(file, label + ":" + std::to_string(number) + ": " + e.what());
    }
  });
}

std::string utf8(const std::filesystem::path& p) {
  const auto s = p.u8string();
  return {s.begin(), s.end()};
}

std::string readText(const std::filesystem::path& path, const std::string& file) {
  std::ifstream f(path, std::ios::binary);
  if (!f) throw BuildError(file, file + " cannot be read in " + utf8(path.parent_path()));
  return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

const Module* findModule(const OsSource& s, const std::string& id) {
  const auto it = std::find_if(s.modules.begin(), s.modules.end(),
                               [&](const Module& m) { return m.id == id; });
  return it == s.modules.end() ? nullptr : &*it;
}

}  // namespace

const char* hookName(Hook h) { return kHooks[size_t(h)]; }

Module parseModule(const std::string& id, std::string_view text) {
  Module m;
  m.id = id;
  const std::string label = id + ".asm", file = "modules/" + label;
  parseHeader(m, file, label, text, false);
  if (m.name.empty()) throw BuildError(file, label + ": no \";@ name:\" line");
  return m;
}

OsSource loadSource(const std::filesystem::path& dir) {
  OsSource s;
  s.dir = dir;
  Module core;
  parseHeader(core, "core.asm", "core.asm", readText(dir / "core.asm", "core.asm"), true);
  s.settings = std::move(core.options);
  std::error_code ec;
  std::filesystem::directory_iterator it(dir / "modules", ec), end;
  while (!ec && it != end) {
    const auto& path = it->path();
    if (path.extension() == ".asm") {
      const std::string id = utf8(path.stem()), file = "modules/" + id + ".asm";
      if (!isId(id))
        throw BuildError(file, file + ": a module's file name starts with a-z and uses only a-z, "
                                      "0-9 and _, at most 32 characters");
      s.modules.push_back(parseModule(id, readText(path, file)));
    }
    it.increment(ec);
  }
  std::sort(s.modules.begin(), s.modules.end(),
            [](const Module& a, const Module& b) { return a.id < b.id; });
  return s;
}

Project parseProject(std::string_view text) {
  Project p;
  std::set<std::string> seen;
  eachLine(text, [&](const std::string& line, int number) {
    if (line.empty() || line[0] == '#') return;
    const auto fail = [&](const std::string& why) {
      throw BuildError("", "line " + std::to_string(number) + ": " + why);
    };
    const auto eq = line.find('=');
    if (eq == line.npos) fail("expected NAME = value");
    const std::string key = trim(std::string_view(line).substr(0, eq));
    const std::string value = trim(std::string_view(line).substr(eq + 1));
    if (!isSymbol(key)) fail("expected NAME = value");
    if (!seen.insert(key).second) fail(key + " is set twice");
    if (key == "show") {
      p.show = value;
    } else if (key == "modules") {
      p.modules = splitList(value);
    } else {
      static const std::regex number_("-?\\d{1,5}");
      if (!std::regex_match(value, number_)) fail(key + " needs a whole number, not " + value);
      p.values[key] = std::stoi(value);
    }
  });
  return p;
}

std::string formatProject(const Project& p) {
  std::string out = "show = " + p.show + "\nmodules = ";
  for (size_t i = 0; i < p.modules.size(); ++i) out += (i ? ", " : "") + p.modules[i];
  out += "\n";
  for (const auto& [symbol, value] : p.values) out += symbol + " = " + std::to_string(value) + "\n";
  return out;
}

void checkProject(const OsSource& s, const Project& p) {
  if (p.show.size() != 2 || glyphIndex(p.show[0]) < 0 || glyphIndex(p.show[1]) < 0)
    throw BuildError("", "show needs two characters from 0-9 A b C d E F L n o P r U _ - ~ c u, not \"" +
                             p.show + "\"");

  std::map<std::string, std::string> owner;  // option symbol -> file
  const auto checkOptions = [&](const std::vector<Option>& options, const std::string& file) {
    for (const Option& o : options) {
      const auto [it, isNew] = owner.emplace(o.symbol, file);
      if (!isNew)
        throw BuildError(file, file + " and " + it->second + " both define the option " + o.symbol);
      const auto v = p.values.find(o.symbol);
      if (v != p.values.end() && (v->second < o.min || v->second > o.max))
        throw BuildError("", o.label + " (" + o.symbol + ") is " + std::to_string(v->second) +
                                 "; it must be in " + std::to_string(o.min) + ".." +
                                 std::to_string(o.max));
    }
  };
  checkOptions(s.settings, "core.asm");

  const auto chosen = [&](const std::string& id) {
    return std::count(p.modules.begin(), p.modules.end(), id);
  };
  for (const std::string& id : p.modules) {
    const Module* m = findModule(s, id);
    if (!m) throw BuildError("", "there is no module " + id);
    if (chosen(id) > 1) throw BuildError("", "the module " + id + " is listed twice");
    const auto nameOf = [&](const std::string& other) {
      const Module* o = findModule(s, other);
      return o ? o->name : other;
    };
    for (const auto& need : m->needs)
      if (!chosen(need)) throw BuildError("", m->name + " needs " + nameOf(need));
    for (const auto& other : m->conflicts)
      if (chosen(other)) throw BuildError("", m->name + " cannot be used with " + nameOf(other));
    checkOptions(m->options, "modules/" + id + ".asm");
  }

  // A value for a module that is switched off is kept, but a misspelt one is an error.
  for (const auto& [symbol, value] : p.values) {
    const bool known =
        owner.count(symbol) || std::any_of(s.modules.begin(), s.modules.end(), [&](const Module& m) {
          return std::any_of(m.options.begin(), m.options.end(),
                             [&](const Option& o) { return o.symbol == symbol; });
        });
    if (!known) throw BuildError("", "there is no setting " + symbol);
  }
}

int glyphIndex(char c) {
  const auto at = std::string_view("0123456789AbCdEFLnoPrU_-~cu").find(c);
  return at == std::string_view::npos ? -1 : int(at);
}

}  // namespace mirage::os
