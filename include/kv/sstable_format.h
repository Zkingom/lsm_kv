// sstable_format.h —— SSTable 的磁盘格式（读写两端共用）
//
// 对应组件：LevelDB table/format.h、table/block_builder.h。
//
// 文件布局：
//   [数据块 0][crc]
//   [数据块 1][crc]
//   ...
//   [过滤器块][crc]      ← 布隆过滤器，没有时长度为 0
//   [索引块][crc]
//   [footer: 40 字节]    ← 固定长度，放在文件最末尾，打开文件时先读它
//
// 数据块里的每条记录：[type: 1][key_len: 4][key][value_len: 4][value]
// 索引块里的每条记录：[key_len: 4][该数据块最后一个键][offset: 8][size: 8]
// footer：[index offset: 8][index size: 8][filter offset: 8][filter size: 8][magic: 8]
//
// 从文件末尾读取定长 footer 定位索引，再二分查找第一个 last_key >= 目标键的块。
// 校验范围为单个块，点查无需扫描整个文件。
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "kv/file.h"
#include "kv/iterator.h"
#include "kv/types.h"

namespace kv {

struct BlockHandle {
  uint64_t offset = 0;
  uint64_t size = 0;  // 块内容长度，不含后面 4 字节的 crc
};

struct Footer {
  BlockHandle index;
  BlockHandle filter;
};

struct IndexEntry {
  std::string last_key;  // 该数据块中最大的键
  BlockHandle handle;
};

constexpr size_t kFooterSize = 40;
constexpr uint64_t kTableMagic = 0x314c42545353564bull;  // 小端字节就是 "KVSSTBL1"
constexpr size_t kBlockTrailerSize = 4;                   // 每个块后面的 crc32

std::string EncodeFooter(const Footer& footer);
// 长度或 magic 不对时抛 IOError
Footer DecodeFooter(std::string_view data);

void AppendDataEntry(std::string* block, std::string_view key, ValueType type,
                     std::string_view value);
// 解析整个数据块，格式错误抛 IOError
std::vector<Record> DecodeDataBlock(std::string_view contents);

void AppendIndexEntry(std::string* block, const IndexEntry& entry);
std::vector<IndexEntry> DecodeIndexBlock(std::string_view contents);

// [持久化] 写出块内容 + crc，返回块的位置
BlockHandle WriteBlock(WritableFile* file, std::string_view contents);
// 读出块内容并校验 crc，不一致抛 IOError
std::string ReadBlock(const RandomAccessFile& file, const BlockHandle& handle);

}  // namespace kv
