//
// miniprogram_send.h — 小程序卡片群发（content PB 文件驱动 + 外层包装）
//
// 模板 = types/voice_send.h / forward_send.h / finder_send.h（同一文件驱动骨架，
// 仅类型、样例文件、content 配方不同）：吃【content PB】而非完整 Message PB，
// 外层由 generate_wwmessage_pb(content_type, content) 现组，故不 sanitize，
// 只校验 wire 完整性。
//
// 数据流：
//   my_nativeSend 触发(主线程)
//     └─ try_send_miniprogram_from_files(content_type, ...)
//          ├─ <cache>/miniprogram_content.bin 不存在 → 返回 false，调用方走原逻辑
//          ├─ 读 miniprogram_content.bin（原始二进制 content PB，如仓库
//          │   configs/miniprogram_content.bin 直接 adb push）+ receivers.txt
//          ├─ rawpb::validate_message_pb 仅做 wire 残缺校验（不改字段）
//          ├─ rename 装载来源 → miniprogram_content.bin.sent（一次性触发防重）
//          └─ send_miniprogram_content_to_contacts
//               ├─ [主线程] generate_wwmessage_pb(content_type, content_pb)
//               ├─ [主线程] MainThreadExecutor.initialize()（一次）+ 主线程护栏
//               └─ [后台线程] 编排循环：节流 50ms/条
//                    └─ post→[主线程] send_model_message(conv, content_type, pb)
//
// content_type = 78 由调用方外传（本模块不猜类型）。实证：message/raw_pb.cpp
// 头部记录的 2026-10-12 捕获流 trace/pb_miniprogram.hex 外层 Tag7=78，其
// content(10){107:{1:gh账号 2:appid 3:页面路径…}} 与本模块样例顶层只有一个
// Tag107 的形态一致——107 即小程序卡片子消息，卡片全部信息都在里面。
//
// 本通道样例的 content 配方（configs/miniprogram_content.bin 1624B 实测 dump）：
//   顶层唯一字段 107(len=1620)，107 内：
//     1  gh账号 "gh_45b306365c3d@app"      2  appid "wx91d27dbf599dff74"
//     3  页面路径 876B (/pages/gold/item/…) 4  varint 2   5  varint 873(路径长度)
//     6  封面图 url 170B (mmbiz.qpic.cn)    7  商品名 "雀巢超启能恩2段850g*1罐"
//     8  描述 66B                          10 小程序名 "京东购物丨点外卖领国补"
//     12 分享票据 300B (30819302… ASN.1 风密文，与语音/转发 content 里那份同族)
//     13/14 各 32B hex token              15 varint 97806
//     21/22 varint 500/400（卡片宽高）     26 varint 1
// 全 URL/文本，无本地文件字节 → 原生管线不进上传子树（raw_pb.cpp 同判据）。
//
// 与 finder_send(13) 的分野：同为"分享卡片"，但 78 是小程序卡（107 子消息 +
// appid/页面路径/分享票据），13 是超链接卡（视频号分享卡即其一种实例），字段
// 配方互不相通，各自独立文件通道；raw_pb.cpp 记载的截断流也正是 78 这一族。
//
// 时效坑（与 finder 同源，且这份更硬）：字段 12/13/14 是服务端签发的分享票据
// 与 token，页面路径 3 里的 query 亦可能带签名参数。过期后卡片照发、对方点开
// 小程序白屏或报"页面不存在"。捕获后尽快用；长期群发需重新捕获（改 PB 再 push）。
//
// 线程模型与 voice_send / forward_send / finder_send / raw_pb_send 一致：发送原语
// 主线程亲和，编排留 detached 后台线程，每次 send_model_message 经
// MainThreadExecutor 投递主线程。
//
// 落位：src/types/miniprogram_send.{h,cpp}
//
#pragma once
#include <cstdint>
#include <functional>
#include <vector>

// 小程序 content PB 群发。content_pb 为消息体内层 PB（顶层 Tag107 卡片子消息，
// 字段配方见文件头注释；样例 configs/miniprogram_content.bin）。外层由本函数
// generate_wwmessage_pb 包装后立即返回，实际发送逐条投递到主线程异步执行。
// 返回 true = 已受理（组包成功、群发已编排）；false = 参数/序列化失败。
bool send_miniprogram_content_to_contacts(const std::vector<uint8_t> &content_pb,
                                          int content_type,
                                          const std::vector<uint64_t> &receiver_conv_ids,
                                          std::function<void(int64_t, int64_t, uint64_t)> onProgress = {},
                                          std::function<void(int, uint64_t)> onResult = {});

// 便捷入口：设备存储配置驱动（无需改代码重编译即可换卡片内容 / 换接收人）。
//   <cache>/miniprogram_content.bin —— 原始二进制 content PB（只此一种输入格式，
//                                无 hex 通道、无注释通道；要手改内容请先改 PB 再
//                                push）。推送样例：
//                                adb push configs/miniprogram_content.bin \
//                                  /storage/emulated/0/Android/data/com.tencent.wework/cache/miniprogram_content.bin
//   <cache>/receivers.txt         —— 会话 ID 列表（'#' 注释，空白/逗号/分号分隔的 uint64）
// 文件名与各通道（content.bin / forward_content.bin / finder_content.bin）各自
// 独立：共用一个文件的话，一次触发会把两份不同内容先后群发出去。
// 返回 true = miniprogram_content.bin 存在、本次触发已由本模块接管（即使后续校验
// 失败也不回落其他发送路径，防止同触发双发）；false = 文件不存在，调用方走原逻辑。
// 装载成功后来源改名 miniprogram_content.bin.sent（一次性触发防重发；改名失败仅告警）。
bool try_send_miniprogram_from_files(int content_type,
                                     std::function<void(int64_t, int64_t, uint64_t)> onProgress = {},
                                     std::function<void(int, uint64_t)> onResult = {});
