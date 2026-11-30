#include "gif.hpp"

#include <algorithm>
#include <cstring>

namespace CustomSkybox {
namespace {
struct Reader {
  const uint8_t* data;
  size_t size;
  size_t pos = 0;
  bool ok = true;

  uint8_t u8() {
    if (pos >= size) {
      ok = false;
      return 0;
    }
    return data[pos++];
  }
  int u16() {
    int low = u8();
    int high = u8();
    return low | (high << 8);
  }
  void skip(size_t count) {
    if (pos + count > size) {
      ok = false;
      pos = size;
    } else {
      pos += count;
    }
  }
};

void SkipSubBlocks(Reader& r) {
  while (r.ok) {
    int count = r.u8();
    if (count == 0) break;
    r.skip(count);
  }
}

// GIF's variable-length LZW. Fills 'out' with colour indices.
void LzwDecode(int minCodeSize, const std::vector<uint8_t>& data, size_t pixelCount,
               std::vector<uint8_t>& out) {
  if (minCodeSize < 2 || minCodeSize > 11) {
    out.assign(pixelCount, 0);
    return;
  }
  const int clearCode = 1 << minCodeSize;
  const int endCode = clearCode + 1;
  int codeSize = minCodeSize + 1;
  int nextCode = endCode + 1;

  std::vector<uint16_t> prefix(4096, 0);
  std::vector<uint8_t> suffix(4096, 0);
  std::vector<uint8_t> stack(4097, 0);
  for (int i = 0; i < clearCode; i++) suffix[i] = static_cast<uint8_t>(i);

  out.clear();
  out.reserve(pixelCount);

  int previous = -1;
  uint32_t bitBuffer = 0;
  int bitCount = 0;
  size_t position = 0;

  while (out.size() < pixelCount) {
    while (bitCount < codeSize) {
      if (position >= data.size()) goto finished;
      bitBuffer |= static_cast<uint32_t>(data[position++]) << bitCount;
      bitCount += 8;
    }
    int code = static_cast<int>(bitBuffer & ((1u << codeSize) - 1));
    bitBuffer >>= codeSize;
    bitCount -= codeSize;

    if (code == clearCode) {
      codeSize = minCodeSize + 1;
      nextCode = endCode + 1;
      previous = -1;
      continue;
    }
    if (code == endCode) break;

    if (previous == -1) {
      if (code >= clearCode) break;
      out.push_back(suffix[code]);
      previous = code;
      continue;
    }
    if (code > nextCode) break;  // broken file

    int stackSize = 0;
    int current = code;
    if (code == nextCode) {
      // The special case: previous string + its own first character.
      int walk = previous;
      while (walk >= clearCode) walk = prefix[walk];
      stack[stackSize++] = suffix[walk];
      current = previous;
    }
    while (current >= clearCode) {
      stack[stackSize++] = suffix[current];
      current = prefix[current];
    }
    stack[stackSize++] = suffix[current];
    uint8_t firstChar = suffix[current];

    for (int k = stackSize - 1; k >= 0 && out.size() < pixelCount; k--) {
      out.push_back(stack[k]);
    }

    if (nextCode < 4096) {
      prefix[nextCode] = static_cast<uint16_t>(previous);
      suffix[nextCode] = firstChar;
      nextCode++;
      if (nextCode == (1 << codeSize) && codeSize < 12) codeSize++;
    }
    previous = code;
  }

finished:
  if (out.size() < pixelCount) out.resize(pixelCount, 0);
}

// Row order of an interlaced image.
std::vector<int> InterlacedRows(int height) {
  std::vector<int> rows;
  rows.reserve(height);
  const int start[4] = {0, 4, 2, 1};
  const int step[4] = {8, 8, 4, 2};
  for (int pass = 0; pass < 4; pass++) {
    for (int y = start[pass]; y < height; y += step[pass]) rows.push_back(y);
  }
  return rows;
}
}  // namespace

bool DecodeGif(const std::vector<uint8_t>& data, GifImage& out, size_t maxBytes) {
  if (data.size() < 13 || std::memcmp(data.data(), "GIF", 3) != 0) return false;

  Reader r{data.data(), data.size()};
  r.skip(6);  // "GIF89a"
  const int width = r.u16();
  const int height = r.u16();
  const uint8_t screenFlags = r.u8();
  r.u8();  // background colour index
  r.u8();  // pixel aspect ratio
  if (!r.ok || width <= 0 || height <= 0) return false;

  std::vector<uint8_t> globalTable;
  if (screenFlags & 0x80) {
    size_t tableSize = 3u << ((screenFlags & 7) + 1);
    globalTable.resize(tableSize);
    for (size_t i = 0; i < tableSize; i++) globalTable[i] = r.u8();
  }

  out.width = width;
  out.height = height;
  out.frames.clear();

  // The canvas is 0 where nothing was drawn (transparent), otherwise 0xFFRRGGBB.
  std::vector<uint32_t> canvas(static_cast<size_t>(width) * height, 0);
  std::vector<uint32_t> savedCanvas;

  int delayMs = 100;
  int disposal = 0;
  bool hasTransparency = false;
  int transparentIndex = 0;

  int previousDisposal = 0;
  int prevX = 0, prevY = 0, prevW = 0, prevH = 0;
  size_t bytesUsed = 0;

  while (r.ok && r.pos < r.size) {
    int blockId = r.u8();
    if (blockId == 0x3B) break;  // end of file

    if (blockId == 0x21) {  // extension
      int label = r.u8();
      if (label == 0xF9) {  // graphic control: delay, disposal, transparency
        int blockSize = r.u8();
        int flags = r.u8();
        int delay = r.u16();
        int transparent = r.u8();
        if (blockSize > 4) r.skip(blockSize - 4);
        disposal = (flags >> 2) & 7;
        hasTransparency = (flags & 1) != 0;
        transparentIndex = transparent;
        delayMs = delay * 10;
      }
      SkipSubBlocks(r);
      continue;
    }

    if (blockId != 0x2C) continue;  // unknown block: ignore

    // Image descriptor.
    int left = r.u16();
    int top = r.u16();
    int imageW = r.u16();
    int imageH = r.u16();
    int imageFlags = r.u8();

    std::vector<uint8_t> localTable;
    if (imageFlags & 0x80) {
      size_t tableSize = 3u << ((imageFlags & 7) + 1);
      localTable.resize(tableSize);
      for (size_t i = 0; i < tableSize; i++) localTable[i] = r.u8();
    }
    const bool interlaced = (imageFlags & 0x40) != 0;
    int minCodeSize = r.u8();

    std::vector<uint8_t> compressed;
    while (r.ok) {
      int count = r.u8();
      if (count == 0) break;
      for (int i = 0; i < count && r.ok; i++) compressed.push_back(r.u8());
    }
    if (!r.ok) break;

    // Undo what the previous frame asked for.
    if (previousDisposal == 2) {
      for (int y = prevY; y < prevY + prevH && y < height; y++) {
        for (int x = prevX; x < prevX + prevW && x < width; x++) {
          if (x >= 0 && y >= 0) canvas[static_cast<size_t>(y) * width + x] = 0;
        }
      }
    } else if (previousDisposal == 3 && !savedCanvas.empty()) {
      canvas = savedCanvas;
    }
    if (disposal == 3) {
      savedCanvas = canvas;
    } else {
      savedCanvas.clear();
    }

    // Decode and draw this frame on top of the canvas.
    std::vector<uint8_t> indices;
    LzwDecode(minCodeSize, compressed, static_cast<size_t>(imageW) * imageH, indices);
    const std::vector<uint8_t>& palette = localTable.empty() ? globalTable : localTable;
    std::vector<int> rowOrder;
    if (interlaced) rowOrder = InterlacedRows(imageH);

    for (int row = 0; row < imageH; row++) {
      int y = top + (interlaced ? rowOrder[row] : row);
      if (y < 0 || y >= height) continue;
      for (int col = 0; col < imageW; col++) {
        int x = left + col;
        if (x < 0 || x >= width) continue;
        int index = indices[static_cast<size_t>(row) * imageW + col];
        if (hasTransparency && index == transparentIndex) continue;
        uint32_t color = 0xFF000000u;
        if (static_cast<size_t>(index) * 3 + 2 < palette.size()) {
          color |= (static_cast<uint32_t>(palette[index * 3]) << 16) |
                   (static_cast<uint32_t>(palette[index * 3 + 1]) << 8) |
                   static_cast<uint32_t>(palette[index * 3 + 2]);
        }
        canvas[static_cast<size_t>(y) * width + x] = color;
      }
    }

    // Keep this frame (stop if we would use too much memory).
    size_t frameBytes = static_cast<size_t>(width) * height * 3;
    if (bytesUsed + frameBytes > maxBytes) break;
    bytesUsed += frameBytes;

    GifFrame frame;
    frame.rgb.resize(frameBytes);
    for (size_t i = 0; i < canvas.size(); i++) {
      uint32_t color = canvas[i];
      if ((color >> 24) == 0) color = 0;  // transparent -> black
      frame.rgb[i * 3] = static_cast<uint8_t>((color >> 16) & 0xFF);
      frame.rgb[i * 3 + 1] = static_cast<uint8_t>((color >> 8) & 0xFF);
      frame.rgb[i * 3 + 2] = static_cast<uint8_t>(color & 0xFF);
    }
    frame.delayMs = delayMs <= 10 ? 100 : delayMs;  // same rule browsers use
    out.frames.push_back(std::move(frame));

    previousDisposal = disposal;
    prevX = left;
    prevY = top;
    prevW = imageW;
    prevH = imageH;
    // These only apply to one image.
    disposal = 0;
    hasTransparency = false;
    delayMs = 100;
  }

  return !out.frames.empty();
}
}  // namespace CustomSkybox
