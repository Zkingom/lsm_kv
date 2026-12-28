// db.h —— 对外接口
//
// 对应组件：LevelDB include/leveldb/db.h + db/db_impl.h。
// Put/Delete 持有 write_mu_，先追加 WAL，再更新可见的 MemTable。
// Get/Scan 在 mu_ 下取得 mem_、imm_ 和 current_ 的共享所有权，再到锁外查询。
// MemTable 使用读写锁。Version 持有 Table 及其文件描述符，unlink 后仍允许已有读者读完。
// 加锁顺序为 write_mu_ → mu_ → MemTable 内部锁。
// 后台线程在 mu_ 外生成 SSTable，持锁发布 MANIFEST、安装版本、清理过期文件。
// 发布前旧 WAL 仍可重放，发布后由 MANIFEST 标识生效的表及需重放的日志。
#pragma once

#include <condition_variable>
#include <cstddef>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "kv/compaction.h"
#include "kv/file.h"
#include "kv/memtable.h"
#include "kv/options.h"
#include "kv/version.h"
#include "kv/wal.h"

namespace kv {

// 运行统计。写放大 ≈ (flush_bytes + compaction_bytes) / user_bytes_written
struct DBStats {
  uint64_t user_bytes_written = 0;  // 用户 Put/Delete 的键+值字节数
  uint64_t flush_bytes = 0;         // 刷盘写出的 SSTable 字节数
  uint64_t compaction_bytes = 0;    // 压缩写出的 SSTable 字节数
  uint64_t flushes = 0;
  uint64_t compactions = 0;         // 不含 trivial move
  uint64_t trivial_moves = 0;
  uint64_t block_reads = 0;         // 当前所有 SSTable 累计读数据块的次数
};

class DB {
 public:
  // 打开（不存在则创建）数据目录 dir，从 MANIFEST + WAL 恢复，并启动后台线程。失败抛 IOError。
  static std::unique_ptr<DB> Open(const Options& options, const std::string& dir);
  // 停止后台线程。内存表里的数据已在 WAL 中，不需要在关闭时刷盘。
  ~DB();

  DB(const DB&) = delete;
  DB& operator=(const DB&) = delete;

  // 以下接口都是线程安全的
  void Put(const std::string& key, const std::string& value);
  void Delete(const std::string& key);
  std::optional<std::string> Get(const std::string& key) const;

  // 范围扫描：返回 [start, end) 内所有存活的键值对（按键升序），最多 limit 条。
  // end 为空串表示没有上界。
  std::vector<std::pair<std::string, std::string>> Scan(
      const std::string& start, const std::string& end,
      size_t limit = std::numeric_limits<size_t>::max()) const;

  // 手动全量压缩：把每一层依次压到下一层，最终数据都在最底层（墓碑被彻底清除）。期间写入会等待。
  void CompactAll();
  // 等后台的刷盘/压缩全部做完（测试和基准用，让文件布局稳定下来）
  void WaitForIdle();

  // 调试/测试用：某一层当前的 SSTable 个数、所有 SSTable 的总字节数
  int NumFilesAtLevel(int level) const;
  uint64_t TotalTableBytes() const;
  DBStats GetStats() const;

 private:
  // 一次读操作看到的完整视图：三者在同一把锁下一起拷贝，保证互相一致
  struct SuperVersion {
    std::shared_ptr<MemTable> mem;
    std::shared_ptr<MemTable> imm;
    std::shared_ptr<const Version> version;
  };

  DB(const Options& options, const std::string& dir);

  // ---- 恢复（db.cpp）----
  void Recover();
  void LoadManifest(uint64_t* min_log_number);
  void ReplayLogs(uint64_t min_log_number);

  // ---- 读写（db.cpp）----
  void Write(ValueType type, const std::string& key, const std::string& value);
  void MakeRoomForWrite(std::unique_lock<std::mutex>& lock);
  void SwitchMemTable();
  SuperVersion GetSuperVersion() const;
  void ThrowIfBackgroundError() const;

  // ---- 后台工作（db_background.cpp）。带 lock 参数的函数：调用时持有 mu_，内部可能临时放锁 ----
  void BackgroundLoop();
  bool HasBackgroundWork() const;
  void DoBackgroundWork(std::unique_lock<std::mutex>& lock);
  void FlushImmutable(std::unique_lock<std::mutex>& lock);
  void BackgroundCompaction(std::unique_lock<std::mutex>& lock, const Compaction& c);
  void ManualCompaction(std::unique_lock<std::mutex>& lock);
  std::shared_ptr<FileMeta> WriteLevel0Table(const MemTable& mem, uint64_t number);
  void SaveManifest(const Version& version, uint64_t log_number);
  void RemoveObsoleteFiles();
  uint64_t MinLiveLogNumber() const { return imm_ ? imm_log_number_ : log_number_; }

  const Options options_;
  const std::string dir_;
  std::unique_ptr<FileLock> lock_;

  // 写者互斥锁：保证单写者，同时保护 wal_（只有持有它的写者会碰 wal_）
  std::mutex write_mu_;
  std::unique_ptr<WalWriter> wal_;

  // 保护以下所有成员
  mutable std::mutex mu_;
  std::condition_variable bg_cv_;  // 后台有活了 / 后台干完一件活了，都通过它通知
  std::shared_ptr<MemTable> mem_;  // 可写内存表
  std::shared_ptr<MemTable> imm_;  // 已冻结、等待刷盘的内存表（可能为空）
  uint64_t log_number_ = 0;        // mem_ 对应的 WAL 编号
  uint64_t imm_log_number_ = 0;    // imm_ 对应的（最老的）WAL 编号
  uint64_t next_file_number_ = 1;
  std::shared_ptr<const Version> current_;
  CompactPointers compact_pointers_;  // 只有后台线程使用
  bool shutting_down_ = false;
  bool manual_compaction_ = false;
  std::string bg_error_;  // 后台出错后记下原因；之后所有写入都会失败
  DBStats stats_;         // block_reads 字段不在这里维护，GetStats 时现算

  std::thread bg_thread_;  // 放在最后：构造时其它成员都已初始化
};

}  // namespace kv
