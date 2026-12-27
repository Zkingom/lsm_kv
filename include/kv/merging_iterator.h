// merging_iterator.h —— 多路归并迭代器
//
// 对应组件：LevelDB table/merger.cc。
// 把多个各自有序的迭代器合并成一个有序流。同一个键在多个子迭代器中出现时，
// 只输出"最新"的那一份——约定子迭代器按 新→旧 的顺序传入（下标越小越新）。
//
// 每步线性选取最小键，k 路输入的选择开销为 O(k)。所有同键迭代器一起推进。
// 保留墓碑供 Compaction 判断是否可回收，DB::Scan 在生成用户结果时再过滤。
#pragma once

#include <memory>
#include <vector>

#include "kv/iterator.h"

namespace kv {

class MergingIterator : public Iterator {
 public:
  // children[0] 最新，children.back() 最旧
  explicit MergingIterator(std::vector<std::unique_ptr<Iterator>> children);

  bool Valid() const override { return current_ != nullptr; }
  void SeekToFirst() override;
  void Seek(const std::string& target) override;
  void Next() override;

  const std::string& key() const override { return current_->key(); }
  const std::string& value() const override { return current_->value(); }
  ValueType type() const override { return current_->type(); }

 private:
  // 在所有有效的子迭代器里找键最小的；键相同时取下标小的（更新的）
  void FindSmallest();

  std::vector<std::unique_ptr<Iterator>> children_;
  Iterator* current_ = nullptr;
};

}  // namespace kv
