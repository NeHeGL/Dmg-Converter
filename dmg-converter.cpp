/*
 * dmg-converter.cpp — DMG (UDIF) parsing & ISO conversion
 * Part of dmgconverter  —  2026 Jeff Molofee (NeHe)
 */

#include "dmg-converter.h"
#include <stdexcept>
#include <cstring>
#include <cstdio>
#include <algorithm>
#include <filesystem>
#include <memory>

#include <miniz.h>          // zlib blocks
#include <lzma.h>           // LZMA blocks
#ifdef _WIN32
#define NOMINMAX            // bzlib.h pulls in windows.h
#endif
#include <bzlib.h>          // bzip2 blocks
#include <lzfse.h>          // LZFSE blocks

#ifndef _WIN32
#include <sys/types.h>
#define _fseeki64 fseeko
#define _ftelli64 ftello
#endif

// File names arrive as UTF-8 on every system.
static FILE* openFile(const std::string& path, const char* mode) {
#ifdef _WIN32
    std::wstring wmode(mode, mode + strlen(mode));
    return _wfopen(std::filesystem::u8path(path).c_str(), wmode.c_str());
#else
    return fopen(path.c_str(), mode);
#endif
}
struct FileCloser { void operator()(FILE* f) const { if (f) fclose(f); } };
using File = std::unique_ptr<FILE, FileCloser>;

// ── Big-endian readers ────────────────────────────────────────────────────────
static uint32_t beU32(const uint8_t* p) {
    return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];
}
static uint64_t beU64(const uint8_t* p) {
    return ((uint64_t)beU32(p)<<32)|beU32(p+4);
}
// ── UDIF koly trailer ─────────────────────────────────────────────────────────
struct UDIFTrailer {
    uint32_t version;
    uint64_t plistOffset;
    uint64_t plistLength;
    uint64_t sectorCount;
};

// Scan backwards through the file for the 'koly' signature.
// Returns file offset of koly block, or -1 if not found.
static int64_t findKoly(FILE* f, int64_t fileSize) {
    const uint8_t KOLY[4] = {'k','o','l','y'};
    const int64_t CHUNK = 4*1024*1024;
    const int OVERLAP = 3;

    std::vector<uint8_t> buf;
    int64_t pos = fileSize;
    std::vector<uint8_t> leftover;

    while (pos > 0) {
        int64_t readSize = std::min(CHUNK, pos);
        pos -= readSize;
        buf.resize((size_t)(readSize + leftover.size()));
        _fseeki64(f, pos, SEEK_SET);
        fread(buf.data(), 1, (size_t)readSize, f);
        // append leftover at end
        if (!leftover.empty())
            memcpy(buf.data() + readSize, leftover.data(), leftover.size());

        // search backwards for 'koly'
        for (int64_t i = (int64_t)buf.size() - 4; i >= 0; --i) {
            if (memcmp(buf.data()+i, KOLY, 4) == 0) {
                int64_t candidate = pos + i;
                // validate version field (bytes 4-7 of koly block)
                uint8_t hdr[8];
                _fseeki64(f, candidate, SEEK_SET);
                if (fread(hdr, 1, 8, f) == 8) {
                    uint32_t ver = beU32(hdr+4);
                    if (ver >= 1 && ver <= 4)
                        return candidate;
                }
            }
        }
        // keep last OVERLAP bytes as leftover for next iteration
        leftover.assign(buf.begin(), buf.begin() + std::min((int64_t)OVERLAP, (int64_t)buf.size()));
    }
    return -1;
}

static UDIFTrailer parseKoly(FILE* f, int64_t kolyOffset) {
    uint8_t data[512];
    _fseeki64(f, kolyOffset, SEEK_SET);
    if (fread(data, 1, 512, f) < 512)
        throw std::runtime_error("Failed to read UDIF trailer");
    if (beU32(data) != UDIF_SIGNATURE)
        throw std::runtime_error("Invalid UDIF signature");
    UDIFTrailer t{};
    t.version     = beU32(data+4);
    t.plistOffset = beU64(data+216);
    t.plistLength = beU64(data+224);
    t.sectorCount = beU64(data+492);
    return t;
}
// ── Plist / blkx parsing ──────────────────────────────────────────────────────
// We parse just enough of the Apple plist XML to extract blkx <data> blocks.
// No external XML library needed — the format is predictable enough.

