// options.h —— 引擎可调参数
//
// 对应组件：LevelDB include/leveldb/options.h。
// 默认写入可停留在内核页缓存。sync_wal 启用逐条 fdatasync，增加写路径等待。
// 提高内存表阈值通常减少刷盘次数，也可能增加恢复和范围扫描的开销。
#pragma once

#include <cstddef>
#include <cstdint>

namespace kv {

struct Options {
  // [持久化][性能] 每次写入 WAL 后是否立刻 fdatasync。默认关闭，与 LevelDB 默认一致。
  bool sync_wal = false;

  // MemTable 近似内存占用超过该值就冻结并刷成 SSTable
  size_t memtable_size = 4 << 20;

  // SSTable 数据块的目标大小
  size_t block_size = 4 << 10;

  // 每个 SSTable 是否带布隆过滤器，以及每个键占多少比特（10 比特 ≈ 0.8% 误判率）
  // [性能] 代价：每个键多占 bits/8 字节内存（过滤器常驻内存），写 SSTable 时多算一次哈希。
  bool use_bloom_filter = true;
  int bloom_bits_per_key = 10;

  // ---- Compaction（策略见 compaction.h 和 docs/DECISIONS.md）----
  // L0 文件数达到该值触发 L0→L1 压缩
  int l0_compaction_trigger = 4;
  // L0 文件数达到该值时暂停写入，等后台压缩追上（写停顿 write stall，防止 L0 无限堆积拖垮读）
  size_t l0_stop_writes_trigger = 12;
  // L1 的容量上限；L2、L3 依次 ×10
  uint64_t level1_max_bytes = 10 << 20;
  // 压缩输出的单个 SSTable 目标大小
  uint64_t target_file_size = 2 << 20;
};

}  // namespace kv
