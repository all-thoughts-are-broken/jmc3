#pragma once

#include <botan/hash.h>
#include <botan/hex.h>
#include <string>
#include <format>
#include <filesystem>

namespace jmc3 {
    int countImageSegments(int aid, const std::string &filename);
}

