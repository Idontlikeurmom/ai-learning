#pragma once
#include "slime.h"
#include <filesystem>

// Runs the bundled English TinyStories checkpoint in memory; no services or network IO.
Preferences loadLocalPreferences(const std::filesystem::path& checkpoint);
