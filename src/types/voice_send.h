//
// voice_send.h — 语音消息群发（content PB 文件驱动 + 外层包装）
//
// 与 raw_pb_send 的分工：raw 通道吃【完整 Message PB】（需 sanitize 剥身份
// 字段），本通道吃【content PB】——文件里只有消息体（语音的 fileid/文件名/
// size/时长/aeskey/md5），外层 Message 由 generate_wwmessage_pb(content_type,
// content) 现组，天然不含原消息身份，故无需清洗，只校验 wire 完整性。
//
// 数据流：
//   my_nativeSend 触发(主线程)
//     └─ try_send_voice_from_files(content_type, ...)
//          ├─ <cache>/content.bin 不存在 → 返回 false，调用方走原逻辑
//          ├─ 读 content.bin（原始二进制 content PB，如仓库 configs/voice_content.bin
//          │   直接 adb push）+ receivers.txt
//          ├─ rawpb::validate_message_pb 仅做 wire 残缺校验（不改字段）
//          ├─ rename 装载来源 → content.bin.sent（一次性触发防重）
//          └─ send_voice_content_to_contacts
//               ├─ [主线程] generate_wwmessage_pb(content_type, content_pb)
//               ├─ [主线程] MainThreadExecutor.initialize()（一次）+ 主线程护栏
//               └─ [后台线程] 编排循环：节流 50ms/条
//                    └─ post→[主线程] send_model_message(conv, content_type, pb)
//
// content_type 由调用方外传（本模块不猜类型）：语音走 CDN 复用需 16——wire 型
// 9 只在带本地路径的首发被 sub_5104AE8 归一化成 16，无路径的复用模型不归一化，
// 9 过不了 sub_5104AB4 的 CDN 门槛 {13,14,15,16,17,23,29,78}（详见
// message_pb.cpp generate_voice_reuse_pb 注释）。
//
// 线程模型与 raw_pb_send / link_send 完全一致：发送原语主线程亲和，编排留
// detached 后台线程，每次 send_model_message 经 MainThreadExecutor 投递主线程。
//
// 落位：src/types/voice_send.{h,cpp}
//
#pragma once
#include <cstdint>
#include <functional>
#include <vector>

// 语音 content PB 群发。content_pb 为消息体内层 PB（VoiceMessage 形态：
// tag1 CDN url / tag2 文件名 / tag4 size / tag7 时长 / tag8 aes_key / tag10 md5，
// 见 configs/voice_content.bin 样例）。外层由本函数 generate_wwmessage_pb
// 包装后立即返回，实际发送逐条投递到主线程异步执行。
// 返回 true = 已受理（组包成功、群发已编排）；false = 参数/序列化失败。
bool send_voice_content_to_contacts(const std::vector<uint8_t> &content_pb,
                                    int content_type,
                                    const std::vector<uint64_t> &receiver_conv_ids,
                                    std::function<void(int64_t, int64_t, uint64_t)> onProgress = {},
                                    std::function<void(int, uint64_t)> onResult = {});

// 便捷入口：设备存储配置驱动（无需改代码重编译即可换语音内容 / 换接收人）。
//   <cache>/content.bin     —— 原始二进制 content PB（只此一种输入格式，无 hex
//                              通道、无注释通道；要手改内容请先改 PB 再 push），
//                              推送样例：
//                              adb push configs/voice_content.bin \
//                                /storage/emulated/0/Android/data/com.tencent.wework/cache/content.bin
//   <cache>/receivers.txt   —— 会话 ID 列表（'#' 注释，空白/逗号/分号分隔的 uint64）
// 返回 true = content.bin 存在、本次触发已由本模块接管（即使后续校验失败也不
// 回落其他发送路径，防止同触发双发）；false = 文件不存在，调用方走原逻辑。
// 装载成功后来源改名 content.bin.sent（一次性触发防重发；改名失败仅告警）。
bool try_send_voice_from_files(int content_type,
                               std::function<void(int64_t, int64_t, uint64_t)> onProgress = {},
                               std::function<void(int, uint64_t)> onResult = {});
