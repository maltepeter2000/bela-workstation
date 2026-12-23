// eps_imgwrite — writing into images of every format the loader reads (see eps_imgwrite.h).
#include "eps_imgwrite.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <sys/stat.h>

namespace eps {

namespace {
uint16_t le16(const uint8_t *p) { return uint16_t(p[0] | p[1] << 8); }
uint32_t le32(const uint8_t *p) { return uint32_t(p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24); }

bool readFileBytes(const std::string &path, std::vector<uint8_t> &d) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    d.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}
bool writeFileBytes(const std::string &path, const std::vector<uint8_t> &d) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(reinterpret_cast<const char *>(d.data()), std::streamsize(d.size()));
    return bool(f);
}
bool exists(const std::string &p) {
    struct stat st;
    return stat(p.c_str(), &st) == 0;
}
// EDE / EDA: where the skip table is, how long
void edeTable(ImageFormat f, size_t &off, size_t &len) {
    off = f == ImageFormat::Ede ? 160 : 96;
    len = f == ImageFormat::Ede ? 200 : 400;
}
bool fillerBlock(const uint8_t *b) {             // the formatting pattern of an empty block
    for (size_t j = 0; j < 512; j += 2) if (b[j] != 0x6D || b[j + 1] != 0xB6) return false;
    return true;
}

// CRC-CCITT (0x1021, from FFFF) as the floppy controller computes it
uint16_t crc16(uint16_t c, uint8_t v) {
    c ^= uint16_t(v << 8);
    for (int k = 0; k < 8; ++k) c = uint16_t(c & 0x8000 ? c << 1 ^ 0x1021 : c << 1);
    return c;
}
}  // namespace

bool imageWritable(const std::string &path) {
    Disk d;
    std::string err;
    if (!d.open(path, err)) return false;
    const ImageFormat f = d.format();
    if (f == ImageFormat::Raw || f == ImageFormat::Ede || f == ImageFormat::Eda || f == ImageFormat::Gkh) return true;
    return f == ImageFormat::Hfe;                // (EFE: a file of its own; Mirage, a Mirage HFE too: not written)
}

bool unpackImage(const std::vector<uint8_t> &file, ImageFormat f, std::vector<uint8_t> &raw, size_t &gkhOffset,
                 std::string &err) {
    raw.clear();
    const uint8_t *p = file.data();
    const size_t n = file.size();
    if (f == ImageFormat::Ede || f == ImageFormat::Eda) {
        size_t toff = 0, tlen = 0;
        edeTable(f, toff, tlen);
        if (n < 512) { err = "EDE too short"; return false; }
        size_t at = 512;
        for (size_t b = 0; b < tlen * 8; ++b) {
            const bool skipped = (p[toff + b / 8] >> (7 - b % 8)) & 1;
            if (skipped) {
                for (int j = 0; j < 256; ++j) { raw.push_back(0x6D); raw.push_back(0xB6); }
                continue;
            }
            if (at + 512 > n) break;             // (a shorter disk: the rest is not there)
            raw.insert(raw.end(), p + at, p + at + 512);
            at += 512;
        }
        return true;
    }
    if (f == ImageFormat::Gkh) {
        const unsigned tags = n >= 8 ? le16(p + 6) : 0;
        for (unsigned i = 0; i < tags; ++i) {
            const size_t base = 8 + 10 * size_t(i);
            if (base + 10 > n) break;
            if (p[base] != 0x0B) continue;
            const uint32_t len = le32(p + base + 2), off = le32(p + base + 6);
            if (size_t(off) + len > n) break;
            raw.assign(p + off, p + off + len);
            gkhOffset = off;
            return true;
        }
        err = "GKH has no image tag";
        return false;
    }
    if (f == ImageFormat::Hfe) return decodeHfe(file, raw, err);
    err = "format not written";
    return false;
}