// Read plist bytes from file at the koly-recorded offset, or scan before koly.
static std::vector<uint8_t> readPlist(FILE* f, const UDIFTrailer& udif, int64_t kolyOffset) {
    if (udif.plistLength == 0)
        throw std::runtime_error("DMG has no embedded plist");
    std::vector<uint8_t> buf(udif.plistLength);
    _fseeki64(f, (int64_t)udif.plistOffset, SEEK_SET);
    fread(buf.data(), 1, buf.size(), f);
    return buf;
}

// Scan up to 2 MB before kolyOffset for <?xml or bplist00
static std::vector<uint8_t> findPlistBeforeKoly(FILE* f, int64_t kolyOffset) {
    const int64_t WINDOW = 2*1024*1024;
    int64_t start = std::max((int64_t)0, kolyOffset - WINDOW);
    int64_t sz = kolyOffset - start;
    std::vector<uint8_t> region((size_t)sz);
    _fseeki64(f, start, SEEK_SET);
    fread(region.data(), 1, region.size(), f);

    // Search backwards for <?xml
    for (int64_t i = sz - 5; i >= 0; --i) {
        if (memcmp(region.data()+i, "<?xml", 5) == 0) {
            // find </plist>
            const char* endTag = "</plist>";
            int64_t endLen = 8;
            for (int64_t j = sz - endLen; j >= i; --j) {
                if (memcmp(region.data()+j, endTag, endLen) == 0) {
                    int64_t len = j + endLen - i;
                    return std::vector<uint8_t>(region.begin()+i, region.begin()+i+len);
                }
            }
            return std::vector<uint8_t>(region.begin()+i, region.end());
        }
    }
    return {};
}

// Decode base64 (plist <data> blocks)
static std::vector<uint8_t> decodeBase64(const std::string& s) {
    static const char* enc = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::vector<uint8_t> out;
    out.reserve(s.size() * 3 / 4);
    int val = 0, bits = -8;
    for (unsigned char c : s) {
        if (c == '=' || c == '\n' || c == '\r' || c == ' ' || c == '\t') continue;
        const char* p = strchr(enc, c);
        if (!p) continue;
        val = (val << 6) + (int)(p - enc);
        bits += 6;
        if (bits >= 0) {
            out.push_back((uint8_t)((val >> bits) & 0xFF));
            bits -= 8;
        }
    }
    return out;
}

