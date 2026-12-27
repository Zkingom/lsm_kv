// kv_server —— 启动 TCP 服务
//   用法：kv_server [--bind 127.0.0.1] [--port 6380] [--dir ./kvdata] [--memtable_kb 4096]
//   Ctrl+C（SIGINT）或 SIGTERM 优雅退出。
#include <charconv>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <limits>
#include <stdexcept>
#include <string>

#include "kv/db.h"
#include "kv/server.h"

namespace {

kv::Server* g_server = nullptr;

// 信号处理函数里只能调用异步信号安全的函数；Server::Stop 只做原子写和 write(2)
void HandleSignal(int) {
  if (g_server != nullptr) g_server->Stop();
}

struct Args {
  std::string bind_address = "0.0.0.0";
  uint16_t port = 6380;
  std::string dir = "./kvdata";
  size_t memtable_kb = 4096;
};

template <typename T>
T ParseUnsigned(const char* arg) {
  T result{};
  const char* end = arg + std::strlen(arg);
  auto [ptr, ec] = std::from_chars(arg, end, result);
  if (ec != std::errc() || ptr != end) throw std::invalid_argument("invalid number");
  return result;
}

Args ParseArgs(int argc, char** argv) {
  if (argc % 2 == 0) throw std::invalid_argument("missing option value");
  Args args;
  for (int i = 1; i + 1 < argc; i += 2) {
    std::string flag = argv[i];
    if (flag == "--bind") {
      args.bind_address = argv[i + 1];
    } else if (flag == "--port") {
      args.port = ParseUnsigned<uint16_t>(argv[i + 1]);
    } else if (flag == "--dir") {
      args.dir = argv[i + 1];
    } else if (flag == "--memtable_kb") {
      args.memtable_kb = ParseUnsigned<size_t>(argv[i + 1]);
      if (!args.memtable_kb || args.memtable_kb > (std::numeric_limits<size_t>::max() >> 10)) {
        throw std::invalid_argument("invalid memory threshold");
      }
    } else {
      std::fprintf(stderr, "unknown flag %s\n", argv[i]);
      std::exit(2);
    }
  }
  return args;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    Args args = ParseArgs(argc, argv);
    kv::Options options;
    options.memtable_size = args.memtable_kb << 10;
    auto db = kv::DB::Open(options, args.dir);
    kv::Server server(db.get(), args.port, args.bind_address);
    g_server = &server;
    std::signal(SIGINT, HandleSignal);
    std::signal(SIGTERM, HandleSignal);

    std::printf("kv_server listening on port %u, data dir %s\n", server.port(), args.dir.c_str());
    std::fflush(stdout);
    server.Run();
    g_server = nullptr;
    std::printf("shutting down\n");
  } catch (const std::exception& e) {
    std::fprintf(stderr, "fatal: %s\n", e.what());
    return 1;
  }
  return 0;
}
