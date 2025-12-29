#pragma once

#include <napi.h>
#include <vector>
#include <string>
#include <spdlog/spdlog.h>

namespace jmc3 {
    template <typename T>
    std::vector<T> JSArrayToVector(const Napi::Array &jsArray);
}
