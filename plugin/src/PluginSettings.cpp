#include "PluginSettings.h"

#include "mirage/boot_rom.h"
#include "sha1.h"  // engine/src

namespace {

constexpr juce::int64 kRomBytes = 4096;

juce::PropertiesFile::Options settingsOptions(const juce::String& name) {
  juce::PropertiesFile::Options o;
  o.applicationName = name;
  o.folderName = "MirageEmulator";
  o.filenameSuffix = ".settings";
  o.osxLibrarySubFolder = "Application Support";
  return o;
}

juce::File fileAt(const juce::String& path) {
  return juce::File::isAbsolutePath(path) ? juce::File(path) : juce::File();
}

std::optional<juce::MemoryBlock> readRom(const juce::File& f) {
  juce::MemoryBlock bytes;
  if (f == juce::File() || !f.existsAsFile() || f.getSize() != kRomBytes || !f.loadFileAsData(bytes) ||
      bytes.getSize() != (size_t)kRomBytes)
    return std::nullopt;
  return bytes;
}

// mirage.bin in the folder that holds the Mirage.vst3 bundle (this DLL lives in
// Mirage.vst3/Contents/x86_64-win).
juce::File besideBundle() {
  const auto dll = juce::File::getSpecialLocation(juce::File::currentExecutableFile);
  for (auto d = dll.getParentDirectory(); d != d.getParentDirectory(); d = d.getParentDirectory())
    if (d.hasFileExtension(".vst3")) return d.getSiblingFile("mirage.bin");
  return {};
}

juce::MemoryBlock builtInRom() {
  const auto rom = mirage::builtInBootRom();
  return {rom.data(), rom.size()};
}

juce::File overrideRom() {
  return fileAt(juce::SystemStats::getEnvironmentVariable("MIRAGE_PLUGIN_ROM", {}));
}

}  // namespace

PluginShared::PluginShared() {
  auto o = settingsOptions("MiragePlugin");
  o.processLock = &lock;
  props.setStorageParameters(o);
}

juce::PropertiesFile& pluginSettings() {
  return *juce::SharedResourcePointer<PluginShared>()->props.getUserSettings();
}

juce::MemoryBlock defaultBootRom() {
  juce::SharedResourcePointer<PluginShared> s;
  const std::lock_guard lock(s->romMutex);
  if (auto rom = readRom(overrideRom())) return *rom;
  if (auto rom = readRom(fileAt(s->props.getUserSettings()->getValue("customRomPath")))) return *rom;
  return builtInRom();
}

std::optional<juce::MemoryBlock> findBootRom(const std::array<uint8_t, 20>& sha1) {
  if (sha1 == mirage::kBuiltInBootRomSha1) return builtInRom();
  juce::SharedResourcePointer<PluginShared> s;
  const std::lock_guard lock(s->romMutex);
  const auto& own = *s->props.getUserSettings();
  const auto o = settingsOptions("MirageEmulator");
  const juce::PropertiesFile app(o.getDefaultFile(), o);  // the app's settings, never written
  const juce::File candidates[] = {
      overrideRom(),
      fileAt(own.getValue("customRomPath")),
      fileAt(own.getValue("romPath")),
      besideBundle(),
      fileAt(app.getValue("customRomPath")),
      fileAt(app.getValue("romPath")),
  };
  for (const auto& f : candidates)
    if (auto rom = readRom(f);
        rom && mirage::sha1({static_cast<const uint8_t*>(rom->getData()), rom->getSize()}) == sha1)
      return rom;
  return std::nullopt;
}

bool rememberBootRom(const juce::File& file) {
  if (!readRom(file)) return false;
  pluginSettings().setValue("romPath", file.getFullPathName());
  pluginSettings().saveIfNeeded();
  return true;
}

juce::String customBootRom() { return pluginSettings().getValue("customRomPath"); }

bool setCustomBootRom(const juce::String& path) {
  if (path.isNotEmpty() && !readRom(fileAt(path))) return false;
  pluginSettings().setValue("customRomPath", path);
  pluginSettings().saveIfNeeded();
  return true;
}
