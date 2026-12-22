// Part of the Krolmeister Project (2019-2026).

// Decoding of images, sound and AVF video into plain buffers the platform can show or play.
#pragma once

#include <algorithm>

#include "../archive/ciftree.h"
#include "../base/bytes.h"

namespace krol {

struct Image {
    uint32_t width = 0;
    uint32_t height = 0;
    Bytes rgba;  // 4 bytes per pixel, rows top to bottom
};

// Decodes an image payload from an archive. Handles PNG, the TGA files of
// version 2.3 trees, and bare 16/24/32-bit pixel rows described by the entry.
Image decodeImage(const CifEntry& entry, const Bytes& data);

// A PNG file's picture, in red, green, blue and alpha. Throws Error for a file that is not a PNG it can read.
Image decodePngFile(const Bytes& file);

struct Sound {
    uint32_t sampleRate = 0;
    uint32_t channels = 0;
    std::vector<int16_t> samples;  // interleaved
    uint32_t bits = 16;  // (the file's bits a sample: 8-bit samples are kept times 256)
};

// Decodes a HIS file (raw PCM or Ogg Vorbis inside).
Sound decodeHis(const Bytes& file);

// Decodes a DiamondWare digitized sound (".DWD", the earliest form of the engine): format 1.0 or 1.1, mono or
// stereo, signed 8-bit or 16-bit samples, uncompressed, as the title's sound library takes it. Throws Error for any
// other file.
Sound decodeDwd(const Bytes& file);

// A plain sound file: an Ogg Vorbis stream ("OggS") or a RIFF WAVE file of PCM samples, 8 or 16 bits, mono or
// stereo. Throws Error for any other file.
Sound decodeSoundFile(const Bytes& file);

// A 256-color palette (the earliest form of the engine draws everything through one): red, green, blue an entry.
struct Palette {
    uint8_t rgb[256][3] = {};
};

// A picture as indices into a palette, rows top to bottom.
struct IndexedImage {
    uint32_t width = 0;
    uint32_t height = 0;
    Bytes pixels;  // one byte a pixel
};

// The palette a BMP file gives, as the earliest form takes it: a fixed 3-3-2 color ramp,
// overwritten by the 1024 bytes after the file's two headers; of these the table's entries (the header's count of
// colors used, or 2 to the bits a pixel, none when the header is not 40 bytes or above 8 bits a pixel) have their
// red and blue swapped into place; any entries past the table keep the file's bytes as they lie. False when the file
// is shorter than its first header.
bool readBmpPalette(const Bytes& bmp, Palette& out);

// Puts entries [first, first + count) of `from` into the palette in force (a scene's start, the palette records).
void setPaletteEntries(Palette& inForce, const Palette& from, unsigned first, unsigned count);

// A BMP picture (8 or 24 bits a pixel, uncompressed) as indices into the palette in force when it is loaded: the
// earliest form loads each picture with the system's image loader and copies it onto an 8-bit surface, which matches
// every color to the nearest entry of that palette. Throws Error for other files.
IndexedImage decodeBmp(const Bytes& bmp, const Palette& inForce);

// A BMP picture (8 or 24 bits a pixel, uncompressed) in its own colors, for the tools.
Image decodeBmpOwnColors(const Bytes& bmp);

// Indices drawn through a palette.
Image drawIndexed(const IndexedImage& picture, const Palette& palette);

// A video the engine can step through, whatever its file format.
class Video {
public:
    virtual ~Video() = default;
    virtual uint32_t width() const = 0;
    virtual uint32_t height() const = 0;
    virtual uint32_t frameCount() const = 0;
    virtual uint32_t frameTimeMs() const = 0;
    // The file's own rate as its header gives it, frames per `den` seconds, where the format has one (a Bink film);
    // false where it has none.
    virtual bool rate(uint32_t& num, uint32_t& den) const { (void)num; (void)den; return false; }
    // How long after its start a film shows frame `n`, and which frame it shows `ms` after its start. A film with a
    // rate of its own keeps it exactly (frame n at n x 1000 x den / num ms, cut to whole ms, so the frames never
    // drift from the rate); one without steps a whole frame time each.
    uint64_t msOfFrame(uint64_t n) const {
        uint32_t num = 0, den = 0;
        if (rate(num, den) && num && den) return n * 1000ull * den / num;
        return n * std::max<uint32_t>(frameTimeMs(), 1);
    }
    uint32_t frameAtMs(uint64_t ms) const {
        uint32_t num = 0, den = 0;
        if (rate(num, den) && num && den) return uint32_t(((ms + 1) * num - 1) / (1000ull * den));
        return uint32_t(ms / std::max<uint32_t>(frameTimeMs(), 1));
    }
    // Whether its frames carry a plane of opacity (a Bink film's alpha plane).
    virtual bool hasAlpha() const { return false; }
    // (Told by the record playing it whether it is held still now: for game 18's makers' figures.)
    virtual void setHeld(bool) {}
    // The palette in force, for films stored as palette indices (AVF 1.0); other films ignore it. Frames decoded
    // after the call are drawn through it.
    virtual void setPalette(const Palette&) {}
    // For films stored as palette indices (AVF 1.0): frames decoded after the call leave the pixels of that index
    // clear (all four bytes 0), as a surface keyed by an index (-1: none). False for other films, which ignore it.
    virtual bool setKeyIndex(int) { return false; }
    // (AVF 2.0 films of a game that unpacks each whole frame into a buffer of its own, fresh from the heap) A whole
    // frame that unpacks short leaves the rest of its picture in this 16-bit pixel, where the original's buffer holds
    // leftover memory. Other films ignore it.
    virtual void setShortFramePixel(uint16_t) {}
    // Decodes frame n. Decoding in order is fastest; going backward may
    // restart from an earlier point in the file.
    virtual Image frame(uint32_t n) = 0;
};

// An AVI file (a RIFF form "AVI "), read as the plain container it is, from its own structure: the main header
// ("avih" in the "hdrl" list), each stream's header ("strh") and format ("strf") in its "strl" list, and each stream's
// chunks in the order they are played (interleaved in the "movi" list, sound with the pictures). The chunks are taken
// from the index ("idx1": a chunk's code, its flags, its place, its size), its places counted from the "movi" list's
// code or from the file's start, whichever the chunk heads found there bear out; a file without an index (or one that
// fits neither) has its "movi" list walked, the "rec " lists in it too. A chunk's stream is the two digits its code
// starts with. Throws Error for a file that is not one.
class AviFile {
public:
    struct Chunk {
        uint64_t offset = 0;  // the data's place in the file (after the chunk's 8-byte head)
        uint32_t size = 0;    // 0: nothing new (for pictures, the last one again)
        bool key = false;     // the index's key-frame mark
    };
    struct Stream {
        std::string type;     // "vids" or "auds"
        std::string handler;  // the coding's code (for pictures: "MSVC", "CRAM", ...)
        uint32_t flags = 0, initialFrames = 0, scale = 1, rate = 0, start = 0, length = 0, sampleSize = 0;
        Bytes format;         // the stream's "strf" chunk: a bitmap header for pictures, a wave format for sound
        std::vector<Chunk> chunks;
    };

