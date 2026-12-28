// types.h —— 全引擎共用的小类型
//
// 对应组件：LevelDB db/dbformat.h 里的 ValueType。
// 删除写入墓碑，读路径遇到墓碑立即停止，避免返回更深层的旧值。
#pragma once

#include <cstdint>

namespace kv {

// 一条记录的类型。数值会写进 WAL 和 SSTable，所以一旦确定不能再改。
enum class ValueType : uint8_t {
  kDeletion = 0,  // 墓碑
  kValue = 1,
};

// 在某一层（MemTable / 某个 SSTable）里查一个键的结果。
// 需要三态而不是 bool：kDeleted 表示"确定被删了，不要再往更老的数据里找"，
// 而 kNotFound 表示"这一层不知道，继续往下查"。
enum class LookupResult {
  kFound,
  kDeleted,
  kNotFound,
};

}  // namespace kv
