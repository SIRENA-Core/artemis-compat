// pf8_regressions.cpp — synthesized PFS container regressions.
//
// Builds tiny in-memory packs (encrypted pf8 and clear-text pf2), then checks
// entry parsing, case-insensitive lookup, full reads and ranged reads. No game
// assets are involved; all payloads are generated here.

#include "pack/pf8_reader.h"
#include "pack/pack_manager.h"
#include "pack/sha1.h"
#include "util/encoding.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#if !defined(_WIN32)
#include <fcntl.h>
#include <unistd.h>
#endif

namespace {

int g_failures = 0;

void Check(bool ok, const std::string &what) {
    if (!ok) {
        ++g_failures;
        std::cerr << "FAIL: " << what << "\n";
    }
}

void Put32(std::vector<uint8_t> &out, uint32_t v) {
    out.push_back(v & 0xFF);
    out.push_back((v >> 8) & 0xFF);
    out.push_back((v >> 16) & 0xFF);
    out.push_back((v >> 24) & 0xFF);
}

struct FileSpec {
    std::string name;
    std::vector<uint8_t> data;
};

// Serialize a pf8/pf2 container. Encrypted packs XOR the payload with
// SHA1(file_count || records) exactly as the reader derives it.
std::vector<uint8_t> BuildPack(char version, const std::vector<FileSpec> &files) {
    // Record table (records only; file_count lives at offset 7).
    std::vector<uint8_t> records;
    for (const auto &f : files) {
        Put32(records, static_cast<uint32_t>(f.name.size()));
        records.insert(records.end(), f.name.begin(), f.name.end());
        Put32(records, 0); // pad
        Put32(records, 0); // data offset placeholder
        Put32(records, static_cast<uint32_t>(f.data.size()));
    }
    const uint32_t index_size = static_cast<uint32_t>(records.size() + 4);
    const uint32_t data_start = 7 + index_size;

    // Lay out the payload and fix the record offsets first; the derived key is
    // SHA1 over the *final* record bytes, so it must be computed afterwards.
    std::vector<uint8_t> data;
    size_t record_pos = 0;
    for (const auto &f : files) {
        const uint32_t off = data_start + static_cast<uint32_t>(data.size());
        const size_t field = record_pos + 4 + f.name.size() + 4;
        records[field + 0] = off & 0xFF;
        records[field + 1] = (off >> 8) & 0xFF;
        records[field + 2] = (off >> 16) & 0xFF;
        records[field + 3] = (off >> 24) & 0xFF;
        data.insert(data.end(), f.data.begin(), f.data.end());
        record_pos += 4 + f.name.size() + 12;
    }

    std::vector<uint8_t> hashed;
    Put32(hashed, static_cast<uint32_t>(files.size()));
    hashed.insert(hashed.end(), records.begin(), records.end());

    std::vector<uint8_t> key;
    if (version == '8') {
        key.resize(20);
        artc::Sha1(hashed.data(), hashed.size(), key.data());
        size_t offset = 0;
        for (const auto &f : files) {
            for (size_t i = 0; i < f.data.size(); ++i)
                data[offset + i] ^= key[i % key.size()];
            offset += f.data.size();
        }
    }

    std::vector<uint8_t> out;
    out.push_back('p');
    out.push_back('f');
    out.push_back(static_cast<uint8_t>(version));
    Put32(out, index_size);
    // The hashed region starts at offset 7: file_count then records.
    Put32(out, static_cast<uint32_t>(files.size()));
    out.insert(out.end(), records.begin(), records.end());
    out.insert(out.end(), data.begin(), data.end());
    return out;
}

std::string WriteTemp(const std::vector<uint8_t> &bytes, const std::string &name) {
    const auto path = std::filesystem::temp_directory_path() / name;
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char *>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
    out.close();
    return path.string();
}

void TestEncryptedCaseAndRange() {
    std::vector<FileSpec> files = {
        {"Data\\Background.PNG", {'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H'}},
        {"data/background.png", {'1', '2', '3', '4'}}, // duplicate key, later
        {"script/init.lua", {'x'}},
    };
    const std::string path = WriteTemp(BuildPack('8', files), "artc_pf8_test.pfs");
    artc::Pf8Reader reader;
    Check(reader.Open(path), "open encrypted pack");
    Check(reader.Encrypted(), "pf8 reports encrypted");
    Check(reader.FileCount() == 3, "three entries");

    artc::Pf8Entry e;
    Check(reader.Find("data/background.png", e), "case-insensitive find");
    // First occurrence wins (the upper-case name was inserted first).
    Check(e.name == "Data\\Background.PNG", "first match wins");

    std::vector<uint8_t> full;
    Check(reader.Read(e, full), "full read");
    Check(full == std::vector<uint8_t>({'A','B','C','D','E','F','G','H'}), "decrypted payload");

    // Ranged reads must equal slices of the full read.
    for (size_t off = 0; off < full.size(); ++off) {
        for (size_t len = 1; off + len <= full.size(); ++len) {
            std::vector<uint8_t> part;
            Check(reader.ReadRange(e, off, len, part), "range read");
            Check(part == std::vector<uint8_t>(full.begin() + off, full.begin() + off + len),
                  "range equals slice");
        }
    }
    std::filesystem::remove(path);
}

void TestClearTextPf2() {
    std::vector<FileSpec> files = {
        {"movie/logo.mp4", {'M', 'O', 'V', 'I', 'E'}},
    };
    const std::string path = WriteTemp(BuildPack('2', files), "artc_pf2_test.pfs");
    artc::Pf8Reader reader;
    Check(reader.Open(path), "open pf2 pack");
    Check(!reader.Encrypted(), "pf2 reports clear text");
    std::vector<uint8_t> got;
    Check(reader.Read("MOVIE/logo.mp4", got), "pf2 case-insensitive read");
    Check(got == std::vector<uint8_t>({'M','O','V','I','E'}), "pf2 payload in the clear");
    std::filesystem::remove(path);
}

void TestShiftJisLookup() {
    // A container stores CP932 raw bytes for a Japanese name; a UTF-8 script
    // path must still resolve through the encoding fallback.
    const std::string utf8 = "背景/タイトル.png";
    std::string cp932;
    Check(artc::Utf8ToShiftJis(utf8, cp932), "encode cp932");
    std::vector<FileSpec> files = {{cp932, {'J'}}};
    const std::string path = WriteTemp(BuildPack('2', files), "artc_sjis_test.pfs");
    artc::Pf8Reader reader;
    Check(reader.Open(path), "open cp932-named pack");
    artc::Pf8Entry e;
    Check(reader.Find(utf8, e), "utf8 query matches cp932 entry");
    std::vector<uint8_t> got;
    Check(reader.Read(utf8, got), "read via utf8 query");
    Check(got == std::vector<uint8_t>({'J'}), "cp932 entry payload");
    std::filesystem::remove(path);
}

void TestDecodeToUtf8() {
    const std::string utf8 = "背景/タイトル.png";
    std::string cp932;
    Check(artc::Utf8ToShiftJis(utf8, cp932), "encode cp932 for decode test");
    std::string back;
    Check(artc::DecodeToUtf8(cp932, "cp932", back) && back == utf8, "cp932 decode");
    Check(artc::DecodeToUtf8(cp932, "shift_jis", back) && back == utf8, "shift_jis decode");
    Check(artc::DecodeToUtf8(utf8, "utf-8", back) && back == utf8, "utf-8 passthrough");
    Check(artc::DecodeToUtf8(utf8, "", back) && back == utf8, "empty charset passthrough");
}

void TestPackChainGap() {
    // base + .000 + .002 (a ripper-missing .001): the chain must still load
    // .002 instead of stopping at the gap.
    const std::string base = WriteTemp(BuildPack('8', {{"a.txt", {'A'}}}), "artc_gap_root.pfs");
    WriteTemp(BuildPack('8', {{"b.txt", {'B'}}}), "artc_gap_root.pfs.000");
    const std::string vol2 =
        WriteTemp(BuildPack('8', {{"c.txt", {'C'}}}), "artc_gap_root.pfs.002");

    artc::PackManager packs;
    Check(packs.OpenChain(base, {}), "open chain with a missing volume");
    Check(packs.Packs().size() == 3, "chain loads volumes past the gap");
    std::vector<uint8_t> out;
    Check(packs.Read("c.txt", out) && out == std::vector<uint8_t>({'C'}),
          "read a file stored after the gap");
    Check(packs.Read("a.txt", out) && out == std::vector<uint8_t>({'A'}), "base file still reads");

    std::filesystem::remove(base);
    std::filesystem::remove(base + ".000");
    std::filesystem::remove(vol2);
}

void TestDescriptorProvider() {
#if defined(_WIN32)
    // The descriptor provider is used by SAF hosts; Windows keeps the path
    // based reader and is covered by the ordinary chain test above.
    return;
#else
    const std::string path = WriteTemp(BuildPack('8', {{"provider.txt", {'P'}}}),
                                       "artc_provider_root.pfs");
    artc::PackManager::FileProvider provider;
    provider.openRead = [](const std::string &name) {
        return ::open(name.c_str(), O_RDONLY);
    };
    artc::PackManager packs;
    Check(packs.OpenChain(path, {}, provider), "open pack through descriptor provider");
    std::vector<uint8_t> out;
    Check(packs.Read("provider.txt", out) && out == std::vector<uint8_t>({'P'}),
          "read packed entry through retained descriptor");
    std::filesystem::remove(path);
#endif
}

void TestMountDifferentialAndEdgeCases() {
    const auto dir = std::filesystem::temp_directory_path() / "artc_pf8_diff_suite";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir);

