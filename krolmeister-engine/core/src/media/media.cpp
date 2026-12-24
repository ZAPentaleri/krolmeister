// Part of the Krolmeister Project (2019-2026).

#include "media.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <unordered_map>

#include "../archive/lzss.h"

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "../../third_party/stb/stb_image.h"

extern "C" int krol_vorbis_decode_memory(const unsigned char* mem, int len, int* channels, int* sample_rate,
                                         short** output);

namespace krol {

namespace {

// 5-bit channel to 8 bits, replicating the top bits into the bottom.
inline uint8_t expand5(unsigned v) { return uint8_t((v << 3) | (v >> 2)); }

// Converts rows of 16-bit (x1R5G5B5), 24-bit (BGR) or 32-bit (BGRA) pixels to RGBA.
void convertRows(const uint8_t* src, uint32_t width, uint32_t height, uint32_t pitch, uint32_t depth, bool flip,
                 Bytes& out) {
    out.resize(size_t(width) * height * 4);
    for (uint32_t y = 0; y < height; ++y) {
        const uint8_t* row = src + size_t(flip ? height - 1 - y : y) * pitch;
        uint8_t* dst = &out[size_t(y) * width * 4];
        for (uint32_t x = 0; x < width; ++x, dst += 4) {
            if (depth == 16) {
                const unsigned v = le16(row + x * 2);
                dst[0] = expand5((v >> 10) & 31);
                dst[1] = expand5((v >> 5) & 31);
                dst[2] = expand5(v & 31);
                dst[3] = 255;
            } else {
                const uint8_t* p = row + x * (depth / 8);
                dst[0] = p[2];
                dst[1] = p[1];
                dst[2] = p[0];
                dst[3] = depth == 32 ? p[3] : 255;
            }
        }
    }
}

// (A TGA file may name itself in a field after its header, of the length its first byte gives: some of game 16's
// pictures do.)
bool isTga(const Bytes& d) {
    if (d.size() < 18 || d[1] != 0 || d[2] != 2) return false;
    const uint32_t depth = d[16];
    if (depth != 16 && depth != 24 && depth != 32) return false;
    return d.size() == 18 + size_t(d[0]) + size_t(le16(&d[12])) * le16(&d[14]) * (depth / 8);
}

}  // namespace

Image decodeImage(const CifEntry& entry, const Bytes& data) {
    Image img;
    static const uint8_t kPng[8] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
    if (data.size() >= 8 && std::memcmp(data.data(), kPng, 8) == 0) {
        int w = 0, h = 0, n = 0;
        stbi_uc* px = stbi_load_from_memory(data.data(), int(data.size()), &w, &h, &n, 4);
        if (!px) throw Error("PNG image could not be decoded: " + entry.name);
        img.width = uint32_t(w);
        img.height = uint32_t(h);
        img.rgba.assign(px, px + size_t(w) * h * 4);
        stbi_image_free(px);
        return img;
    }
    if (isTga(data)) {
        img.width = le16(&data[12]);
        img.height = le16(&data[14]);
        const uint32_t depth = data[16];
        const bool topDown = (data[17] & 0x20) != 0;
        convertRows(&data[18 + size_t(data[0])], img.width, img.height, img.width * (depth / 8), depth, !topDown, img.rgba);
        return img;
    }
    const uint32_t depth = entry.depth;
    if (depth != 16 && depth != 24 && depth != 32) throw Error("image has an unsupported depth: " + entry.name);
    const uint32_t pitch = entry.pitch ? entry.pitch : entry.width * (depth / 8);
    if (pitch < entry.width * (depth / 8) || size_t(pitch) * entry.height > data.size()) {
        throw Error("image data is shorter than its description: " + entry.name);
    }
    img.width = entry.width;
    img.height = entry.height;
    convertRows(data.data(), img.width, img.height, pitch, depth, false, img.rgba);
    return img;
}

Sound decodeHis(const Bytes& file) {
    static const uint8_t kMagic[4] = {0x48, 0x49, 0x53, 0x00};  // "HIS" and a NUL
    static const char kWavFormMagic[] = "Her Interactive Sound\x1a";
    if (file.size() >= 44 && std::memcmp(file.data(), kWavFormMagic, 22) == 0) {
        // The earliest form: a WAV file with its first 22 bytes overwritten.
        // Channels, rate and sample size follow, then the data chunk. Bytes
        // after the samples are leftovers of the WAV and are ignored.
        if (std::memcmp(&file[36], "data", 4) != 0) throw Error("early HIS sound has no data where expected");
        Sound wavForm;
        wavForm.channels = le16(&file[22]);
        wavForm.sampleRate = le32(&file[24]);
        const uint32_t wavBits = le16(&file[34]);
        const size_t wavBytes = std::min<size_t>(le32(&file[40]), file.size() - 44);
        if (wavBits == 8) {
            wavForm.bits = 8;
            wavForm.samples.resize(wavBytes);
            for (size_t i = 0; i < wavBytes; ++i) wavForm.samples[i] = int16_t((int(file[44 + i]) - 128) << 8);
        } else if (wavBits == 16) {
            wavForm.samples.resize(wavBytes / 2);
            for (size_t i = 0; i < wavBytes / 2; ++i) wavForm.samples[i] = int16_t(le16(&file[44 + i * 2]));
        } else {
            throw Error("HIS file has an unsupported sample size");
        }
        return wavForm;
    }
    if (file.size() < 28 || std::memcmp(file.data(), kMagic, 4) != 0) throw Error("not a HIS sound file");
    Sound out;
    out.channels = le16(&file[10]);
    out.sampleRate = le32(&file[12]);
    const uint32_t bits = le16(&file[22]);
    const uint32_t pcmSize = le32(&file[24]);
    // (Version 1, every sound of games 3 to 5: the header ends at 28, with no codec word; the samples follow, as many
    // bytes as the size at 24 says: every one of the games' 3964 sounds is this size.)
    const bool version1 = le16(&file[4]) == 1;
    if (!version1 && file.size() < 30) throw Error("not a HIS sound file");
    const uint32_t codec = version1 ? 1 : le16(&file[28]);
    if (codec == 2) {
        // The Ogg stream starts at 30 in earlier builds and 32 in later ones.
        size_t start = 30;
        while (start + 4 <= file.size() && start < 64 && std::memcmp(&file[start], "OggS", 4) != 0) ++start;
        if (start + 4 > file.size() || start >= 64) throw Error("HIS file is marked Ogg but has no Ogg stream");
        int channels = 0, rate = 0;
        short* pcm = nullptr;
        const int frames = krol_vorbis_decode_memory(&file[start], int(file.size() - start), &channels, &rate, &pcm);
        if (frames < 0 || !pcm) throw Error("Ogg Vorbis sound could not be decoded");
        out.channels = uint32_t(channels);
        out.sampleRate = uint32_t(rate);
        out.samples.assign(pcm, pcm + size_t(frames) * channels);
        std::free(pcm);
        return out;
    }
    if (codec != 1) throw Error("HIS file uses an unknown codec");
    // Raw PCM starts at 30, or at 32 in later builds; the data size tells which.
    size_t start = version1 ? 28 : 30;
    if (!version1 && file.size() - 30 != pcmSize && file.size() >= 32 && file.size() - 32 == pcmSize) start = 32;
    // (Either version: no more than the size at 24 says, where the file holds that much. A later file may carry an
    // editor's note after its samples, which the games never sound: a playing sound is stopped once its length,
    // worked out from that size, has gone. A file shorter than its size plays what it holds.)
    const size_t bytes = std::min<size_t>(pcmSize, file.size() - start);
    if (bits == 8) {
        out.bits = 8;
        out.samples.resize(bytes);
        for (size_t i = 0; i < bytes; ++i) out.samples[i] = int16_t((int(file[start + i]) - 128) << 8);
    } else if (bits == 16) {
        out.samples.resize(bytes / 2);
        for (size_t i = 0; i < bytes / 2; ++i) out.samples[i] = int16_t(le16(&file[start + i * 2]));
    } else {
        throw Error("HIS file has an unsupported sample size");
    }
    return out;
}

Image decodePngFile(const Bytes& file) {
    static const uint8_t kPng[8] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
    if (file.size() < 8 || std::memcmp(file.data(), kPng, 8) != 0) throw Error("not a PNG file");
    int w = 0, h = 0, n = 0;
    stbi_uc* px = stbi_load_from_memory(file.data(), int(file.size()), &w, &h, &n, 4);
    if (!px) throw Error("PNG image could not be decoded");
    Image img;
    img.width = uint32_t(w);
    img.height = uint32_t(h);
    img.rgba.assign(px, px + size_t(w) * h * 4);
    stbi_image_free(px);
    return img;
}

Sound decodeSoundFile(const Bytes& file) {
    Sound out;
    if (file.size() >= 4 && std::memcmp(file.data(), "OggS", 4) == 0) {
        int channels = 0, rate = 0;
        short* pcm = nullptr;
        const int frames = krol_vorbis_decode_memory(file.data(), int(file.size()), &channels, &rate, &pcm);
        if (frames < 0 || !pcm) throw Error("Ogg Vorbis sound could not be decoded");
        out.channels = uint32_t(channels);
        out.sampleRate = uint32_t(rate);
        out.samples.assign(pcm, pcm + size_t(frames) * channels);
        std::free(pcm);
        return out;
    }
    if (file.size() < 12 || std::memcmp(file.data(), "RIFF", 4) != 0 || std::memcmp(&file[8], "WAVE", 4) != 0) {
        throw Error("not an Ogg Vorbis or WAVE sound file");
    }
    // (The chunks after the form's head, each a code, a length and its bytes, padded to an even length.)
    uint32_t bits = 0;
    bool format = false;
    size_t at = 12;
    while (at + 8 <= file.size()) {
        const uint32_t length = le32(&file[at + 4]);
        const size_t body = at + 8;
        const size_t end = std::min(file.size(), body + size_t(length));
        if (std::memcmp(&file[at], "fmt ", 4) == 0 && end - body >= 16) {
            if (le16(&file[body]) != 1) throw Error("WAVE sound is not plain PCM");
            out.channels = le16(&file[body + 2]);
            out.sampleRate = le32(&file[body + 4]);
            bits = le16(&file[body + 14]);
            format = true;
        } else if (std::memcmp(&file[at], "data", 4) == 0 && format) {
            const size_t bytes = end - body;
            if (bits == 8) {
                out.bits = 8;
                out.samples.resize(bytes);
                for (size_t i = 0; i < bytes; ++i) out.samples[i] = int16_t((int(file[body + i]) - 128) << 8);
            } else if (bits == 16) {
                out.samples.resize(bytes / 2);
                for (size_t i = 0; i < bytes / 2; ++i) out.samples[i] = int16_t(le16(&file[body + i * 2]));
            } else {
                throw Error("WAVE sound has an unsupported sample size");
            }
            if (out.channels == 0 || out.channels > 2 || out.sampleRate == 0) throw Error("WAVE sound has an unsupported form");
            return out;
        }
        at = body + size_t(length) + (length & 1u);
    }
    throw Error("WAVE sound has no samples");
}

Sound decodeDwd(const Bytes& file) {
    // As the title's sound library takes a buffer: the text at the start up to its end mark, version at most 1.1,
    // no packing (the byte at 31 is 0), rate at 32, channels (1 or 2) at 34, bits a sample (8 or 16) at 35, for 8 bits
    // a peak of at most 128 at 36, the data's length in bytes at 38 and its place at 46. Samples are signed.
    static const char kMagic[] = "DiamondWare Digitized\n";
    if (file.size() < 50 || std::memcmp(file.data(), kMagic, sizeof(kMagic)) != 0) throw Error("not a DWD sound file");
    const int major = int8_t(file[24]), minor = int8_t(file[25]);
    if (major > 1 || (major == 1 && minor > 1)) throw Error("DWD sound has an unsupported version");
    if (file[31] != 0) throw Error("DWD sound is packed");
    const unsigned channels = file[34], bits = file[35];
    if ((channels != 1 && channels != 2) || (bits != 8 && bits != 16) || (bits == 8 && le16(&file[36]) > 0x80)) {
        throw Error("DWD sound has an unsupported form");
    }
    const size_t start = le32(&file[46]);
    if (start > file.size()) throw Error("DWD sound data lies past the file's end");
    const size_t bytes = std::min<size_t>(le32(&file[38]), file.size() - start);
    const size_t frameBytes = channels * (bits / 8);
    const size_t count = bytes / frameBytes * channels;
    Sound out;
    out.sampleRate = le16(&file[32]);
    out.channels = channels;
    out.samples.resize(count);
    out.bits = bits;
    for (size_t i = 0; i < count; ++i) {
        out.samples[i] = bits == 8 ? int16_t(int(int8_t(file[start + i])) * 256) : int16_t(le16(&file[start + i * 2]));
    }
    return out;
}

namespace {

// The two headers of a BMP file, as far as the pictures need them.
struct BmpHead {
    uint32_t pixelsAt = 0;
    uint32_t infoSize = 0;
    int32_t width = 0;
    int32_t height = 0;  // below 0: rows top to bottom
    uint32_t bits = 0;
    uint32_t packing = 0;
    uint32_t colorsUsed = 0;
};

BmpHead readBmpHead(const Bytes& bmp) {
    if (bmp.size() < 54 || bmp[0] != 'B' || bmp[1] != 'M') throw Error("not a BMP picture");
    BmpHead h;
    h.pixelsAt = le32(&bmp[10]);
    h.infoSize = le32(&bmp[14]);
    h.width = int32_t(le32(&bmp[18]));
    h.height = int32_t(le32(&bmp[22]));
    h.bits = le16(&bmp[28]);
    h.packing = le32(&bmp[30]);
    h.colorsUsed = le32(&bmp[46]);
    if (h.infoSize < 40 || h.width <= 0 || h.height == 0 || h.packing != 0 || (h.bits != 8 && h.bits != 24)) {
        throw Error("BMP picture has an unsupported form");
    }
    const uint64_t rows = uint64_t(h.height < 0 ? -int64_t(h.height) : h.height);
    const uint64_t stride = (uint64_t(h.width) * h.bits / 8 + 3) & ~uint64_t(3);
    if (h.pixelsAt > bmp.size() || stride * rows > bmp.size() - h.pixelsAt) throw Error("BMP picture is shorter than its header says");
    return h;
}

// Walks a BMP's pixels top to bottom, giving each pixel's own color (and, for 8 bits, its index).
template <typename Fn>
void eachBmpPixel(const Bytes& bmp, const BmpHead& h, Fn fn) {
    const uint32_t width = uint32_t(h.width);
    const uint32_t rows = uint32_t(h.height < 0 ? -int64_t(h.height) : h.height);
    const size_t stride = (size_t(width) * h.bits / 8 + 3) & ~size_t(3);
    const size_t table = 14 + size_t(h.infoSize);
    const uint32_t tableCount = h.colorsUsed ? std::min<uint32_t>(h.colorsUsed, 256) : 256;
    for (uint32_t y = 0; y < rows; ++y) {
        const uint8_t* row = &bmp[h.pixelsAt + size_t(h.height < 0 ? y : rows - 1 - y) * stride];
        for (uint32_t x = 0; x < width; ++x) {
            uint8_t r = 0, g = 0, b = 0;
            if (h.bits == 8) {
                const size_t at = table + size_t(row[x]) * 4;
                if (row[x] < tableCount && at + 3 <= bmp.size()) {
                    b = bmp[at];
                    g = bmp[at + 1];
                    r = bmp[at + 2];
                }
            } else {
                b = row[x * 3];
                g = row[x * 3 + 1];
                r = row[x * 3 + 2];
            }
            fn(x, y, r, g, b);
        }
    }
}

// The entry of a palette nearest a color (by the sum of the squared differences; the lowest entry of equals).
uint8_t nearestEntry(const Palette& palette, uint8_t r, uint8_t g, uint8_t b) {
    unsigned best = 0;
    long bestDistance = -1;
    for (unsigned i = 0; i < 256; ++i) {
        const long dr = long(palette.rgb[i][0]) - r, dg = long(palette.rgb[i][1]) - g, db = long(palette.rgb[i][2]) - b;
        const long distance = dr * dr + dg * dg + db * db;
        if (bestDistance < 0 || distance < bestDistance) {
            best = i;
            bestDistance = distance;
            if (distance == 0) break;
        }
    }
    return uint8_t(best);
}

}  // namespace

bool readBmpPalette(const Bytes& bmp, Palette& out) {
    if (bmp.size() < 14) return false;
    // The loader's starting colors: 3 bits of red, 3 of green, 2 of blue.
    for (unsigned i = 0; i < 256; ++i) {
        out.rgb[i][0] = uint8_t(((i >> 5) & 7) * 255 / 7);
        out.rgb[i][1] = uint8_t(((i >> 2) & 7) * 255 / 7);
        out.rgb[i][2] = uint8_t((i & 3) * 85);
    }
    // It reads the 40-byte header and then 1024 bytes, as far as the file goes, straight over those colors.
    for (size_t at = 54; at < 54 + 1024 && at < bmp.size(); ++at) {
        const size_t k = at - 54;
        if (k % 4 < 3) out.rgb[k / 4][k % 4] = bmp[at];
    }
    unsigned count = 0;
    if (bmp.size() >= 54 && le32(&bmp[14]) == 40) {
        const unsigned bits = le16(&bmp[28]);
        const uint32_t used = le32(&bmp[46]);
        if (bits <= 8) count = used ? (used > 256 ? 256 : unsigned(used)) : (1u << bits);
    }
    for (unsigned i = 0; i < count; ++i) std::swap(out.rgb[i][0], out.rgb[i][2]);
    return true;
}

void setPaletteEntries(Palette& inForce, const Palette& from, unsigned first, unsigned count) {
    for (unsigned i = first; i < first + count && i < 256; ++i) {
        inForce.rgb[i][0] = from.rgb[i][0];
        inForce.rgb[i][1] = from.rgb[i][1];
        inForce.rgb[i][2] = from.rgb[i][2];
    }
}

IndexedImage decodeBmp(const Bytes& bmp, const Palette& inForce) {
    const BmpHead h = readBmpHead(bmp);
    IndexedImage out;
    out.width = uint32_t(h.width);
    out.height = uint32_t(h.height < 0 ? -int64_t(h.height) : h.height);
    out.pixels.resize(size_t(out.width) * out.height);
    std::unordered_map<uint32_t, uint8_t> matched;
    eachBmpPixel(bmp, h, [&](uint32_t x, uint32_t y, uint8_t r, uint8_t g, uint8_t b) {
        const uint32_t key = (uint32_t(r) << 16) | (uint32_t(g) << 8) | b;
        auto it = matched.find(key);
        if (it == matched.end()) it = matched.emplace(key, nearestEntry(inForce, r, g, b)).first;
        out.pixels[size_t(y) * out.width + x] = it->second;
    });
    return out;
}

Image decodeBmpOwnColors(const Bytes& bmp) {
    const BmpHead h = readBmpHead(bmp);
    Image out;
    out.width = uint32_t(h.width);
    out.height = uint32_t(h.height < 0 ? -int64_t(h.height) : h.height);
    out.rgba.resize(size_t(out.width) * out.height * 4);
    eachBmpPixel(bmp, h, [&](uint32_t x, uint32_t y, uint8_t r, uint8_t g, uint8_t b) {
        uint8_t* p = &out.rgba[(size_t(y) * out.width + x) * 4];
        p[0] = r;
        p[1] = g;
        p[2] = b;
        p[3] = 255;
    });
    return out;
}

Image drawIndexed(const IndexedImage& picture, const Palette& palette) {
    Image out;
    out.width = picture.width;
    out.height = picture.height;
    out.rgba.resize(picture.pixels.size() * 4);
    for (size_t i = 0; i < picture.pixels.size(); ++i) {
        const uint8_t* c = palette.rgb[picture.pixels[i]];
        out.rgba[i * 4] = c[0];
        out.rgba[i * 4 + 1] = c[1];
        out.rgba[i * 4 + 2] = c[2];
        out.rgba[i * 4 + 3] = 255;
    }
    return out;
}

std::unique_ptr<Video> openVideo(ReaderPtr file, Bink2Library bink2) {
    uint8_t magic[4] = {0, 0, 0, 0};
    if (file->size() >= 4) file->readAt(0, magic, 4);
    if (std::memcmp(magic, "AVF ", 4) == 0 || std::memcmp(magic, "ALG", 4) == 0) {
        return std::make_unique<AvfVideo>(std::move(file));
    }
    if (std::memcmp(magic, "BIK", 3) == 0) return openBink1Video(std::move(file));
    if (std::memcmp(magic, "KB2", 3) == 0) return openBink2Video(std::move(file), bink2);
    if (std::memcmp(magic, "RIFF", 4) == 0) return openAviVideo(std::move(file));
    throw Error("This is not a video format the engine knows.");
}

AvfVideo::AvfVideo(ReaderPtr file) : file_(std::move(file)) {
    uint8_t head[33];
    if (file_->size() >= 4) {
        file_->readAt(0, head, 4);
        if (std::memcmp(head, "ALG", 4) == 0) {
            openAvf1();
            return;
        }
    }
    if (file_->size() < sizeof(head)) throw Error("video file is too small");
    file_->readAt(0, head, sizeof(head));
    if (std::memcmp(head, "AVF ", 4) != 0 || le16(head + 16) != 2) throw Error("not a supported AVF video");
    const uint32_t count = le16(head + 21);
    width_ = le16(head + 23);
    height_ = le16(head + 25);
    depth_ = head[27];
    frameTimeMs_ = le32(head + 28);
    compressed_ = head[32] == 2;
    if (depth_ != 16) throw Error("AVF video has an unsupported pixel depth");
    const Bytes table = file_->read(33, size_t(count) * 19);
    frames_.resize(count);
    for (uint32_t n = 0; n < count; ++n) {
        const uint8_t* row = &table[size_t(n) * 19];
        frames_[n].offset = le32(row + 2);
        frames_[n].storedSize = le32(row + 6);
        frames_[n].size = le32(row + 10);
        frames_[n].type = row[14];
    }
    pixels_.assign(size_t(width_) * height_ * 2, 0);
}

// AVF 1.0, as the earliest form's chunk reader opens it: a 27-byte head (the tag, version 1.0 at 10 and 12, the
// frame count at 14, width and height at 16 and 18, the frame time at 21, the packing at 25, at 26 a 1 when the rows
// are stored bottom to top, as the drawing reads them), then 25 bytes a frame (its place at 17, its stored length at
// 21). Every frame is a whole picture of one byte a pixel.
void AvfVideo::openAvf1() {
    uint8_t head[27];
    if (file_->size() < sizeof(head)) throw Error("video file is too small");
    file_->readAt(0, head, sizeof(head));
    if (le16(head + 10) != 1 || le16(head + 12) != 0) throw Error("not a supported AVF video");
    avf1_ = true;
    const uint32_t count = uint16_t(le16(head + 14));
    width_ = uint16_t(le16(head + 16));
    height_ = uint16_t(le16(head + 18));
    depth_ = 8;
    frameTimeMs_ = le32(head + 21);
    avf1Packing_ = head[25];
    avf1BottomUp_ = head[26] == 1;
    if (avf1Packing_ < 1 || avf1Packing_ > 4) throw Error("AVF video has an unknown packing");
    if (file_->size() < 27 + size_t(count) * 25) throw Error("video file is too small");
    const Bytes table = file_->read(27, size_t(count) * 25);
    frames_.resize(count);
    for (uint32_t n = 0; n < count; ++n) {
        const uint8_t* row = &table[size_t(n) * 25];
        frames_[n].offset = le32(row + 17);
        frames_[n].storedSize = le32(row + 21);
    }
    pixels_.assign(size_t(width_) * height_, 0);
    // (Until the engine sets the palette in force, frames are drawn in gray, for the tools.)
    for (unsigned i = 0; i < 256; ++i) palette_.rgb[i][0] = palette_.rgb[i][1] = palette_.rgb[i][2] = uint8_t(i);
}

void AvfVideo::decodeInto(uint32_t n) {
    const Frame& f = frames_[n];
    if (avf1_) {
        // Packing 1 copies a whole picture as stored, 2 unpacks the stored bytes (LZSS, until they run out) over
        // the picture; 3 and 4 decode nothing, leaving the last picture.
        if (avf1Packing_ == 1) {
            const size_t have = f.offset < file_->size() ? size_t(file_->size() - f.offset) : 0;
            const Bytes stored = file_->read(f.offset, std::min(pixels_.size(), have));
            std::memcpy(pixels_.data(), stored.data(), stored.size());
        } else if (avf1Packing_ == 2) {
            const Bytes stored = file_->read(f.offset, f.storedSize);
            const Bytes data = lzssDecode(stored.data(), stored.size(), 0);
            std::memcpy(pixels_.data(), data.data(), std::min(data.size(), pixels_.size()));
        }
        return;
    }
    if (f.storedSize == 0) return;  // an empty frame repeats the previous picture
    Bytes stored = file_->read(f.offset, f.storedSize);
    // (Game 3's unpacker runs until the stored bytes run out, with no check of the size the
    // frame table gives; a frame that unpacks short leaves the rest of the picture as it was (game 3's "SLN
    // RollPanOpn", two bytes short, its last pixel).)
    Bytes data = compressed_ ? lzssDecode(stored.data(), stored.size(), 0) : std::move(stored);
    if (f.size != 0 && data.size() > f.size) data.resize(f.size);
    if (f.type == 0) {
        std::memcpy(pixels_.data(), data.data(), data.size() < pixels_.size() ? data.size() : pixels_.size());
        // (Games 3 to 5 unpack a scene's frame into a buffer taken fresh from the heap, so the bytes a short frame
        // leaves are leftover memory: by DD-031 drawn in the set pixel, game/leftover.h's
        // kColor555, magenta; see setShortFramePixel.)
        if (shortFramePixel_ >= 0) {
            for (size_t i = data.size(); i < pixels_.size(); ++i) {
                pixels_[i] = uint8_t(i % 2 == 0 ? shortFramePixel_ & 0xFF : shortFramePixel_ >> 8);
            }
        }
        return;
    }
    // A patch frame is a list of commands that overwrite runs of pixels.
    // Offsets and lengths count 16-bit pixels.
    size_t p = 0;
    const size_t end = data.size();
    const size_t limit = pixels_.size();
    while (p < end) {
        const uint8_t cmd = data[p++];
        if (cmd == 0x20) {  // copy a block of pixels
            if (p + 8 > end) break;
            const uint64_t at = uint64_t(le32(&data[p])) * 2, len = uint64_t(le32(&data[p + 4])) * 2;
            p += 8;
            if (at > limit || len > limit - at || len > end - p) break;
            std::memcpy(&pixels_[size_t(at)], &data[p], size_t(len));
            p += len;
        } else if (cmd == 0x40) {  // fill a run with one pixel value
            if (p + 10 > end) break;
            const uint8_t lo = data[p], hi = data[p + 1];
            const uint64_t at = uint64_t(le32(&data[p + 2])) * 2, len = uint64_t(le32(&data[p + 6])) * 2;
            p += 10;
            if (at > limit || len > limit - at) break;
            for (size_t i = 0; i < size_t(len); i += 2) {
                pixels_[size_t(at) + i] = lo;
                pixels_[size_t(at) + i + 1] = hi;
            }
        } else if (cmd == 0x80) {  // stamp one short block at several places
            if (p + 5 > end) break;
            const size_t len = size_t(data[p]) * 2;
            const uint32_t places = le32(&data[p + 1]);
            p += 5;
            if (p + len > end) break;
            const uint8_t* block = &data[p];
            p += len;
            for (uint32_t i = 0; i < places && p + 4 <= end; ++i, p += 4) {
                const uint64_t at = uint64_t(le32(&data[p])) * 2;
                if (at <= limit && len <= limit - at) std::memcpy(&pixels_[size_t(at)], block, len);
            }
        }
    }
}

IndexedImage AvfVideo::indexedFrame(uint32_t n) {
    if (!avf1_) throw Error("this video is not stored as palette indices");
    if (n >= frames_.size()) throw Error("video frame number is out of range");
    if (int64_t(n) != current_) {
        decodeInto(n);
        current_ = n;
    }
    IndexedImage out;
    out.width = width_;
    out.height = height_;
    if (!avf1BottomUp_) {
        out.pixels = pixels_;
        return out;
    }
    out.pixels.resize(pixels_.size());
    for (uint32_t y = 0; y < height_; ++y) {
        std::memcpy(&out.pixels[size_t(y) * width_], &pixels_[size_t(height_ - 1 - y) * width_], width_);
    }
    return out;
}

Image AvfVideo::frame(uint32_t n) {
    if (avf1_) {
        const IndexedImage indices = indexedFrame(n);
        Image out = drawIndexed(indices, palette_);
        if (keyIndex_ >= 0) {
            for (size_t i = 0; i < indices.pixels.size(); ++i) {
                if (indices.pixels[i] == keyIndex_) std::memset(&out.rgba[i * 4], 0, 4);
            }
        }
        return out;
    }
    if (n >= frames_.size()) throw Error("video frame number is out of range");
    if (int64_t(n) != current_) {
        // Start from the nearest full picture at or before n, unless we can continue from where we are.
        uint32_t start = n;
        while (start > 0 && frames_[start].type != 0) --start;
        if (current_ >= int64_t(start) && current_ < int64_t(n)) start = uint32_t(current_ + 1);
        for (uint32_t i = start; i <= n; ++i) decodeInto(i);
        current_ = n;
    }
    Image img;
    img.width = width_;
    img.height = height_;
    convertRows(pixels_.data(), width_, height_, width_ * 2, 16, false, img.rgba);
    return img;
}

// ── AVI ──────────────────────────────────────────────────────────────────

namespace {

std::string fourCC(const uint8_t* p) { return std::string(reinterpret_cast<const char*>(p), 4); }

// A chunk code's stream: the two digits it starts with ("00dc", "01wb"), or -1.
int streamOfCode(const uint8_t* code) {
    if (code[0] < '0' || code[0] > '9' || code[1] < '0' || code[1] > '9') return -1;
    return (code[0] - '0') * 10 + (code[1] - '0');
}

}  // namespace

AviFile::AviFile(ReaderPtr file) : file_(std::move(file)) {
    uint8_t head[12];
    if (file_->size() < 12) throw Error("not an AVI file");
    file_->readAt(0, head, 12);
    if (std::memcmp(head, "RIFF", 4) != 0 || std::memcmp(head + 8, "AVI ", 4) != 0) throw Error("not an AVI file");
    const uint64_t end = std::min<uint64_t>(file_->size(), 8 + uint64_t(le32(head + 4)));
    uint64_t index = 0;
    uint32_t indexSize = 0;
    for (uint64_t at = 12; at + 8 <= end;) {
        uint8_t chunk[12] = {};
        file_->readAt(at, chunk, at + 12 <= end ? 12 : 8);
        const uint32_t size = le32(chunk + 4);
        if (std::memcmp(chunk, "LIST", 4) == 0 && std::memcmp(chunk + 8, "hdrl", 4) == 0) {
            readHeaders(at + 12, std::min(end, at + 8 + size));
        } else if (std::memcmp(chunk, "LIST", 4) == 0 && std::memcmp(chunk + 8, "movi", 4) == 0) {
            movi_ = at + 8;
            moviEnd_ = std::min(end, at + 8 + size);
        } else if (std::memcmp(chunk, "idx1", 4) == 0) {
            index = at + 8;
            indexSize = uint32_t(std::min<uint64_t>(size, end - index));
        }
        at += 8 + ((uint64_t(size) + 1) & ~uint64_t(1));
    }
    if (streams_.empty() || movi_ == 0) throw Error("AVI file has no streams or no data list");
    if (index == 0 || !readIndex(index, indexSize)) {
        for (Stream& s : streams_) s.chunks.clear();
        walkMovi(movi_ + 4, moviEnd_);
    }
}

void AviFile::readHeaders(uint64_t at, uint64_t end) {
    while (at + 8 <= end) {
        uint8_t chunk[12] = {};
        file_->readAt(at, chunk, at + 12 <= end ? 12 : 8);
        const uint32_t size = le32(chunk + 4);
        const uint64_t data = at + 8;
        const size_t whole = size_t(std::min<uint64_t>(size, end - data));
        if (std::memcmp(chunk, "avih", 4) == 0 && whole >= 40) {
            const Bytes h = file_->read(data, whole);
            microsecondsPerFrame_ = le32(&h[0]);
            width_ = le32(&h[32]);
            height_ = le32(&h[36]);
        } else if (std::memcmp(chunk, "LIST", 4) == 0 && std::memcmp(chunk + 8, "strl", 4) == 0) {
            streams_.emplace_back();
            readHeaders(at + 12, std::min(end, data + size));
        } else if (std::memcmp(chunk, "strh", 4) == 0 && whole >= 48 && !streams_.empty()) {
            const Bytes h = file_->read(data, whole);
            Stream& s = streams_.back();
            s.type = fourCC(&h[0]);
            s.handler = fourCC(&h[4]);
            s.flags = le32(&h[8]);
            s.initialFrames = le32(&h[16]);
            s.scale = le32(&h[20]);
            s.rate = le32(&h[24]);
            s.start = le32(&h[28]);
            s.length = le32(&h[32]);
            s.sampleSize = le32(&h[44]);
        } else if (std::memcmp(chunk, "strf", 4) == 0 && !streams_.empty()) {
            streams_.back().format = file_->read(data, whole);
        }
        at = data + ((uint64_t(size) + 1) & ~uint64_t(1));
    }
}

bool AviFile::readIndex(uint64_t at, uint32_t size) {
    const Bytes index = file_->read(at, size / 16 * 16);
    // (The index's places count from the "movi" list's code in most files, from the file's start in some: the base
    // is the one at which the first entry's place holds a chunk of that entry's code.)
    uint64_t base = 0;
    bool based = false;
    for (size_t e = 0; e + 16 <= index.size() && !based; e += 16) {
        if (streamOfCode(&index[e]) < 0) continue;
        for (const uint64_t candidate : {movi_, uint64_t(0)}) {
            const uint64_t place = candidate + le32(&index[e + 8]);
            if (place + 8 > file_->size()) continue;
            uint8_t code[4];
            file_->readAt(place, code, 4);
            if (std::memcmp(code, &index[e], 4) == 0) {
                base = candidate;
                based = true;
                break;
            }
        }
        if (!based) return false;
    }
    if (!based) return false;
    for (size_t e = 0; e + 16 <= index.size(); e += 16) {
        const int stream = streamOfCode(&index[e]);
        if (stream < 0 || size_t(stream) >= streams_.size()) continue;  // (a "rec " list's entry, or no stream's)
        Chunk c;
        c.offset = base + le32(&index[e + 8]) + 8;
        c.size = le32(&index[e + 12]);
        c.key = (le32(&index[e + 4]) & 0x10) != 0;
        if (c.offset + c.size > file_->size()) return false;
        streams_[size_t(stream)].chunks.push_back(c);
    }
    return true;
}

void AviFile::walkMovi(uint64_t at, uint64_t end) {
    while (at + 8 <= end) {
        uint8_t chunk[12] = {};
        file_->readAt(at, chunk, at + 12 <= end ? 12 : 8);
        const uint32_t size = le32(chunk + 4);
        if (std::memcmp(chunk, "LIST", 4) == 0) {
            if (std::memcmp(chunk + 8, "rec ", 4) == 0) walkMovi(at + 12, std::min(end, at + 8 + size));
        } else {
            const int stream = streamOfCode(chunk);
            if (stream >= 0 && size_t(stream) < streams_.size()) {
                Stream& s = streams_[size_t(stream)];
                Chunk c;
                c.offset = at + 8;
                c.size = uint32_t(std::min<uint64_t>(size, end - c.offset));
                c.key = s.chunks.empty();  // (with no index, only the first is known to stand alone)
                s.chunks.push_back(c);
            }
        }
        at += 8 + ((uint64_t(size) + 1) & ~uint64_t(1));
    }
}

int AviFile::firstStream(const std::string& type) const {
    for (size_t i = 0; i < streams_.size(); ++i) {
        if (streams_[i].type == type) return int(i);
    }
    return -1;
}

Bytes AviFile::read(const Chunk& chunk) const { return chunk.size ? file_->read(chunk.offset, chunk.size) : Bytes{}; }

namespace {

// ── MS Video 1 at 16 bits ──
// The earliest form's opening clip is coded in MS Video 1 at 16 bits a pixel ("MSVC" / "CRAM"), which the original's
// launcher leaves to the system's codec library. Krolmeister's own decoder (no code taken) works as that library
// (the system's msvidc32.dll, its 16-bit to 16-bit decompressor) does:
//  - The picture is kept as the library writes it into a 16-bit bitmap: rows bottom to top, 5-5-5 bits a pixel. Its
//    4-by-4 blocks are taken a row of blocks at a time from the bottom, each row left to right; a block's first row
//    is its bottom one.
//  - The frame is read a word at a time; a word asked for with fewer than 2 bytes left is 0.
//  - A block left to skip (a count kept through the frame, 0 at its start) is not touched, the count one less.
//  - Else a word: with its top bit set, 0x8400 to 0x87FF skips this block and (its low 10 bits) less one more; any
//    other such word fills the block with its low 15 bits. With its top bit clear it is the block's 16 marks, 4 a
//    row (bit 0 the row's left pixel), the first row's in the low bits: if more than one byte is left and the next
//    word has its top bit set, eight colors follow, two pairs for the lower two rows (left half, right half) and two
//    for the upper two; else two colors. A mark set takes a pair's first color, clear its second.
// Returns whether the frame was decoded.
bool decodeMsVideo1(const Bytes& frame, uint32_t width, uint32_t height, Bytes& picture) {
    if (picture.size() < size_t(width) * height * 2) return false;
    size_t at = 0, left = frame.size();
    const auto word = [&]() -> uint16_t {
        if (left <= 1) return 0;
        const uint16_t w = le16(&frame[at]);
        at += 2;
        left -= 2;
        return w;
    };
    const auto put = [&](uint32_t x, uint32_t y, uint16_t color) {
        uint8_t* p = &picture[(size_t(y) * width + x) * 2];
        p[0] = uint8_t(color);
        p[1] = uint8_t(color >> 8);
    };
    int32_t skip = 0;
    for (uint32_t by = 0; by < height / 4; ++by) {
        for (uint32_t bx = 0; bx < width / 4; ++bx) {
            if (skip > 0) {
                --skip;
                continue;
            }
            const uint16_t w = word();
            const uint32_t x0 = bx * 4, y0 = by * 4;
            if (w & 0x8000) {
                if ((w & 0xFC00) == 0x8400) {
                    skip = int32_t(w & 0x3FF) - 1;  // (a count of 0 skips this block alone)
                    continue;
                }
                for (uint32_t r = 0; r < 4; ++r) {
                    for (uint32_t c = 0; c < 4; ++c) put(x0 + c, y0 + r, uint16_t(w & 0x7FFF));
                }
                continue;
            }
            uint16_t colors[8];
            const bool eight = left > 1 && (le16(&frame[at]) & 0x8000) != 0;
            for (int k = 0; k < (eight ? 8 : 2); ++k) colors[k] = word();
            for (uint32_t r = 0; r < 4; ++r) {
                for (uint32_t c = 0; c < 4; ++c) {
                    const uint16_t* pair = eight ? &colors[((r / 2) * 2 + c / 2) * 2] : colors;
                    put(x0 + c, y0 + r, (w >> (r * 4 + c)) & 1 ? pair[0] : pair[1]);
                }
            }
        }
    }
    return true;
}

class AviVideo final : public Video {
public:
    explicit AviVideo(ReaderPtr file) : avi_(std::move(file)) {
        const int stream = avi_.firstStream("vids");
        if (stream < 0) throw Error("This video has no pictures.");
        stream_ = size_t(stream);
        const AviFile::Stream& s = avi_.streams()[stream_];
        const Bytes& f = s.format;
        // (The stream's format: a bitmap header, its width at 4, height at 8 (below 0 for rows top to bottom) and
        // coding at 16.)
        int32_t height = int32_t(avi_.height());
        width_ = avi_.width();
        std::string coding = lowerAscii(s.handler);
        if (f.size() >= 20) {
            width_ = le32(&f[4]);
            height = int32_t(le32(&f[8]));
            if (coding.empty() || coding[0] == '\0') coding = lowerAscii(fourCC(&f[16]));
        }
        height_ = uint32_t(height < 0 ? -height : height);
        const std::string compression = f.size() >= 20 ? lowerAscii(fourCC(&f[16])) : std::string();
        if (coding != "msvc" && coding != "cram" && compression != "msvc" && compression != "cram") {
            throw Error("This video's coding is not one the engine knows.");
        }
        if (width_ == 0 || height_ == 0 || width_ > 4096 || height_ > 4096) throw Error("AVI video has no picture size");
        // (The stream's own frame time, its scale over its rate in seconds; else the main header's.)
        frameTimeMs_ = s.rate ? uint32_t((uint64_t(s.scale) * 1000 + s.rate / 2) / s.rate)
                              : (avi_.microsecondsPerFrame() + 500) / 1000;
        picture_.assign(size_t(width_) * height_ * 2, 0);
    }

