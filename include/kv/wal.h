// wal.h —— 预写日志（Write-Ahead Log）
//
// 对应组件：LevelDB db/log_writer.h、db/log_reader.h。
// 磁盘格式（每条记录）：
//   [crc32: 4 字节][len: 4 字节][payload: len 字节]
//   payload = [type: 1][key_len: 4][key][value_len: 4][value]
//   crc32 覆盖 len 和 payload，任何一位损坏都能发现。
//
// 追加成功后才更新内存表。默认不逐条同步，掉电可能丢失最近的写入。
// 每个文件只重放到第一条无效记录，损坏点后的记录即使完整也无法恢复。
// DB::Recover 将重放结果刷成 SSTable，换用新的 WAL。
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

#include "kv/file.h"
#include "kv/types.h"

namespace kv {

class WalWriter {
 public:
  // 以追加方式打开 path
  WalWriter(const std::string& path, bool sync_each_write);

  void AddRecord(ValueType type, std::string_view key, std::string_view value);
  void Sync() { file_.Sync(); }
  uint64_t Size() const { return file_.Size(); }

 private:
  WritableFile file_;
  bool sync_each_write_;
};

struct WalReplayResult {
  uint64_t valid_bytes = 0;  // 完好记录组成的前缀长度
  uint64_t file_bytes = 0;   // 文件实际长度；大于 valid_bytes 说明末尾有坏数据
  size_t records = 0;        // 成功重放的记录数
};

using WalApplyFn = std::function<void(ValueType, std::string_view key, std::string_view value)>;

// 从头读取日志，对每条完好的记录调用 apply；遇到第一条不完整/校验失败的记录就停止。
WalReplayResult ReplayWal(const std::string& path, const WalApplyFn& apply);

}  // namespace kv
