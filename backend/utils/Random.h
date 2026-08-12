#pragma once

#include <iomanip>
#include <random>
#include <sstream>
#include <string>

namespace utils {

// Generates a cryptographically-reasonable random hex string of the given
// byte length (each byte becomes two hex characters), per the API-Key
// security recommendation of >= 32 bytes / 64 hex chars.
inline std::string randomHex(size_t numBytes) {
    static thread_local std::random_device rd;
    static thread_local std::mt19937_64 gen(rd());
    std::uniform_int_distribution<int> dist(0, 255);

    std::ostringstream oss;
    for (size_t i = 0; i < numBytes; ++i) {
        oss << std::hex << std::nouppercase << std::setfill('0') << std::setw(2) << dist(gen);
    }
    return oss.str();
}

inline std::string generateApiKey() {
    return randomHex(32);  // 64 hex characters
}

}  // namespace utils
