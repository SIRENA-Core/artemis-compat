// lua_tag_filter_attrs_regressions.cpp — FilterTag resolves $variable attrs.
#include "config/ini.h"
#include "pack/pack_manager.h"
#include "pack/sha1.h"
#include "script/lua_engine.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace {
int g_failures = 0;
void Check(bool ok, const std::string &what) {
    if (!ok) { ++g_failures; std::cerr << "FAIL: " << what << "\n"; }
}
void Put32(std::vector<uint8_t> &out, uint32_t v) {
    for (int b = 0; b < 4; ++b) out.push_back((v >> (8 * b)) & 0xFF);
}
std::vector<uint8_t> BuildPack(const std::vector<std::pair<std::string, std::string>> &files) {
    std::vector<uint8_t> records;
    for (auto &f : files) {
        Put32(records, (uint32_t)f.first.size());
        records.insert(records.end(), f.first.begin(), f.first.end());
        Put32(records, 0); Put32(records, 0); Put32(records, (uint32_t)f.second.size());
    }
    const uint32_t index_size = (uint32_t)records.size() + 4;
    const uint32_t data_start = 7 + index_size;
    std::vector<uint8_t> data;
    size_t record_pos = 0;
    for (auto &f : files) {
        uint32_t off = data_start + (uint32_t)data.size();
        size_t field = record_pos + 4 + f.first.size() + 4;
        records[field] = off & 0xFF; records[field+1] = (off >> 8) & 0xFF;
        records[field+2] = (off >> 16) & 0xFF; records[field+3] = (off >> 24) & 0xFF;
        data.insert(data.end(), f.second.begin(), f.second.end());
        record_pos += 4 + f.first.size() + 12;
    }
    std::vector<uint8_t> hashed;
    Put32(hashed, (uint32_t)files.size());
    hashed.insert(hashed.end(), records.begin(), records.end());
    std::vector<uint8_t> key(20);
    artc::Sha1(hashed.data(), hashed.size(), key.data());
    size_t offset = 0;
    for (auto &f : files) {
        for (size_t i = 0; i < f.second.size(); ++i) data[offset + i] ^= key[i % key.size()];
        offset += f.second.size();
    }
    std::vector<uint8_t> out{'p','f','8'};
    Put32(out, index_size); Put32(out, (uint32_t)files.size());
    out.insert(out.end(), records.begin(), records.end());
    out.insert(out.end(), data.begin(), data.end());
    return out;
}
} // namespace

int main() {
    const fs::path dir = fs::temp_directory_path() /
        ("artc_filtertag_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::remove_all(dir); fs::create_directories(dir);
    const std::string pack_path = (dir / "root.pfs").string();
    {
        auto bytes = BuildPack({{"system.ini", "[ANDROID]\nWIDTH=1280\nHEIGHT=720\n"}});
        std::ofstream out(pack_path, std::ios::binary | std::ios::trunc);
        out.write((const char *)bytes.data(), (std::streamsize)bytes.size());
    }
    artc::PackManager packs;
    Check(packs.OpenChain(pack_path, {}), "open synthetic pack");
    artc::Ini ini;
    std::vector<uint8_t> ini_bytes;
    if (packs.Read("system.ini", ini_bytes)) ini.Parse(std::string(ini_bytes.begin(), ini_bytes.end()));
    artc::LuaEngine lua;
    Check(lua.Init(&packs, ini, "android", 1280, 720), "lua init");
    Check(lua.DoString(
        "e:setTagFilter(function(self, tag, p) if tag == 'bgm' then "
        "got_file = p.file; return 1 end return 0 end)",
        "compat:set-filter"), "install synthetic tag filter");
    Check(lua.DoString("e:tag{\"var\", name=\"t.tmp.bgm\", data=\"bgm17\"}",
                       "compat:set-var"), "set t.tmp.bgm via e:tag var");
    Check(lua.DispatchTag("bgm", {{"file", "$t.tmp.bgm"}}, true),
          "public DispatchTag path runs synthetic bgm filter");
    Check(lua.DoString(
        "if got_file ~= 'bgm17' then error('got_file='..tostring(got_file)) end",
        "compat:filtered-attr"), "FilterTag resolves $t.tmp.bgm to bgm17");
    fs::remove_all(dir);
    if (g_failures) {
        std::cerr << g_failures << " lua tag-filter attr regression failure(s)\n";
        return 1;
    }
    std::cout << "lua_tag_filter_attrs_regressions: ok\n";
    return 0;
}