    auto write_in = [&](const std::string &name, const std::vector<uint8_t> &bytes) -> std::string {
        const auto p = dir / name;
        std::ofstream out(p, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        return p.string();
    };

    const std::string utf8_name = "脚本/共通.txt";
    std::string cp932_name;
    Check(artc::Utf8ToShiftJis(utf8_name, cp932_name), "encode cp932 for mixed-encoding chain");

    const auto base = write_in("root.pfs", BuildPack('8', {
        {"shared.txt", {'B', 'A', 'S', 'E'}},
        {"only_base.txt", {'O', '0'}},
        {cp932_name, {'S', 'J', 'I', 'S'}},
        {"sidecar_over.txt", {'P', 'A', 'C', 'K'}},
    }));
    // .000 overrides shared.txt with pf6 clear text
    write_in("root.pfs.000", BuildPack('6', {
        {"shared.txt", {'P', '0', '0', '0', '!'}},
        {"utf8_only.txt", {'U', '8'}},
    }));
    // .040 overrides shared.txt and utf8_only.txt across a sparse gap
    write_in("root.pfs.040", BuildPack('8', {
        {"shared.txt", {'P', '0', '4', '0', 'X', 'Y'}},
        {"utf8_only.txt", {'U', '4', '0'}},
        {"truncated.txt", {'T', '0', '1', '2', '3', '4', '5'}},
    }));
    // Sibling unrelated game pack in same directory — must NOT be mounted
    const auto other = write_in("other.pfs", BuildPack('8', {
        {"other_only.txt", {'N', 'O', 'P', 'E'}},
        {"shared.txt", {'O', 'T', 'H', 'R'}},
    }));
    // macOS AppleDouble sidecar file matching .001 — must be ignored cleanly
    write_in("._root.pfs.001", {'\x00', '\x05', '\x16', '\x07', 'j', 'u', 'n', 'k'});
    // Loose sidecar files beside the pack
    write_in("loose_only.txt", {'L', 'O', 'O', 'S', 'E'});
    write_in("sidecar_over.txt", {'D', 'I', 'S', 'K'});

    // Open two independent PackManager instances simultaneously
    artc::PackManager pm_main;
    artc::PackManager pm_other;
    Check(pm_main.OpenChain(base, {}), "open main chain (.pfs + .000 + .040)");
    Check(pm_other.OpenChain(other, {}), "open sibling game chain simultaneously");
    Check(pm_main.Packs().size() == 3, "main chain loads exactly 3 volumes (ignores other.pfs and ._*)");
    Check(pm_other.Packs().size() == 1, "sibling chain loads only other.pfs");
    Check(!pm_main.Exists("other_only.txt"), "main chain does not see sibling pack");
    Check(pm_other.Exists("other_only.txt"), "sibling chain sees its own entry");

    // Cross-check Read, Exists, and winning volume Pf8Reader::ReadRange byte-for-byte
    std::vector<uint8_t> got;
    Check(pm_main.Exists("shared.txt") && pm_main.Read("shared.txt", got), "read overridden shared.txt");
    Check(got == std::vector<uint8_t>({'P', '0', '4', '0', 'X', 'Y'}), "volume .040 wins over .000 and base");
    artc::Pf8Entry win_e;
    Check(pm_main.Packs().back()->Find("shared.txt", win_e), "winning volume exposes shared.txt");
    std::vector<uint8_t> slice;
    Check(pm_main.Packs().back()->ReadRange(win_e, 1, 4, slice) &&
              slice == std::vector<uint8_t>(got.begin() + 1, got.begin() + 5),
          "ReadRange on winning volume matches PackManager::Read slice");

    // Mixed encoding lookup across chain
    Check(pm_main.Exists(utf8_name) && pm_main.Read(utf8_name, got) &&
              got == std::vector<uint8_t>({'S', 'J', 'I', 'S'}),
          "mixed-encoding cp932 lookup via utf8 query");
    Check(pm_main.Read("utf8_only.txt", got) && got == std::vector<uint8_t>({'U', '4', '0'}),
          "later volume overrides utf8_only.txt");

    // Loose sidecar: fallback when absent, overridden when packed
    Check(pm_main.Exists("loose_only.txt") && pm_main.Read("loose_only.txt", got) &&
              got == std::vector<uint8_t>({'L', 'O', 'O', 'S', 'E'}),
          "loose sidecar reads when absent from packs");
    Check(pm_main.Read("sidecar_over.txt", got) &&
              got == std::vector<uint8_t>({'P', 'A', 'C', 'K'}),
          "packed entry overrides loose sidecar");

    // High-priority entry EXISTS but Read fails (truncated payload in .040):
    // MUST return false instead of silently falling back to stale base content!
    {
        auto base_stale = BuildPack('8', {{"broken.txt", {'S', 'T', 'A', 'L', 'E'}}});
        auto patch_trunc = BuildPack('8', {{"broken.txt", {'N', 'E', 'W', '0', '1', '2', '3', '4', '5', '6'}}});
        // Truncate the last 5 bytes of the patch volume payload while keeping its header valid.
        patch_trunc.resize(patch_trunc.size() - 5);
        const auto sdir = dir / "stale_test";
        std::filesystem::create_directories(sdir);
        const auto sbase = sdir / "root.pfs";
        const auto spatch = sdir / "root.pfs.040";
        {
            std::ofstream f(sbase, std::ios::binary);
            f.write(reinterpret_cast<const char *>(base_stale.data()), static_cast<std::streamsize>(base_stale.size()));
        }
        {
            std::ofstream f(spatch, std::ios::binary);
            f.write(reinterpret_cast<const char *>(patch_trunc.data()), static_cast<std::streamsize>(patch_trunc.size()));
        }
        artc::PackManager spm;
        Check(spm.OpenChain(sbase.string(), {}), "open stale-fallback test chain");
        Check(spm.Exists("broken.txt"), "truncated high-priority entry still reports Exists");
        std::vector<uint8_t> broken_out;
        Check(!spm.Read("broken.txt", broken_out),
              "PackManager::Read must NOT fall back to stale base when winning volume read fails");
    }

    std::filesystem::remove_all(dir, ec);
}

} // namespace

int main() {
    TestEncryptedCaseAndRange();
    TestClearTextPf2();
    TestShiftJisLookup();
    TestDecodeToUtf8();
    TestPackChainGap();
    TestDescriptorProvider();
    TestMountDifferentialAndEdgeCases();
    if (g_failures == 0) std::cout << "pf8_regressions: ok\n";
    return g_failures == 0 ? 0 : 1;
}
