// bloom.h —— 布隆过滤器
//
// 对应组件：LevelDB util/bloom.cc（FilterPolicy）。
// 原理：m 个比特位，k 个哈希函数。插入时把 k 个位置置 1；查询时 k 个位置全为 1 才"可能存在"，
// 只要有一个是 0 就"一定不存在"。所以只有假阳性（误判存在），没有假阴性。
//
// 双重哈希 h_i = h1 + i·h2（Kirsch & Mitzenmacher, 2006）。
// 理想哈希下误判率约 (1 - e^(-k·n/m))^k，10 bit/key、k = 7 时约 0.8%。
// 点查用过滤器跳过文件，范围扫描按文件的最小/最大键裁剪。
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace kv {

// 64 位哈希（FNV-1a + MurmurHash3 的 fmix64 终结混淆，让相似的键哈希值也分散）
uint64_t BloomHash(std::string_view key);

// 由所有键的哈希值构造过滤器。格式：[比特数组][k: 1 字节]
std::string BuildBloomFilter(const std::vector<uint64_t>& key_hashes, int bits_per_key);

// 空过滤器（长度为 0）一律返回 true：表示"没有过滤器，不能排除"
bool BloomMayContain(std::string_view filter, std::string_view key);

}  // namespace kv
