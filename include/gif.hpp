#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace CustomSkybox {
// One frame of a GIF: width*height*3 bytes (red, green, blue), top row first.
struct GifFrame {
  std::vector<uint8_t> rgb;
  int delayMs = 100;
};

struct GifImage {
  int width = 0;
  int height = 0;
  std::vector<GifFrame> frames;
};

// Decodes a GIF file (all frames, with the right disposal handling).
// Stops adding frames once they would need more than maxBytes of memory.
bool DecodeGif(const std::vector<uint8_t>& data, GifImage& out, size_t maxBytes);
}  // namespace CustomSkybox
