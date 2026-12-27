// memtable.h —— 内存表
//
// 对应组件：LevelDB db/memtable.h。
// 每个键只保留最新值或墓碑，不提供 MVCC。跳表的有序性允许顺序刷盘。
// 查找和拷贝迭代器快照时持共享锁，修改时持独占锁。
#pragma once

#include <cstddef>
#include <memory>
#include <shared_mutex>
#include <string>

#include "kv/iterator.h"
#include "kv/skiplist.h"
#include "kv/types.h"

namespace kv {

class MemTable {
 public:
  void Put(const std::string& key, const std::string& value);
  // 写入墓碑（即使这个键从没出现过也要写：它可能存在于更老的 SSTable 里）
  void Delete(const std::string& key);

  // 找到值时写入 *value 并返回 kFound；遇到墓碑返回 kDeleted；没有记录返回 kNotFound
  LookupResult Get(const std::string& key, std::string* value) const;

  // 近似内存占用（字节），用于判断是否需要刷盘
  size_t ApproximateMemoryUsage() const;
  size_t Count() const;

  // 返回按键升序的迭代器，墓碑也会出现在其中（type() == kDeletion）。
  std::unique_ptr<Iterator> NewIterator() const;

 private:
  struct Entry {
    ValueType type = ValueType::kValue;
    std::string value;
  };

  void Add(const std::string& key, ValueType type, const std::string& value);

  // 每个跳表节点除了键值本身之外的固定开销估计（节点结构 + vector + 字符串头）
  static constexpr size_t kNodeOverhead = 96;

  mutable std::shared_mutex mu_;  // 保护下面两个成员
  SkipList<std::string, Entry> table_;
  size_t memory_usage_ = 0;
};

}  // namespace kv
