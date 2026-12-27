// sstable.h —— SSTable 的写入（TableBuilder）与只读访问（Table）
//
// 对应组件：LevelDB table/table_builder.h、include/leveldb/table.h。
// 格式见 sstable_format.h。
//
// SSTable 发布后不可变。索引和过滤器常驻内存，单表点查最多读取一个数据块。
// 迭代器持有 Table 的共享所有权，确保版本切换后仍能访问已打开的文件。
#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "kv/file.h"
#include "kv/iterator.h"
#include "kv/options.h"
#include "kv/sstable_format.h"
#include "kv/types.h"

namespace kv {

class TableBuilder {
 public:
  TableBuilder(const std::string& path, const Options& options);

  // 键必须严格递增。墓碑也要写进去：它要遮住更老文件里的旧值。
  void Add(std::string_view key, ValueType type, std::string_view value);
  // 写出剩余数据块、过滤器、索引和 footer，并 fdatasync。返回文件大小。
  uint64_t Finish();

  uint64_t NumEntries() const { return num_entries_; }
  // 当前已写出的字节数 + 缓冲中的字节数（Compaction 用它决定何时切换到新文件）
  uint64_t EstimatedSize() const { return file_.Size() + data_block_.size(); }

 private:
  void FlushDataBlock();

  const size_t block_size_;
  const bool use_bloom_;
  const int bloom_bits_per_key_;
  WritableFile file_;
  std::string data_block_;   // 正在攒的数据块
  std::string index_block_;  // 所有已写出数据块的索引
  std::string last_key_;
  uint64_t num_entries_ = 0;
  std::vector<uint64_t> key_hashes_;  // 用于最后构造布隆过滤器（只存 8 字节哈希，不存键）
};

class Table : public std::enable_shared_from_this<Table> {
 public:
  // 打开并读入 footer、索引；失败抛 IOError
  static std::shared_ptr<Table> Open(const std::string& path);

  // 布隆过滤器判断：false 表示一定不存在
  bool MayContain(const std::string& key) const;
  // 语义同 MemTable::Get：kFound / kDeleted（墓碑）/ kNotFound。会先查布隆过滤器
  LookupResult Get(const std::string& key, std::string* value) const;
  // 有序迭代整个表（包括墓碑）
  std::unique_ptr<Iterator> NewIterator() const;

  const std::string& smallest() const { return smallest_; }
  const std::string& largest() const { return index_.back().last_key; }
  uint64_t file_size() const { return file_.Size(); }
  // 累计读过多少次数据块（统计用：衡量布隆过滤器省掉了多少 I/O）
  uint64_t block_reads() const { return block_reads_.load(std::memory_order_relaxed); }

 private:
  friend class TableIterator;
  explicit Table(const std::string& path) : file_(path) {}

  // 第一个 last_key >= key 的数据块下标；所有块都比 key 小时返回 index_.size()
  size_t FindBlock(const std::string& key) const;
  std::vector<Record> ReadDataBlock(size_t block_index) const;

  RandomAccessFile file_;
  std::vector<IndexEntry> index_;
  std::string filter_;  // 布隆过滤器，常驻内存；为空表示没有过滤器
  std::string smallest_;
  // 多个读线程会同时累加，所以用原子变量；只是统计，不需要和其它数据同步，用 relaxed 即可
  mutable std::atomic<uint64_t> block_reads_{0};
};

}  // namespace kv
