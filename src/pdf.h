#pragma once

#include <vector>
#include <podofo/podofo.h>
#include <vector>
#include <spdlog/spdlog.h>
#include <string>
#include <filesystem>
#include <napi.h>

namespace jmc3 {
    Napi::Value convertImagesToPDFAsync(const Napi::CallbackInfo &info);
    Napi::Value mergePDFsAsync(const Napi::CallbackInfo &info);
    Napi::Value setPDFPasswordAsync(const Napi::CallbackInfo &info);
}
