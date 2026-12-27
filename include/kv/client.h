// client.h —— 协议客户端（阻塞式），供命令行工具和测试使用
//
// TCP read 可能返回半行或多行，接收缓冲保留尚未消费的字节。
// 单行响应以换行符结束，SCAN 还需识别 END 或错误行。
#pragma once

#include <cstdint>
#include <string>

namespace kv {

class Client {
 public:
  // 连接 host:port（host 为 IPv4 地址），失败抛 IOError
  Client(const std::string& host, uint16_t port);
  ~Client();
  Client(const Client&) = delete;
  Client& operator=(const Client&) = delete;

  // 发送一行命令（不含换行），返回完整响应（含换行）。连接断开抛 IOError
  std::string Command(const std::string& line);

  // 底层操作：原样发送字节、读一行（不含 '\n'）。测试"粘包/拆包"时用
  void SendRaw(const std::string& bytes);
  std::string ReadLine();

 private:
  int fd_ = -1;
  std::string buffer_;  // 已收到但还没被 ReadLine 取走的字节
};

}  // namespace kv
