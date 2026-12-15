#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace plume::pipeline_cache {
    inline constexpr size_t MaxPendingDescriptors = 1024;
    inline constexpr uint64_t MaxArchiveBytes = 64ull * 1024 * 1024;
    inline constexpr uint64_t HarvestBudgetNanoseconds = 5ull * 1000 * 1000 * 1000;
    inline constexpr bool SupportsSpecializedArchive(uint64_t iosMajor) { return iosMajor >= 18; }
    inline constexpr bool ValidArchiveSize(uint64_t bytes) { return bytes > 0 && bytes <= MaxArchiveBytes; }
    inline constexpr bool ValidNamespace(std::string_view value) {
        // This app supplies an exact source SHA plus a versioned shader schema.
        // An unavailable build identity must not silently share another cache.
        if (value.size() < 42 || value.size() > 512 || value[40] != '-') return false;
        for (size_t i = 0; i < 40; ++i) {
            const char c = value[i];
            if (!(c >= '0' && c <= '9') && !(c >= 'a' && c <= 'f') && !(c >= 'A' && c <= 'F')) return false;
        }
        for (size_t i = 41; i < value.size(); ++i) {
            const char c = value[i];
            if (!(c >= '0' && c <= '9') && !(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') && c != '-' && c != '_') return false;
        }
        return true;
    }

    // Stable non-security filename identifier, not a shader or trust checksum.
    // Metal validates each complete pipeline descriptor against archive content.
    inline uint64_t HashIdentity(std::string_view identity) {
        uint64_t value = 14695981039346656037ull;
        for (unsigned char c : identity) {
            value ^= c;
            value *= 1099511628211ull;
        }
        return value;
    }

    inline std::string CacheKey(std::string_view nameSpace, std::string_view gpu,
        std::string_view machine, std::string_view osBuild) {
        std::string identity = "metal3-archive-v1";
        for (auto part : {nameSpace, gpu, machine, osBuild}) {
            // Length prefixes make component boundaries unambiguous.
            identity += '|' + std::to_string(part.size()) + ':';
            identity.append(part);
        }
        const auto hash = HashIdentity(identity);
        constexpr char Hex[] = "0123456789abcdef";
        std::string key(16, '0');
        for (size_t i = 0; i < 16; ++i) key[15 - i] = Hex[(hash >> (i * 4)) & 15];
        return key;
    }
}
