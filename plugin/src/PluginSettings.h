#pragma once
#include <juce_data_structures/juce_data_structures.h>

#include <array>
#include <mutex>
#include <optional>

// What the instances in one process share: the plugin's settings file. Each MirageProcessor holds a juce::SharedResourcePointer<PluginShared>,
// so it lives while any instance does.
struct PluginShared {
  PluginShared();
  juce::InterProcessLock lock{"MiragePluginSettings"};  // declared first: props uses it
  juce::ApplicationProperties props;
  std::mutex romMutex;  // the ROM lookups, from any thread
};

// The plugin's own settings, %APPDATA%\MirageEmulator\MiragePlugin.settings
// (customRomPath, romPath, lastDiskDir, lastWavDir), guarded by an inter-process lock. It
// never touches the app's file. Message thread; valid while a MirageProcessor
// exists.
juce::PropertiesFile& pluginSettings();

// The boot ROM of a new Mirage: the user's own file (customRomPath) if one is
// chosen and readable, else the built-in one. Before both, a test/dev override:
// the environment variable MIRAGE_PLUGIN_ROM (a path to a ROM file), which
// plugin_host_smoke sets so its run does not depend on the user's settings.
// Only files of exactly 4096 bytes are read. Any thread.
juce::MemoryBlock defaultBootRom();

// The ROM a saved project needs, by SHA-1: the built-in one, or a file at any
// place a ROM was chosen or found before (the override, customRomPath, romPath,
// mirage.bin beside the .vst3 bundle, the app's customRomPath and romPath, read
// only). nullopt when none matches (the editor then asks for it). Any thread.
std::optional<juce::MemoryBlock> findBootRom(const std::array<uint8_t, 20>& sha1);

// Remembers a ROM file for findBootRom (as romPath). Message thread. False,
// changing nothing, if it is not a 4096-byte file.
bool rememberBootRom(const juce::File& file);

// The user's own ROM for new Mirages; an empty path is the built-in one.
juce::String customBootRom();
bool setCustomBootRom(const juce::String& path);  // false if it is not a 4096-byte file