// Extract (name, raw_blkx_data) pairs from plist XML bytes
static std::vector<std::pair<std::string,std::vector<uint8_t>>>
parsePlistBlkx(const std::vector<uint8_t>& plist) {
    // Convert to string for searching
    std::string xml(plist.begin(), plist.end());
    std::vector<std::pair<std::string,std::vector<uint8_t>>> result;

    // Find the blkx array
    size_t blkxPos = xml.find("\"blkx\"");
    if (blkxPos == std::string::npos) blkxPos = xml.find(">blkx<");
    if (blkxPos == std::string::npos) return result;

    // Walk through <dict> entries after blkx
    size_t pos = blkxPos;
    while (true) {
        // Find next <dict>
        size_t dictStart = xml.find("<dict>", pos);
        if (dictStart == std::string::npos) break;
        size_t dictEnd = xml.find("</dict>", dictStart);
        if (dictEnd == std::string::npos) break;
        std::string entry = xml.substr(dictStart, dictEnd - dictStart + 7);
        pos = dictEnd + 7;

        // Extract Name
        std::string name;
        size_t nk = entry.find(">Name<");
        if (nk != std::string::npos) {
            size_t vs = entry.find("<string>", nk);
            size_t ve = entry.find("</string>", nk);
            if (vs != std::string::npos && ve != std::string::npos)
                name = entry.substr(vs+8, ve-(vs+8));
        }

        // Extract <data> block
        size_t ds = entry.find("<data>");
        size_t de = entry.find("</data>");
        if (ds == std::string::npos || de == std::string::npos) continue;
        std::string b64 = entry.substr(ds+6, de-(ds+6));
        std::vector<uint8_t> raw = decodeBase64(b64);
        if (raw.size() < 4) continue;
        result.emplace_back(name, std::move(raw));

        // Stop if we hit </array> (end of blkx list)
        if (xml.find("</array>", dictEnd) < xml.find("<dict>", pos))
            break;
    }
    return result;
}
// ── BlkxTable parser ──────────────────────────────────────────────────────────
static BlkxTable parseBlkx(const std::vector<uint8_t>& data) {
    if (data.size() < 204)
        throw std::runtime_error("blkx data too small");
    uint32_t sig = beU32(data.data());
    if (sig != 0x6D697368u) // 'mish'
        throw std::runtime_error("Invalid blkx signature");
    BlkxTable t{};
    t.sectorNumber = beU64(data.data()+8);
    t.sectorCount  = beU64(data.data()+16);
    t.dataOffset   = beU64(data.data()+24);
    uint32_t numRuns = beU32(data.data()+200);
    size_t off = 204;
    for (uint32_t i = 0; i < numRuns; ++i) {
        if (off + 40 > data.size()) throw std::runtime_error("The block table is cut short");
        BlkxRun r{};
        r.type        = beU32(data.data()+off);
        r.comment     = beU32(data.data()+off+4);
        r.sectorStart = beU64(data.data()+off+8);
        r.sectorCount = beU64(data.data()+off+16);
        r.compOffset  = beU64(data.data()+off+24);
        r.compLength  = beU64(data.data()+off+32);
        t.runs.push_back(r);
        off += 40;
    }
    return t;
}

// ── ADC decompressor ──────────────────────────────────────────────────────────
static std::vector<uint8_t> adcDecompress(const uint8_t* src, size_t srcLen) {
    std::vector<uint8_t> out;
    out.reserve(srcLen * 4);
    size_t i = 0;
    while (i < srcLen) {
        uint8_t b = src[i++];
        if (b & 0x80) {
            // Plain bytes
            int count = (b & 0x7F) + 1;
            for (int k = 0; k < count && i < srcLen; ++k)
                out.push_back(src[i++]);
        } else if (b & 0x40) {
            // Long run
            int count = (b & 0x3F) + 4;
            if (i + 1 >= srcLen) break;
            uint32_t offset = ((uint32_t)src[i] << 8) | src[i+1];
            i += 2;
            int pos = (int)out.size() - (int)offset - 1;
            for (int k = 0; k < count; ++k)
                out.push_back((pos+k >= 0 && pos+k < (int)out.size()) ? out[pos+k] : 0);
        } else {
            // Short run
            int count = ((b & 0x3F) >> 2) + 3;
            if (i >= srcLen) break;
            uint32_t offset = ((uint32_t)(b & 0x03) << 8) | src[i++];
            int pos = (int)out.size() - (int)offset - 1;
            for (int k = 0; k < count; ++k)
                out.push_back((pos+k >= 0 && pos+k < (int)out.size()) ? out[pos+k] : 0);
        }
    }
    return out;
}
// ── Helper: get blkx list from a DMG file ─────────────────────────────────────
using BlkxList = std::vector<std::pair<std::string,std::vector<uint8_t>>>;

static BlkxList getBlkxList(FILE* f, int64_t fileSize) {
    int64_t kolyOff = findKoly(f, fileSize);
    if (kolyOff < 0)
        throw std::runtime_error("Not a valid DMG file: UDIF 'koly' signature not found");

    UDIFTrailer udif = parseKoly(f, kolyOff);

    // Try primary plist
    BlkxList blkx;
    try {
        auto plist = readPlist(f, udif, kolyOff);
        if (!plist.empty() && plist[0] == '<')
            blkx = parsePlistBlkx(plist);
    } catch (...) {}

    // Fallback: scan before koly
    if (blkx.empty()) {
        auto fb = findPlistBeforeKoly(f, kolyOff);
        if (!fb.empty())
            blkx = parsePlistBlkx(fb);
    }

    if (blkx.empty())
        throw std::runtime_error("No readable partition map (blkx) found in DMG");
    return blkx;
}

