#include "crypto.h"

namespace {
    /**
     * 计算字符串 md5
     * @param str
     */
    std::string md5(const std::string& str) {
        auto hash = Botan::HashFunction::create("MD5");
        hash->update(str);
        return Botan::hex_encode(hash->final());
    }
}

namespace jmc3 {
    /**
     * 计算图片分段数
     * @param aid 车牌号
     * @param filename 文件名
     * @return 分段数
     */
    int countImageSegments(int aid, const std::string &filename) {
        namespace fs = std::filesystem;
        fs::path path(filename);
        if (aid < 220980) return 0;
        if (aid < 268850) return 10;
        int x;
        if (aid < 421926) {
            x = 10;
        } else {
            x = 8;
        }
        std::string key = std::format("{}{}", aid, path.stem().string());
        std::string hash = md5(key);
        char lastChar = hash[hash.length() - 1];
        int num = static_cast<int>(lastChar);
        num %= x;
        num = num * 2 + 2;
        return num;
    }
}
