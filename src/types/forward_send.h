//
// forward_send.h — 聊天记录/合并转发消息群发（content PB 文件驱动 + 外层包装）
//
// 模板 = types/voice_send.h（同一文件驱动骨架，仅类型与样例文件不同）：
// 吃【content PB】而非完整 Message PB——文件里只有消息体（转发记录本身），外层
// Message 由 generate_wwmessage_pb(content_type, content) 现组，天然不含原消息
// 身份，故不做 sanitize，只校验 wire 完整性。
//
// 数据流：
//   my_nativeSend 触发(主线程)
//     └─ try_send_forward_from_files(content_type, ...)
//          ├─ <cache>/forward_content.bin 不存在 → 返回 false，调用方走原逻辑
//          ├─ 读 forward_content.bin（原始二进制 content PB，如仓库
//          │   configs/forward_content.bin 直接 adb push）+ receivers.txt
//          ├─ rawpb::validate_message_pb 仅做 wire 残缺校验（不改字段）
//          ├─ rename 装载来源 → forward_content.bin.sent（一次性触发防重）
//          └─ send_forward_content_to_contacts
//               ├─ [主线程] generate_wwmessage_pb(content_type, content_pb)
//               ├─ [主线程] MainThreadExecutor.initialize()（一次）+ 主线程护栏
//               └─ [后台线程] 编排循环：节流 50ms/条
//                    └─ post→[主线程] send_model_message(conv, content_type, pb)
//
// 为什么这里不剥身份（与 raw_pb_send 的出站清洗相反）：聊天记录 content 内层
// 嵌套的每条原消息都带自己的 id/sender/时间，那是【展示载荷】——转发记录的
// 语义就是"把这些消息原样给对方看"，剥了记录就空了。需要剥的是【外层】身份
// （谁发的、哪条会话、seq/state），而外层由 generate_wwmessage_pb 只填
// Tag7+Tag10 现组，天然干净。
//
// content_type 由调用方外传（本模块不猜类型）：聊天记录 = 4（实证：
// configs/forward_message.bin 外层 Tag7 varint = 4，其内层 Tag10 即本文件
// 该装的 content PB 形态）。
//
// 注意（样例自带坑）：configs/forward_content.bin 的记录里含一条视频消息，
// 其 url 是捕获机的本地路径（/storage/emulated/0/DCIM/WeixinWork/mmexport….mp4）。
// 换机/删文件后重发，该内层媒体可能进原生上传子树而失败——记录本身仍投递，
// 要干净样本请重新捕获或改 PB 后 push。
//
// 线程模型与 voice_send / raw_pb_send / link_send 完全一致：发送原语主线程亲和，
// 编排留 detached 后台线程，每次 send_model_message 经 MainThreadExecutor 投递主线程。
//
// 落位：src/types/forward_send.{h,cpp}
//
#pragma once
#include <cstdint>
#include <functional>
#include <vector>

// 聊天记录 content PB 群发。content_pb 为消息体内层 PB（转发记录：tag1 记录条目
// 嵌套 Message，含标题/发送人名/每条子消息，见 configs/forward_content.bin 样例）。
// 外层由本函数 generate_wwmessage_pb 包装后立即返回，实际发送逐条投递到主线程
// 异步执行。返回 true = 已受理（组包成功、群发已编排）；false = 参数/序列化失败。
bool send_forward_content_to_contacts(const std::vector<uint8_t> &content_pb,
                                      int content_type,
                                      const std::vector<uint64_t> &receiver_conv_ids,
                                      std::function<void(int64_t, int64_t, uint64_t)> onProgress = {},
                                      std::function<void(int, uint64_t)> onResult = {});

// 便捷入口：设备存储配置驱动（无需改代码重编译即可换记录内容 / 换接收人）。
//   <cache>/forward_content.bin —— 原始二进制 content PB（只此一种输入格式，无
//                                 hex 通道、无注释通道；要手改内容请先改 PB 再
//                                 push）。推送样例：
//                                 adb push configs/forward_content.bin \
//                                   /storage/emulated/0/Android/data/com.tencent.wework/cache/forward_content.bin
//   <cache>/receivers.txt       —— 会话 ID 列表（'#' 注释，空白/逗号/分号分隔的 uint64）
// 文件名刻意与语音的 content.bin 分开：两通道共用一个文件的话，一次触发会把
// 两份不同内容先后群发出去。
// 返回 true = forward_content.bin 存在、本次触发已由本模块接管（即使后续校验失败
// 也不回落其他发送路径，防止同触发双发）；false = 文件不存在，调用方走原逻辑。
// 装载成功后来源改名 forward_content.bin.sent（一次性触发防重发；改名失败仅告警）。
bool try_send_forward_from_files(int content_type,
                                 std::function<void(int64_t, int64_t, uint64_t)> onProgress = {},
                                 std::function<void(int, uint64_t)> onResult = {});