// ── Block decoding ────────────────────────────────────────────────────────────
// Unpacks one compressed block into exactly out.size() bytes, or throws: a
// partly decoded block would give an image that looks fine and is not.
static void decodeBlock(uint32_t type, const std::vector<uint8_t>& in, std::vector<uint8_t>& out) {
    bool ok = false;
    if (type == BLOCK_ZLIB) {
        mz_ulong n = (mz_ulong)out.size();
        ok = mz_uncompress(out.data(), &n, in.data(), (mz_ulong)in.size()) == MZ_OK && n == out.size();
    } else if (type == BLOCK_BZIP2) {
        unsigned int n = (unsigned int)out.size();
        ok = BZ2_bzBuffToBuffDecompress((char*)out.data(), &n, (char*)in.data(),
                                        (unsigned int)in.size(), 0, 0) == BZ_OK && n == out.size();
    } else if (type == BLOCK_LZMA) {
        uint64_t memory = 1ull << 30;
        size_t used = 0, made = 0;
        ok = lzma_stream_buffer_decode(&memory, 0, nullptr, in.data(), &used, in.size(),
                                       out.data(), &made, out.size()) == LZMA_OK && made == out.size();
    } else if (type == BLOCK_LZFSE) {
        // One spare byte tells a full block from one that would not fit.
        std::vector<uint8_t> room(out.size() + 1);
        ok = lzfse_decode_buffer(room.data(), room.size(), in.data(), in.size(), nullptr) == out.size();
        if (ok) std::copy(room.begin(), room.end() - 1, out.begin());
    } else {
        std::vector<uint8_t> dec = adcDecompress(in.data(), in.size());
        ok = dec.size() == out.size();
        if (ok) out.swap(dec);
    }
    if (!ok)
        throw std::runtime_error("A compressed block is damaged; nothing was converted");
}

static std::string hexType(uint32_t type) {
    char buf[16];
    snprintf(buf, sizeof(buf), "0x%08X", type);
    return buf;
}