    explicit AviFile(ReaderPtr file);
    uint32_t microsecondsPerFrame() const { return microsecondsPerFrame_; }
    uint32_t width() const { return width_; }
    uint32_t height() const { return height_; }
    const std::vector<Stream>& streams() const { return streams_; }
    // The first stream of a type ("vids", "auds"), or -1.
    int firstStream(const std::string& type) const;
    Bytes read(const Chunk& chunk) const;

private:
    void readHeaders(uint64_t at, uint64_t end);
    bool readIndex(uint64_t at, uint32_t size);
    void walkMovi(uint64_t at, uint64_t end);

    ReaderPtr file_;
    uint32_t microsecondsPerFrame_ = 0, width_ = 0, height_ = 0;
    std::vector<Stream> streams_;
    uint64_t movi_ = 0, moviEnd_ = 0;  // the "movi" list's code and its end
};

// The pictures of an AVI file's first picture stream (see openVideo).
std::unique_ptr<Video> openAviVideo(ReaderPtr file);

// The whole sound track of an AVI file (its first sound stream, its chunks one after another): plain PCM (format tag
// 1), 8 bits a sample (unsigned, as a WAVE file keeps them) or 16 (signed), mono or stereo. An empty Sound for a
// file with no sound stream or with another coding.
Sound decodeAviAudio(ReaderPtr file);

// Which Bink 2 library the game ships, where the two differ: game 29's (revision f only), or the one of games 30
// to 32 (revisions f and g; also used for any other game).
enum class Bink2Library { kRevisionFOnly, kRevisionsFAndG };

// Opens an AVF, AVI, Bink or Bink 2 video, judging by the start of the file. Throws Error
// for formats the engine cannot play, with a message fit to show the player.
std::unique_ptr<Video> openVideo(ReaderPtr file, Bink2Library bink2 = Bink2Library::kRevisionsFAndG);

// Bink video (signature "BIK") by the engine's own decoder (DD-008), with no other library: revision i, with
// or without transparency. Defined in bink1.cpp. Throws Error for other revisions.
std::unique_ptr<Video> openBink1Video(ReaderPtr file);

// The whole sound track of a Bink video (its first track, coded with the cosine transform), or an empty Sound
// if the file has none, uses another coding, or is not Bink of the first generation. Defined in bink1.cpp.
Sound decodeBink1Audio(ReaderPtr file);

// Bink 2 video (signature "KB2"), revisions f and g, by the engine's own decoder. Defined in bink2.cpp.
// Throws Error for other revisions.
std::unique_ptr<Video> openBink2Video(ReaderPtr file, Bink2Library library);

// AVF video ("AVF WayneSikes" / "AVF HerInter", format 2.0), and the earliest form's AVF 1.0 (tag "ALG"): 8-bit
// palette indices, every frame a whole picture, drawn through the palette in force (`setPalette`).
class AvfVideo final : public Video {
public:
    explicit AvfVideo(ReaderPtr file);

