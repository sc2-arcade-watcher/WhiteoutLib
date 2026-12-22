// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Fernando Sahmkow

/// casc_index_test: Validates CASC .idx file parsing against real corpus data.

#include "../src/whiteout/storages/casc/tables/index.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace whiteout;
using namespace whiteout::storages::casc;

static std::string findCorpusBase() {
    for (auto& p : {"Corpus/CASC", "../Corpus/CASC", "../../Corpus/CASC",
                     "C:/Projects/WhiteoutLib/Corpus/CASC"}) {
        if (std::filesystem::exists(p))
            return p;
    }
    return "";
}

TEST_CASE("Load D3 .idx files", "[casc][index][corpus]") {
    auto corpus = findCorpusBase();
    if (corpus.empty()) { SKIP("Corpus not found"); }

    auto table = IndexTable::load(corpus + "/Diablo III/Data");
    CHECK(table.entryCount() > 0);
    CHECK(table.entryCount() > 1000);
}

TEST_CASE("Load WC3 .idx files", "[casc][index][corpus]") {
    auto corpus = findCorpusBase();
    if (corpus.empty()) { SKIP("Corpus not found"); }

    auto table = IndexTable::load(corpus + "/Warcraft III/Data");
    CHECK(table.entryCount() > 0);
    CHECK(table.entryCount() > 1000);
}

TEST_CASE("Index lookup nonexistent EKey", "[casc][index][corpus]") {
    auto corpus = findCorpusBase();
    if (corpus.empty()) { SKIP("Corpus not found"); }

    auto table = IndexTable::load(corpus + "/Warcraft III/Data");
    std::array<u8, 9> fakeKey{};
    fakeKey.fill(0xFF);
    CHECK(table.find(fakeKey) == nullptr);
}

TEST_CASE("Index insert and find", "[casc][index]") {
    IndexTable table;
    IndexEntry entry;
    entry.eKey = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09};
    entry.archiveIndex = 42;
    entry.archiveOffset = 12345;
    entry.encodedSize = 6789;
    table.insert(entry);

    CHECK(table.entryCount() == 1);

    auto found = table.find(std::span<const u8>(entry.eKey.data(), 9));
    REQUIRE(found != nullptr);
    CHECK(found->archiveIndex == 42);
    CHECK(found->archiveOffset == 12345);
    CHECK(found->encodedSize == 6789);
}

TEST_CASE("Index serialize round-trip", "[casc][index]") {
    IndexTable table;

    for (u32 i = 0; i < 10; ++i) {
        IndexEntry entry;
        entry.eKey[0] = u8(i);
        entry.eKey[1] = u8(i + 1);
        entry.eKey[2] = u8(i + 2);
        entry.archiveIndex = i;
        entry.archiveOffset = i * 1000;
        entry.encodedSize = i * 100 + 50;
        table.insert(entry);
    }

    CHECK(table.entryCount() == 10);

    auto serialized = table.serialize();
    CHECK_FALSE(serialized.empty());
}

namespace {

IndexEntry makeEntry(u8 keyByte, u32 offset, u32 size) {
    IndexEntry e;
    e.eKey.fill(0);
    std::fill_n(e.eKey.begin(), 9, keyByte);
    e.archiveOffset = offset;
    e.encodedSize = size;
    return e;
}

/// Write one version-7 .idx file holding @p records in exactly this order.
void writeIdx(const std::filesystem::path& path, const std::vector<IndexEntry>& records) {
    std::vector<u8> file(40 + records.size() * 18, 0);
    file[0] = 16; // header data size
    file[8] = 7;  // version
    file[12] = 4; // size field length
    file[13] = 5; // offset field length
    file[14] = 9; // key length
    file[15] = 30;
    u32 const dataSize = u32(records.size() * 18);
    std::memcpy(file.data() + 32, &dataSize, 4);
    u8* out = file.data() + 40;
    for (auto const& r : records) {
        std::memcpy(out, r.eKey.data(), 9);
        u64 const packed = (u64(r.archiveIndex) << 30) | r.archiveOffset;
        for (int i = 0; i < 5; ++i)
            out[9 + i] = u8(packed >> (8 * (4 - i)));
        std::memcpy(out + 14, &r.encodedSize, 4);
        out += 18;
    }
    std::ofstream(path, std::ios::binary)
        .write(reinterpret_cast<const char*>(file.data()), std::streamsize(file.size()));
}

} // namespace

// A blob that is only partly on disk is listed several times under one key.
TEST_CASE("Index keeps the largest record of a repeated key", "[casc][index]") {
    namespace fs = std::filesystem;
    fs::path const dir = fs::temp_directory_path() / "whiteout_casc_index_repeated";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir / "data");

    IndexEntry const full = makeEntry(0x02, 1000, 5000);
    IndexEntry const shorter = makeEntry(0x02, 1000, 3000);
    IndexEntry const inside = makeEntry(0x02, 3000, 1000);
    IndexEntry const before = makeEntry(0x01, 0, 1000);
    IndexEntry const after = makeEntry(0x03, 6000, 700);

    std::vector<IndexEntry> records;
    SECTION("client order") {
        records = {before, full, shorter, inside, after};
    }
    SECTION("reverse order") {
        records = {before, inside, shorter, full, after};
    }
    SECTION("equal sizes keep the first") {
        records = {before, full, makeEntry(0x02, 9000, 5000), after};
    }
    // Keys of 0x0N bytes all fall in bucket 0.
    writeIdx(dir / "data" / "0000000001.idx", records);

    auto const u8dir = dir.u8string();
    std::string const dataDir(u8dir.begin(), u8dir.end());
    for (bool const lazy : {false, true}) {
        CAPTURE(lazy);
        auto table = lazy ? IndexTable::loadLazyBuckets(dataDir) : IndexTable::load(dataDir);
        for (auto const& want : {before, full, after}) {
            auto const* got = table.find(std::span<const u8>(want.eKey.data(), 9));
            REQUIRE(got != nullptr);
            CHECK(got->archiveOffset == want.archiveOffset);
            CHECK(got->encodedSize == want.encodedSize);
        }
        CHECK(table.entryCount() == 3);
    }

    fs::remove_all(dir, ec);
}