bool patchHfe(std::vector<uint8_t> &hfe, const std::vector<uint8_t> &raw, std::string &err) {
    if (hfe.size() < 1024 || std::memcmp(hfe.data(), "HXCPICFE", 8) != 0) { err = "not an HFE image"; return false; }
    const unsigned tracks = hfe[9], sides = hfe[10];
    const size_t list = size_t(le16(hfe.data() + 18)) * 512;
    if (tracks == 0 || sides == 0 || sides > 2 || list + 4 * tracks > hfe.size()) { err = "HFE header invalid"; return false; }
    const size_t perSide = raw.size() / 512 / (size_t(tracks) * sides);   // sectors (512 bytes) per side
    if (perSide == 0 || perSide * 512 * tracks * sides != raw.size()) { err = "HFE: raw image of another size"; return false; }
    std::vector<uint8_t> bits;
    for (unsigned t = 0; t < tracks; ++t) {
        const size_t off = size_t(le16(hfe.data() + list + 4 * t)) * 512, len = le16(hfe.data() + list + 4 * t + 2);
        if (off + len > hfe.size()) continue;
        for (unsigned side = 0; side < sides; ++side) {
            bits.clear();                        // as decodeHfe: 256-byte halves per side, LSB first
            for (size_t b = 0; b < len; b += 512)
                for (size_t i = 0; i < 256 && b + 256 * side + i < len; ++i) {
                    const uint8_t v = hfe[off + b + 256 * side + i];
                    for (int k = 0; k < 8; ++k) bits.push_back(uint8_t(v >> k & 1));
                }
            const size_t n = bits.size();
            auto byteAt = [&](size_t pos) {
                unsigned v = 0;
                for (int k = 0; k < 8; ++k) v = v << 1 | bits[pos + 2 * size_t(k) + 1];
                return v;
            };
            // a byte into MFM at pos (16 bits); prev: the data bit before it; returns its last data bit
            auto put = [&](size_t pos, unsigned v, unsigned prev) {
                for (int k = 7; k >= 0; --k) {
                    const unsigned d = v >> k & 1;
                    bits[pos] = uint8_t(prev == 0 && d == 0);
                    bits[pos + 1] = uint8_t(d);
                    pos += 2;
                    prev = d;
                }
                return prev;
            };
            bool changed = false;
            unsigned w = 0;
            int c = -1, h = -1, r = -1, sz = -1;
            for (size_t i = 0; i + 16 < n;) {
                w = (w << 1 | bits[i++]) & 0xFFFF;
                if (w != 0x4489) continue;
                for (;;) {
                    if (i + 16 > n) break;
                    unsigned w2 = 0;
                    for (int k = 0; k < 16; ++k) w2 = w2 << 1 | bits[i + size_t(k)];
                    if (w2 != 0x4489) break;
                    i += 16;
                }
                w = 0;
                if (i + 16 * 8 > n) break;
                const unsigned mark = byteAt(i);
                if (mark == 0xFE) {
                    c = int(byteAt(i + 16)); h = int(byteAt(i + 32)); r = int(byteAt(i + 48)); sz = int(byteAt(i + 64));
                    i += 16 * 7;
                } else if ((mark == 0xFB || mark == 0xF8) && r >= 0 && sz >= 0 && sz <= 3) {
                    const size_t bytes = size_t(128) << sz;
                    if (i + 16 * (bytes + 3) > n) break;
                    if (bytes == 512 && c == int(t) && h >= 0 && h < int(sides) && size_t(r) < perSide) {
                        const size_t at = ((size_t(t) * sides + size_t(h)) * perSide + size_t(r)) * 512;
                        bool diff = false;
                        for (size_t j = 0; j < bytes && !diff; ++j) diff = byteAt(i + 16 * (1 + j)) != raw[at + j];
                        if (diff) {
                            uint16_t crc = 0xFFFF;
                            crc = crc16(crc16(crc16(crc16(crc, 0xA1), 0xA1), 0xA1), uint8_t(mark));
                            unsigned prev = bits[i + 15];          // the mark's last data bit
                            size_t pos = i + 16;
                            for (size_t j = 0; j < bytes; ++j, pos += 16) {
                                prev = put(pos, raw[at + j], prev);
                                crc = crc16(crc, raw[at + j]);
                            }
                            prev = put(pos, crc >> 8, prev);
                            prev = put(pos + 16, crc & 0xFF, prev);
                            pos += 32;
                            if (pos + 1 < n) bits[pos] = uint8_t(prev == 0 && bits[pos + 1] == 0);   // the next clock
                            changed = true;
                        }
                    }
                    i += 16 * (bytes + 1);
                    r = -1;
                }
            }
            if (!changed) continue;
            size_t k = 0;                        // back into the file
            for (size_t b = 0; b < len; b += 512)
                for (size_t i = 0; i < 256 && b + 256 * side + i < len; ++i) {
                    uint8_t v = 0;
                    for (int q = 0; q < 8 && k < n; ++q, ++k) v = uint8_t(v | bits[k] << q);
                    hfe[off + b + 256 * side + i] = v;
                }
        }
    }
    return true;
}

