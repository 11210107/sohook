//
// voice_send.cpp — 语音消息群发（content PB 文件驱动 + 外层包装）
//
// 编排模板 = types/raw_pb_send.cpp，差异两处：
//   1) 输入只有一种二进制文件 content.bin（无 pb.hex/pb.bin 双格式并存判定，
//      无 #keep-all 注释通道）；
//   2) 文件装的是【content PB】而非完整 Message PB，故不做 sanitize（没有身份
//      字段可剥），改为外层 generate_wwmessage_pb(content_type, content) 现包装，
//      content_type 由调用方外传。
//
// 落位：src/types/voice_send.{h,cpp}
//
#include "types/voice_send.h"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <thread>
#include <unistd.h>
#include <sys/syscall.h>

#include "utils/logger.h"
#include "runtime/main_thread_executor.h"
#include "send/message_sender.h"
#include "message/message_pb.h"
#include "message/raw_pb.h"
#include "utils/file_utils.h"
#include "config/receivers.h"

// 配置目录与 pb.bin / link.req 同一处；可被宿主单测覆写，Android 构建走默认值
#ifndef VOICE_CONFIG_DIR
#define VOICE_CONFIG_DIR "/storage/emulated/0/Android/data/com.tencent.wework/cache"
#endif

namespace {

// 当前线程 ID：Android/Linux 用 SYS_gettid；宿主单测(macOS) 用 thread_selfid
// （link_send.cpp 同款拷贝，本模块不依赖其内部符号）
pid_t current_tid() {
#if defined(__APPLE__)
    return static_cast<pid_t>(syscall(SYS_thread_selfid));
#else
    return syscall(SYS_gettid);
#endif
}

// 主线程判定：Linux/Android 主线程 gettid == getpid；macOS 的 selfid 与 pid
// 不同号，宿主单测环境直接放行（该护栏仅对 Android 目标有意义）
bool is_main_thread() {
#if defined(__APPLE__)
    return true;
#else
    return syscall(SYS_gettid) == getpid();
#endif
}

constexpr const char *kVoiceContentPath     = VOICE_CONFIG_DIR "/content.bin";
constexpr const char *kVoiceContentSentPath = VOICE_CONFIG_DIR "/content.bin.sent";
constexpr const char *kReceiversPath        = VOICE_CONFIG_DIR "/receivers.txt";

} // namespace

bool send_voice_content_to_contacts(const std::vector<uint8_t> &content_pb,
                                    int content_type,
                                    const std::vector<uint64_t> &receiver_conv_ids,
                                    std::function<void(int64_t, int64_t, uint64_t)> onProgress,
                                    std::function<void(int, uint64_t)> onResult) {
    if (content_pb.empty() || receiver_conv_ids.empty()) {
        LOGE("[voice] content PB 为空或接收者为空（content=%zu 字节, 接收者=%zu 个），本轮不发送",
             content_pb.size(), receiver_conv_ids.size());
        return false;
    }

    // 主线程护栏：MainThreadExecutor::initialize() 绑定【当前线程】的 Looper，
    // 必须由主线程调（image_broadcast v3.1-3 / raw_pb 同款判据）
    if (!is_main_thread()) {
        LOGE("[voice] 调用线程不是主线程(tid=%d, pid=%d)，中止群发", current_tid(), getpid());
        return false;
    }

    // 外层包装：只填 Tag7(content_type) + Tag10(content)，出站模型天然自包含
    // （语音无本地文件字节 → 不进上传子树，fileid 票据直接续期）
    const std::vector<uint8_t> pb = generate_wwmessage_pb(content_type, content_pb);
    if (pb.empty()) {
        LOGE("[voice] 出站模型 PB 序列化失败（generate_wwmessage_pb 返回空），本轮不发送");
        return false;
    }

    static bool s_main_executor_ok = false;
    if (!s_main_executor_ok) {
        s_main_executor_ok = MainThreadExecutor::getInstance().initialize();
    }

    // 版本横幅：部署核对就认这一行
    LOGI("[voice] active: 语音 content 群发 content_type=%d content=%zu 字节 出站 PB=%zu 字节 "
         "接收者=%zu executor=%s",
         content_type, content_pb.size(), pb.size(), receiver_conv_ids.size(),
         s_main_executor_ok ? "ok" : "FAIL");
    if (!s_main_executor_ok) {
        // v3.1-2 教训：绝不回退到编排线程直发（v2 死亡路径）
        LOGE("[voice] executor 初始化失败，中止本次群发（用户经 orig_nativeSend 的消息不受影响）");
        return false;
    }

    // 编排线程：只做节流；每次真正的 send_model_message 投递到主线程执行。
    // 发送任务捕获全部按值（含整份 PB 拷贝），自包含、与编排线程无共享状态。
    std::thread([pb, receiver_conv_ids, content_type, onProgress, onResult]() {
        for (size_t i = 0; i < receiver_conv_ids.size(); i++) {
            usleep(50000); // 群发节流：给企微底层 TaskQueue/网络线程让出缓冲（沿用原经验值）

            const uint64_t rid = receiver_conv_ids[i];
            auto send_task = [pb, rid, content_type, onProgress, onResult,
                              seq = i + 1, total = receiver_conv_ids.size()]() {
                // 执行线程自证（tid 应等于进程 pid = 主线程）
                LOGD("[voice] 发送任务#%zu/%zu 开始 tid=%d (conv=%llu)",
                     seq, total, current_tid(), static_cast<unsigned long long>(rid));
                // msg_type 参数为死代码（README §11：模型 PB 经 ParseFromMem 全权
                // 解析），传 content_type 仅为日志可读
                send_model_message(rid, content_type, pb, onProgress, onResult);
                LOGD("[voice] 发送任务#%zu/%zu 已返回", seq, total);
            };
            MainThreadExecutor::getInstance().post(std::move(send_task));
        }
        LOGI("[voice] 群发完成: 接收者=%zu 个", receiver_conv_ids.size());
    }).detach();
    return true;
}

