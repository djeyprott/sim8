#pragma once
// Little sectioned binary container used for saves: magic, version, then
// sections of (4-char id, u64 size, u32 crc32, bytes). Unknown sections are skipped.
#include <cstdint>
#include <cstring>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

#include "core/hash.h"

namespace sim8 {

class SectionWriter {
public:
    template <class T> void put(const char* id, const std::vector<T>& v) {
        std::vector<char> b(v.size() * sizeof(T));
        if (!v.empty()) std::memcpy(b.data(), v.data(), b.size());
        sections_.emplace_back(std::string(id, 4), std::move(b));
    }
    template <class T> void put_value(const char* id, const T& v) { put(id, std::vector<T>{v}); }
    void write(const std::string& path, const char magic[8], uint32_t version) const {
        std::ofstream f(path, std::ios::binary);
        if (!f) throw std::runtime_error("cannot write " + path);
        f.write(magic, 8);
        f.write(reinterpret_cast<const char*>(&version), 4);
        uint32_t count = uint32_t(sections_.size());
        f.write(reinterpret_cast<const char*>(&count), 4);
        for (auto& [id, b] : sections_) {
            uint64_t size = b.size();
            uint32_t crc = crc32(b.data(), b.size());
            f.write(id.data(), 4);
            f.write(reinterpret_cast<const char*>(&size), 8);
            f.write(reinterpret_cast<const char*>(&crc), 4);
            f.write(b.data(), std::streamsize(b.size()));
        }
    }

private:
    std::vector<std::pair<std::string, std::vector<char>>> sections_;
};

class SectionReader {
public:
    SectionReader(const std::string& path, const char magic[8], uint32_t max_version) {
        std::ifstream f(path, std::ios::binary);
        if (!f) throw std::runtime_error("cannot read " + path);
        char m[8];
        f.read(m, 8);
        if (std::memcmp(m, magic, 8) != 0) throw std::runtime_error(path + ": wrong file type");
        uint32_t count = 0;
        f.read(reinterpret_cast<char*>(&version), 4);
        f.read(reinterpret_cast<char*>(&count), 4);
        if (version > max_version) throw std::runtime_error(path + ": newer version than this build");
        for (uint32_t i = 0; i < count; ++i) {
            char id[4];
            uint64_t size = 0;
            uint32_t crc = 0;
            f.read(id, 4);
            f.read(reinterpret_cast<char*>(&size), 8);
            f.read(reinterpret_cast<char*>(&crc), 4);
            std::vector<char> b(size);
            f.read(b.data(), std::streamsize(size));
            if (!f || crc32(b.data(), b.size()) != crc) throw std::runtime_error(path + ": corrupt section");
            sections_[std::string(id, 4)] = std::move(b);
        }
    }
    bool has(const char* id) const { return sections_.count(std::string(id, 4)) != 0; }
    template <class T> std::vector<T> get(const char* id) const {
        auto it = sections_.find(std::string(id, 4));
        if (it == sections_.end()) throw std::runtime_error(std::string("missing section ") + std::string(id, 4));
        std::vector<T> v(it->second.size() / sizeof(T));
        if (!v.empty()) std::memcpy(v.data(), it->second.data(), v.size() * sizeof(T));
        return v;
    }
    template <class T> T get_value(const char* id) const { return get<T>(id).at(0); }
    uint32_t version = 0;

private:
    std::map<std::string, std::vector<char>> sections_;
};

}  // namespace sim8
