//
// finder_send.h — 视频号分享卡群发（content PB 文件驱动 + 外层包装）
//
// 模板 = types/voice_send.h / forward_send.h（同一文件驱动骨架，仅类型、样例文件、
// content 配方不同）：吃【content PB】而非完整 Message PB，外层由
// generate_wwmessage_pb(content_type, content) 现组，故不 sanitize，只校验 wire 完整性。
//
// 数据流：
//   my_nativeSend 触发(主线程)
//     └─ try_send_finder_from_files(content_type, ...)
//          ├─ <cache>/finder_content.bin 不存在 → 返回 false，调用方走原逻辑
//          ├─ 读 finder_content.bin（原始二进制 content PB，如仓库
//          │   configs/finder_content.bin 直接 adb push）+ receivers.txt
//          ├─ rawpb::validate_message_pb 仅做 wire 残缺校验（不改字段）
//          ├─ rename 装载来源 → finder_content.bin.sent（一次性触发防重）
//          └─ send_finder_content_to_contacts
//               ├─ [主线程] generate_wwmessage_pb(content_type, content_pb)
//               ├─ [主线程] MainThreadExecutor.initialize()（一次）+ 主线程护栏
//               └─ [后台线程] 编排循环：节流 50ms/条
//                    └─ post→[主线程] send_model_message(conv, content_type, pb)
//
// content_type = 13 由调用方外传（本模块不猜类型）。13 = HyperLinkMessage
// （sub_FCFC84 case 13 日志串 + 外层 38 0d 实证），视频号分享卡是它的一种实例：
// 与 types/link_send 同为 13，差别全在 content PB 的字段配方——
//   link_send   ：手填 url/封面/标题/描述 → build_link_content_pb（最小集 1,2,3,4）
//   finder_send ：现成捕获 content（1856B 样例顶层字段实证）
//                 1 页面url(channels.weixin.qq.com/finder-preview/…?eid=…&token=…)
//                 2 媒体url(finder.video.qq.com/…/stodownload?encfilekey=…)
//                 3 标题   4 来源名   153 feed 子消息(1048B，含类型/媒体url/头像/
//                 昵称/摘要/发布时间等，见 message/raw_pb.cpp 头部逐字段记录)
// 153 这一坨是 App 侧 feed 结构，手填参数拼不出来 → 独立文件通道。
// 内容自包含（纯 URL，无本地文件字节）→ 不进上传子树，接收端自行下载渲染
// （与 raw_pb 通道的视频号重放同判据）。
//
// 时效坑（这份样例的硬约束）：url 里的 eid / encfilekey / token 都是服务端
// 签发的临时票据，过期后消息仍投递成功、但对方点开是空白或报错。捕获后尽快用；
// 长期群发需重新捕获或换新鲜 url（改 PB 后重新 push）。
//
// 线程模型与 voice_send / forward_send / raw_pb_send 一致：发送原语主线程亲和，
// 编排留 detached 后台线程，每次 send_model_message 经 MainThreadExecutor 投递主线程。
//
// 落位：src/types/finder_send.{h,cpp}
//
#pragma once
#include <cstdint>
#include <functional>
#include <vector>

// 视频号 content PB 群发。content_pb 为消息体内层 PB（HyperLinkMessage 形态：
// tag1 页面url / tag2 媒体url / tag3 标题 / tag4 来源名 / tag153 feed，
// 见 configs/finder_content.bin 样例）。外层由本函数 generate_wwmessage_pb 包装后
// 立即返回，实际发送逐条投递到主线程异步执行。
// 返回 true = 已受理（组包成功、群发已编排）；false = 参数/序列化失败。
bool send_finder_content_to_contacts(const std::vector<uint8_t> &content_pb,
                                     int content_type,
                                     const std::vector<uint64_t> &receiver_conv_ids,
                                     std::function<void(int64_t, int64_t, uint64_t)> onProgress = {},
                                     std::function<void(int, uint64_t)> onResult = {});

// 便捷入口：设备存储配置驱动（无需改代码重编译即可换分享卡内容 / 换接收人）。
//   <cache>/finder_content.bin —— 原始二进制 content PB（只此一种输入格式，无 hex
//                                通道、无注释通道；要手改内容请先改 PB 再 push）。
//                                推送样例：
//                                adb push configs/finder_content.bin \
//                                  /storage/emulated/0/Android/data/com.tencent.wework/cache/finder_content.bin
//   <cache>/receivers.txt      —— 会话 ID 列表（'#' 注释，空白/逗号/分号分隔的 uint64）
// 文件名与语音的 content.bin、聊天记录的 forward_content.bin 各自独立：共用一个
// 文件的话，一次触发会把两份不同内容先后群发出去。
// 返回 true = finder_content.bin 存在、本次触发已由本模块接管（即使后续校验失败
// 也不回落其他发送路径，防止同触发双发）；false = 文件不存在，调用方走原逻辑。
// 装载成功后来源改名 finder_content.bin.sent（一次性触发防重发；改名失败仅告警）。
bool try_send_finder_from_files(int content_type,
                                std::function<void(int64_t, int64_t, uint64_t)> onProgress = {},
                                std::function<void(int, uint64_t)> onResult = {});
