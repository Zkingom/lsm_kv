// file.h —— 对 POSIX 文件系统调用的薄封装
//
// 对应组件：LevelDB include/leveldb/env.h + util/env_posix.cc。
// write 处理短写和 EINTR，完成后数据可能仍在页缓存中。
// fdatasync 同步文件数据，创建或替换文件时还要单独 fsync 目录来持久化目录项。
// pread 不修改共享的文件偏移量，支持多个线程通过同一 fd 并发读取。
#pragma once

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>

namespace kv {

// I/O 失败（磁盘满、权限、文件损坏等）统一抛这个异常。
// 选择异常而不是错误码的原因见 docs/DECISIONS.md。
class IOError : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

// 只追加写的文件（WAL、正在生成的 SSTable）
class WritableFile {
 public:
  // truncate=true 时清空已有内容，否则在末尾追加
  explicit WritableFile(const std::string& path, bool truncate = false);
  ~WritableFile();
  WritableFile(const WritableFile&) = delete;
  WritableFile& operator=(const WritableFile&) = delete;

  void Append(std::string_view data);
  // [持久化] 把内核缓存刷到磁盘
  void Sync();
  uint64_t Size() const { return size_; }
  const std::string& path() const { return path_; }

 private:
  std::string path_;
  int fd_ = -1;
  uint64_t size_ = 0;
};

// 随机读文件（SSTable）。Read 是 const 且线程安全（基于 pread）。
class RandomAccessFile {
 public:
  explicit RandomAccessFile(const std::string& path);
  ~RandomAccessFile();
  RandomAccessFile(const RandomAccessFile&) = delete;
  RandomAccessFile& operator=(const RandomAccessFile&) = delete;

  // 读 [offset, offset+n)，读不满就抛 IOError
  std::string Read(uint64_t offset, size_t n) const;
  uint64_t Size() const { return size_; }

 private:
  std::string path_;
  int fd_ = -1;
  uint64_t size_ = 0;
};

// 进程级独占锁：防止两个进程同时打开同一个数据目录把文件写乱
class FileLock {
 public:
  explicit FileLock(const std::string& path);
  ~FileLock();
  FileLock(const FileLock&) = delete;
  FileLock& operator=(const FileLock&) = delete;

 private:
  int fd_ = -1;
};

std::string ReadFileToString(const std::string& path);
// [持久化] fsync 目录本身，让目录项（新文件名、rename、删除）落盘
void SyncDir(const std::string& dir);
// [持久化] 原子地用 content 替换 path：写临时文件 → fdatasync → rename → fsync 目录
void WriteFileAtomically(const std::string& path, std::string_view content);

}  // namespace kv
