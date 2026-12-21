// Part of the Krolmeister Project (2019-2026).

// Pictures written as files for the player to keep: Krolmeister's own encoders, written from the published standards
// (JPEG: ITU-T T.81, baseline sequential, with its Annex K tables and the JFIF header; PNG: its specification, with
// a deflate stream after RFC 1950 and RFC 1951). Nothing from outside the project.
#pragma once

#include <string>

#include "gfx.h"

namespace krol::game {

// A baseline JPEG file of the picture (the see-through points drawn as they are, without their alpha): Y, Cb and Cr
// with the color halved both ways (4:2:0), the standard's example tables scaled for a quality of 1 to 100 as the
// Independent JPEG Group's library scales them, and the standard's example Huffman tables. Games 13 to 15 save through
// Windows' GDI+ with one encoder parameter, the quality, and the system codec it hands the work to (an IJG-library
// build holding the standard's tables) keeps its defaults for the rest: baseline, 4:2:0, the standard's Huffman
// tables. Those are matched; its arithmetic (DCT, rounding) and its header's resolution are not, so bytes may differ.
std::string encodeJpeg(const Surface& s, int quality);

// An uncompressed 24-bit bitmap file (BI_RGB; rows from the bottom, each padded to four bytes; no resolution), each
// channel masked with `channelMask` (0xF8 keeps five bits a channel, as games 9 to 12 write their screen files).
std::string encodeBmp(const Surface& s, uint8_t channelMask = 0xFF);

// The picture as a PNG file's bytes (rows of red, green and blue, each filtered, then deflated): for pictures the
// player keeps, as the cheat menu's screen pictures and the award pictures.
std::string encodePng(const Surface& s);

// The bytes in a zlib stream (RFC 1950) of fixed-code deflate blocks (RFC 1951) with matches found by a hash of the
// next three bytes: plain, but far smaller than the bytes stored.
std::string zlibCompress(const std::string& raw);

}  // namespace krol::game
