#pragma once

#if !defined(NSO_RLGL)
#include "Companion.h"
#else
/* NSO: the module does not extract the ROM, so Torch stays out of the link. Keep fs::path compiling. */
#include <filesystem>
#include <optional>
namespace fs = std::filesystem;
#endif
#include <filesystem>
#include <vector>
#include <cstdint>

class GameExtractor {
public:
    static bool GenAssetFile();
    std::optional<std::string> ValidateChecksum() const;
    bool SelectGameFromUI();
    void GetRoms(std::vector<std::string>& roms);
    bool GenerateOTR() const;
private:
    fs::path mGamePath;
    std::vector<uint8_t> mGameData;
};
