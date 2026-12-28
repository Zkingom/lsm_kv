// server.h —— 基于 epoll 的单 Reactor TCP 服务
//
// 对应组件：Redis 的 ae 事件循环 / muduo 的 EventLoop（单线程版）。
// 结构：一个线程跑 epoll_wait 循环，所有连接的读、解析、执行命令、写回都在这个线程里完成。
//   - 监听 socket 可读 → accept 新连接（非阻塞），注册 EPOLLIN
//   - 连接可读        → 读到 EAGAIN 为止，追加进输入缓冲，按 '\n' 切出完整命令逐条执行，
//                       响应追加进输出缓冲并尝试立即发送
//   - 连接可写        → 继续发送输出缓冲；发完就取消 EPOLLOUT 关注
//   - eventfd 可读    → 别的线程（或信号处理函数）调用了 Stop()，退出循环
//
// 水平触发，只有待发送数据非空时才监听 EPOLLOUT。
// 输出积压达到阈值后暂停后续读取。同步命令执行可能阻塞其他连接。
#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <unordered_map>

#include "kv/db.h"

namespace kv {

class Server {
 public:
  // 绑定指定的 IPv4 地址并开始监听；port 为 0 时由系统分配（测试用）。失败抛 IOError
  Server(DB* db, uint16_t port, const std::string& bind_address = "0.0.0.0");
  ~Server();
  Server(const Server&) = delete;
  Server& operator=(const Server&) = delete;

  uint16_t port() const { return port_; }

  // 运行事件循环，直到 Stop() 被调用
  void Run();
  // 线程安全，也可以在信号处理函数里调用（只做原子写和 write(2)）
  void Stop();

 private:
  struct Connection {
    int fd = -1;
    std::string in;   // 收到但还没处理完的字节（可能有半条命令）
    std::string out;  // 待发送的响应
    bool want_close = false;  // 发完剩余响应后关闭
  };

  void AcceptAll();
  void HandleReadable(Connection& conn);
  void ProcessCommands(Connection& conn);
  void FlushOutput(Connection& conn);
  void UpdateInterest(Connection& conn);
  void CloseConnection(int fd);

  DB* db_;
  uint16_t port_ = 0;
  int listen_fd_ = -1;
  int epoll_fd_ = -1;
  int wake_fd_ = -1;  // eventfd：Stop() 往里写一个数，把 epoll_wait 叫醒
  std::atomic<bool> stopping_{false};
  std::unordered_map<int, Connection> conns_;
};

}  // namespace kv
