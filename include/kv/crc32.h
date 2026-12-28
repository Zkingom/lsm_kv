// crc32.h —— CRC32 校验和（IEEE 802.3 多项式，与 zlib 的 crc32 结果相同）
//
// 对应组件：LevelDB util/crc32c.h（LevelDB 用的是 Castagnoli 多项式 CRC32C，
// 现代 CPU 有 SSE4.2 指令硬件加速；这里用更常见的 IEEE 版本，原理一样）。
// 256 项查表法按字节计算校验和，用于检测意外损坏。不能纠错或验证来源。
#pragma once

#include <cstdint>
#include <string_view>

namespace kv {

uint32_t Crc32(std::string_view data);

}  // namespace kv