bool try_send_voice_from_files(int content_type,
                               std::function<void(int64_t, int64_t, uint64_t)> onProgress,
                               std::function<void(int, uint64_t)> onResult) {
    if (::access(kVoiceContentPath, R_OK) != 0) {
        LOGE("[voice] content.bin 不存在，语音模式未启用: %s", kVoiceContentPath);
        return false; // 配置文件不存在 = 本类型未启用，调用方走原逻辑
    }

    // 输入文件存在：本次触发即由语音链路接管——即使后续失败也不回落其他发送
    // 路径（防同触发双发），失败原因全部写进日志，文件保留待修
    const std::vector<uint8_t> content_pb = read_binary_file(kVoiceContentPath);
    if (content_pb.empty()) {
        LOGE("[voice] content.bin 为空或读取失败: %s", kVoiceContentPath);
        return true;
    }

    // content PB 不做 sanitize（文件里只有消息体，无原消息身份字段），但必须
    // 过 wire 完整性校验——长度越界=捕获流被截断，绝不把残缺 PB 送进发送管线
    if (!rawpb::validate_message_pb(content_pb)) {
        LOGE("[voice] content.bin wire 校验失败（PB 残缺/截断，%zu 字节），本次不发送",
             content_pb.size());
        return true;
    }

    const std::string recv_text = read_text_file(kReceiversPath);
    if (recv_text.empty()) {
        LOGE("[voice] receivers.txt 不存在或为空: %s", kReceiversPath);
        return true;
    }
    std::vector<uint64_t> receivers;
    if (!parse_receivers(recv_text, receivers) || receivers.empty()) {
        LOGE("[voice] receivers.txt 无合法会话 ID，本次不发送");
        return true;
    }

    LOGI("[voice] 装载完成: content PB %zu 字节（来源 %s）content_type=%d 接收者=%zu 个",
         content_pb.size(), kVoiceContentPath, content_type, receivers.size());

    // 一次性触发：受理成功才把来源文件改名，防手动连发导致重复群发；
    // 失败仅告警不阻断
    if (!send_voice_content_to_contacts(content_pb, content_type, receivers,
                                        std::move(onProgress), std::move(onResult))) {
        LOGE("[voice] 群发编排未受理（原因见上方 [voice] 日志），%s 保留待修", kVoiceContentPath);
        return true;
    }
    if (std::rename(kVoiceContentPath, kVoiceContentSentPath) != 0) {
        LOGW("[voice] %s 改名失败(%s)——下次触发会再发一轮，注意手动删除",
             kVoiceContentPath, std::strerror(errno));
    }
    return true;
}