bool packImage(const std::vector<uint8_t> &file, ImageFormat f, const std::vector<uint8_t> &raw, size_t gkhOffset,
               std::vector<uint8_t> &out, std::string &err) {
    if (f == ImageFormat::Ede || f == ImageFormat::Eda) {
        size_t toff = 0, tlen = 0;
        edeTable(f, toff, tlen);
        if (file.size() < 512) { err = "EDE too short"; return false; }
        out.assign(file.begin(), file.begin() + 512);
        std::fill(out.begin() + long(toff), out.begin() + long(toff + tlen), 0);
        const size_t blocks = raw.size() / 512;
        for (size_t b = 0; b < tlen * 8; ++b) {
            if (b >= blocks) { out[toff + b / 8] = uint8_t(out[toff + b / 8] | 0x80 >> (b % 8)); continue; }
            const uint8_t *blk = raw.data() + b * 512;
            if (fillerBlock(blk)) out[toff + b / 8] = uint8_t(out[toff + b / 8] | 0x80 >> (b % 8));
            else out.insert(out.end(), blk, blk + 512);
        }
        return true;
    }
    if (f == ImageFormat::Gkh) {
        if (gkhOffset + raw.size() > file.size()) { err = "GKH: image grew"; return false; }
        out = file;
        std::memcpy(out.data() + gkhOffset, raw.data(), raw.size());
        return true;
    }
    if (f == ImageFormat::Hfe) {
        out = file;
        return patchHfe(out, raw, err);
    }
    err = "format not written";
    return false;
}

ImageEdit::~ImageEdit() {
    vol_.close();
    if (!temp_.empty()) std::remove(temp_.c_str());
}

bool ImageEdit::open(const std::string &path, std::string &err) {
    path_ = path;
    Disk d;
    if (!d.open(path, err)) return false;
    format_ = d.format();
    if (format_ == ImageFormat::Raw) {
        if (!vol_.open(path, err)) return false;
        vol_.setJournal(path + ".undo");         // the old blocks (eps_fs_tool undo)
        open_ = true;
        return true;
    }
    if (format_ == ImageFormat::Mirage) { err = "MIRAGE DISK NOT WRITABLE"; return false; }   // (a Mirage HFE too)
    if (!(format_ == ImageFormat::Ede || format_ == ImageFormat::Eda || format_ == ImageFormat::Gkh ||
          format_ == ImageFormat::Hfe)) {
        err = "IMAGE NOT WRITABLE";
        return false;
    }
    if (!readFileBytes(path, original_)) { err = "CANNOT READ"; return false; }
    std::vector<uint8_t> raw;
    if (!unpackImage(original_, format_, raw, gkhOffset_, err)) return false;
    temp_ = path + ".edit-raw";
    if (!writeFileBytes(temp_, raw)) { err = "CANNOT WRITE BESIDE THE IMAGE"; temp_.clear(); return false; }
    if (!vol_.open(temp_, err)) return false;
    open_ = true;
    return true;
}

bool ImageEdit::commit(std::string &err) {
    if (!open_) { err = "not open"; return false; }
    vol_.close();
    open_ = false;
    if (format_ == ImageFormat::Raw) return true;
    std::vector<uint8_t> raw, out;
    if (!readFileBytes(temp_, raw)) { err = "CANNOT READ"; return false; }
    if (!packImage(original_, format_, raw, gkhOffset_, out, err)) return false;
    if (!exists(path_ + ".bak") && !writeFileBytes(path_ + ".bak", original_)) { err = "CANNOT WRITE BACKUP"; return false; }
    const std::string tmp = path_ + ".new";
    if (!writeFileBytes(tmp, out)) { err = "CANNOT WRITE"; return false; }
    if (std::rename(tmp.c_str(), path_.c_str()) != 0) { err = "CANNOT REPLACE"; return false; }
    std::remove(temp_.c_str());
    temp_.clear();
    return true;
}

}  // namespace eps
