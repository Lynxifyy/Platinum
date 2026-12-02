#pragma once
#include <cstdint>
#include "offsets_1.26.60.4.hpp"

namespace caramel_aio::offsets {

// Verified RVAs from BEDROCK_OFFSETS_1.26.60.4.zip (libminecraftpe.so, arm64-v8a)
inline constexpr std::uintptr_t kClientInstanceTickDestroyBlock = 0x9bdccb8;
inline constexpr std::uintptr_t kGameModeSendTryDestroyBlock   = 0x100a5048;
inline constexpr std::uintptr_t kStartMenuScreenControllerV0    = 0xa6bd3e0;
inline constexpr std::uintptr_t kClientInstanceV0               = 0x9b727d8;

// Vtable RVAs from offsets_1.26.60.4.hpp
inline constexpr std::uintptr_t kLocalPlayerVtable  = bedrock_offsets::kLocalPlayer.offset;
inline constexpr std::uintptr_t kServerPlayerVtable = bedrock_offsets::kServerPlayer.offset;

} // namespace caramel_aio::offsets