// ── Public: convertDmgToIso ───────────────────────────────────────────────────
void convertDmgToIso(const std::string& dmgPath,
                     const std::string& isoPath,
                     ProgressCb         cb) {
    auto report = [&](int pct, const std::string& msg) {
        if (cb) cb(pct, msg);
    };

    report(0, "Opening DMG file...");
    File f(openFile(dmgPath, "rb"));
    if (!f) throw std::runtime_error("Cannot open DMG file: " + dmgPath);

    _fseeki64(f.get(), 0, SEEK_END);
    int64_t fileSize = _ftelli64(f.get());
    if (fileSize < 512) throw std::runtime_error("File too small to be a valid DMG");

    report(5, "Searching for UDIF koly block...");
    BlkxList blkx = getBlkxList(f.get(), fileSize);

    // Build tables, check that every block can be decoded, and total the sectors
    report(10, "Parsing partition map...");
    std::vector<BlkxTable> tables;
    uint64_t totalSectors = 0;
    size_t totalRuns = 0, doneRuns = 0;
    for (auto& [name, data] : blkx) {
        BlkxTable t = parseBlkx(data);
        for (auto& r : t.runs) {
            if (r.type != BLOCK_ZERO && r.type != BLOCK_IGNORE && r.type != BLOCK_RAW &&
                r.type != BLOCK_ZLIB && r.type != BLOCK_ADC && r.type != BLOCK_BZIP2 &&
                r.type != BLOCK_LZFSE && r.type != BLOCK_LZMA &&
                r.type != BLOCK_TERM && r.type != BLOCK_COMMENT)
                throw std::runtime_error("This DMG uses a compression that is not supported (block type "
                                         + hexType(r.type) + ")");
        }
        totalSectors = std::max(totalSectors, t.sectorNumber + t.sectorCount);
        totalRuns += t.runs.size();
        tables.push_back(std::move(t));
    }
    if (tables.empty() || totalSectors == 0)
        throw std::runtime_error("No valid block tables found in DMG");

    report(20, "Converting " + std::to_string(totalSectors) + " sectors...");

    // Written under a temporary name, so a failed conversion leaves no image behind
    namespace fs = std::filesystem;
    const std::string partPath = isoPath + ".part";
    std::error_code ec;
    File out(openFile(partPath, "wb"));
    if (!out) throw std::runtime_error("Cannot create output file: " + isoPath);

    try {
        auto write = [&](uint64_t offset, const std::vector<uint8_t>& bytes) {
            if (_fseeki64(out.get(), (int64_t)offset, SEEK_SET) != 0 ||
                fwrite(bytes.data(), 1, bytes.size(), out.get()) != bytes.size())
                throw std::runtime_error("Cannot write the output file (is the disk full?)");
        };

        // Pre-allocate output
        write(totalSectors * SECTOR_SIZE - 1, std::vector<uint8_t>(1, 0));

        std::vector<uint8_t> in, plain;
        for (auto& table : tables) {
            for (auto& run : table.runs) {
                ++doneRuns;
                if (run.type != BLOCK_TERM && run.type != BLOCK_COMMENT && run.type != BLOCK_ZERO &&
                    run.type != BLOCK_IGNORE && run.sectorCount != 0) {
                    // Both sizes come from the file; refuse absurd ones before allocating
                    const uint64_t LIMIT = 1ull << 30;
                    if (run.compLength > LIMIT || run.sectorCount > LIMIT / SECTOR_SIZE ||
                        run.compLength > (uint64_t)fileSize)
                        throw std::runtime_error("A block in this DMG has an impossible size");
                    in.resize((size_t)run.compLength);
                    if (_fseeki64(f.get(), (int64_t)(table.dataOffset + run.compOffset), SEEK_SET) != 0 ||
                        fread(in.data(), 1, in.size(), f.get()) != in.size())
                        throw std::runtime_error("The DMG file is cut short");

                    uint64_t outOff = (table.sectorNumber + run.sectorStart) * SECTOR_SIZE;
                    if (run.type == BLOCK_RAW) {
                        write(outOff, in);
                    } else {
                        plain.assign((size_t)(run.sectorCount * SECTOR_SIZE), 0);
                        decodeBlock(run.type, in, plain);
                        write(outOff, plain);
                    }
                }
                if (totalRuns > 0) {
                    int pct = 20 + (int)(75 * doneRuns / totalRuns);
                    report(pct, "Converting... (" + std::to_string(doneRuns) + "/" + std::to_string(totalRuns) + " blocks)");
                }
            }
        }

        if (fclose(out.release()) != 0)
            throw std::runtime_error("Cannot write the output file (is the disk full?)");
        fs::rename(fs::u8path(partPath), fs::u8path(isoPath), ec);
        if (ec) throw std::runtime_error("Cannot save the output file: " + ec.message());
    } catch (...) {
        out.reset();
        fs::remove(fs::u8path(partPath), ec);
        throw;
    }
    report(100, "Conversion complete!");
}

// ── Public: listPartitions ────────────────────────────────────────────────────
std::vector<Partition> listPartitions(const std::string& dmgPath) {
    File f(openFile(dmgPath, "rb"));
    if (!f) throw std::runtime_error("Cannot open: " + dmgPath);
    _fseeki64(f.get(), 0, SEEK_END);
    int64_t sz = _ftelli64(f.get());
    BlkxList blkx = getBlkxList(f.get(), sz);

    std::vector<Partition> result;
    int idx = 0;
    for (auto& [name, data] : blkx) {
        Partition p{};
        p.index = idx++;
        p.name  = name;
        try {
            BlkxTable t = parseBlkx(data);
            p.sectors     = t.sectorCount;
            p.startSector = t.sectorNumber;
            p.sizeMB      = (double)(t.sectorCount * SECTOR_SIZE) / (1024.0*1024.0);
            p.runs = 0;
            for (auto& r : t.runs)
                if (r.type != BLOCK_TERM && r.type != BLOCK_COMMENT && r.sectorCount > 0)
                    ++p.runs;
        } catch (...) {}
        result.push_back(p);
    }
    return result;
}
