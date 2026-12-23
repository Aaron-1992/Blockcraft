#pragma once

namespace bc {

constexpr int kChunk = 32;                    // blocks per chunk side
constexpr int kHeight = 512;                  // blocks from bedrock to the build limit
constexpr int kSections = kHeight / kChunk;   // cubic sections per chunk
constexpr int kSeaLevel = 160;                // y of the topmost water block of the sea

}  // namespace bc