    uint32_t width() const override { return width_; }
    uint32_t height() const override { return height_; }
    uint32_t frameCount() const override { return uint32_t(avi_.streams()[stream_].chunks.size()); }
    uint32_t frameTimeMs() const override { return frameTimeMs_; }

    Image frame(uint32_t n) override {
        const std::vector<AviFile::Chunk>& chunks = avi_.streams()[stream_].chunks;
        if (n >= chunks.size()) throw Error("video frame number is out of range");
        if (int64_t(n) != current_) {
            // From the last key frame at or before n, unless the picture held is on the way.
            uint32_t from = n;
            while (from > 0 && !chunks[from].key) --from;
            if (current_ >= int64_t(from) && current_ < int64_t(n)) {
                from = uint32_t(current_ + 1);
            } else {
                std::fill(picture_.begin(), picture_.end(), uint8_t(0));
            }
            for (uint32_t i = from; i <= n; ++i) {
                // (A chunk of no data is a frame with nothing new: the picture before it again.)
                if (chunks[i].size != 0) decodeMsVideo1(avi_.read(chunks[i]), width_, height_, picture_);
            }
            current_ = n;
        }
        Image img;
        img.width = width_;
        img.height = height_;
        convertRows(picture_.data(), width_, height_, width_ * 2, 16, true, img.rgba);  // (kept bottom to top)
        return img;
    }

private:
    AviFile avi_;
    size_t stream_ = 0;
    uint32_t width_ = 0, height_ = 0, frameTimeMs_ = 0;
    Bytes picture_;
    int64_t current_ = -1;
};

}  // namespace

std::unique_ptr<Video> openAviVideo(ReaderPtr file) { return std::make_unique<AviVideo>(std::move(file)); }

Sound decodeAviAudio(ReaderPtr file) {
    Sound out;
    const AviFile avi(std::move(file));
    const int stream = avi.firstStream("auds");
    if (stream < 0) return out;
    const AviFile::Stream& s = avi.streams()[size_t(stream)];
    // (The stream's format: a wave format, its tag at 0 (1: plain PCM), channels at 2, rate at 4, bits at 14.)
    const Bytes& f = s.format;
    if (f.size() < 16 || le16(&f[0]) != 1) return out;
    const unsigned channels = le16(&f[2]), bits = le16(&f[14]);
    if ((channels != 1 && channels != 2) || (bits != 8 && bits != 16)) return out;
    out.sampleRate = le32(&f[4]);
    out.channels = channels;
    for (const AviFile::Chunk& c : s.chunks) {
        const Bytes data = avi.read(c);
        if (bits == 8) {
            for (const uint8_t b : data) out.samples.push_back(int16_t((int(b) - 128) * 256));
        } else {
            for (size_t i = 0; i + 1 < data.size(); i += 2) out.samples.push_back(int16_t(le16(&data[i])));
        }
    }
    out.samples.resize(out.samples.size() / channels * channels);
    return out;
}

}  // namespace krol