    uint32_t width() const override { return width_; }
    uint32_t height() const override { return height_; }
    uint32_t frameCount() const override { return uint32_t(frames_.size()); }
    uint32_t frameTimeMs() const override { return frameTimeMs_; }
    void setPalette(const Palette& palette) override { palette_ = palette; }
    void setShortFramePixel(uint16_t pixel) override { shortFramePixel_ = pixel; }
    bool setKeyIndex(int index) override {
        keyIndex_ = index;
        return avf1_;
    }
    Image frame(uint32_t n) override;
    // AVF 1.0 only: frame n as palette indices (for drawing with a key color or through a palette changed later).
    IndexedImage indexedFrame(uint32_t n);
    bool indexed() const { return avf1_; }

private:
    struct Frame {
        uint32_t offset = 0;
        uint32_t storedSize = 0;
        uint32_t size = 0;
        uint8_t type = 0;
    };

    void decodeInto(uint32_t n);
    void openAvf1();

    ReaderPtr file_;
    uint32_t width_ = 0;
    uint32_t height_ = 0;
    uint32_t depth_ = 0;
    uint32_t frameTimeMs_ = 0;
    bool compressed_ = false;
    bool avf1_ = false;          // AVF 1.0
    uint8_t avf1Packing_ = 0;    // AVF 1.0: 1 stored as is, 2 LZSS, 3 and 4 nothing decoded
    bool avf1BottomUp_ = false;  // AVF 1.0: rows stored bottom to top
    int32_t shortFramePixel_ = -1;  // (see setShortFramePixel; -1: the rest stays as it was)
    Palette palette_;              // AVF 1.0: the palette in force
    int keyIndex_ = -1;            // AVF 1.0: the index drawn clear (see setKeyIndex)
    std::vector<Frame> frames_;
    Bytes pixels_;          // current picture, in the pixel format of the file
    int64_t current_ = -1;  // index of the frame held in pixels_
};

}  // namespace krol
