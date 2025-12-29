#include "utils.h"

namespace jmc3 {
    template <typename T>
    std::vector<T> JSArrayToVector(const Napi::Array &jsArray) {
        std::vector<T> vec;
        uint32_t size = jsArray.Length();
        vec.reserve(size);
        for (uint32_t i = 0; i < size; i++) {
            Napi::Value value = jsArray[i];

            if constexpr (std::is_same_v<T, int>) {
                if (value.IsNumber()) {
                    vec.push_back(value.As<Napi::Number>().Int32Value());
                }
            } else if constexpr (std::is_same_v<T, double>) {
                if (value.IsNumber()) {
                    vec.push_back(value.As<Napi::Number>().DoubleValue());
                }
            } else if constexpr (std::is_same_v<T, std::string>) {
                if (value.IsString()) {
                    vec.push_back(value.As<Napi::String>().Utf8Value());
                }
            }
        }

        return vec;
    }
    template std::vector<std::string> JSArrayToVector<std::string>(const Napi::Array &jsArray);
}
