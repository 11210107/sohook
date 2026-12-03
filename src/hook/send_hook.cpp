//
// Created by user_wangzhen on 2026/5/11.
//
#include "dobby.h"
#include "utils/logger.h"
#include <jni.h>
#include <thread>
#include <chrono>
#include <vector>
#include "hook/send_hook.h"
#include <unistd.h>
#include "utils/address_utils.h"
#include "utils/file_utils.h"
#include "send/message_sender.h"
#include "utils/vtable_helper.h"
#include "runtime/main_thread_executor.h"
#include "offset.h"
#include "native/conv_service.h"
#include "message/message_pb.h"
#include "media/cdn_cache.h"
#include "media/cdn_url_exchange.h"
#include "types/emotion_send.h"
#include "types/image_send.h"
#include "types/raw_pb_send.h"
#include "types/voice_send.h"
#include "types/forward_send.h"
#include "types/finder_send.h"
#include "types/miniprogram_send.h"
#include "types/db_message_send.h"
#include "types/link_send.h"
#include "types/video_send.h"

// 1.定义原函数指针，用户 Hook 之后调用原逻辑
typedef void (*NativeSendFunc)(JNIEnv *env, jobject thiz, jlong handle, jobject conv, jobject msg, jobject cb);

NativeSendFunc orig_nativeSend = nullptr;
// 2.定义全局变量保存关键句柄
jlong g_wework_handle = 0;
// 保存 conv/thiz 全局引用
jobject g_conv = nullptr;
jobject g_thiz = nullptr;

void checkConvService(jlong handle) {
    uintptr_t my_conv_service = getConversationService();
    static auto unwrapNativeHandle = (uintptr_t (*)(uintptr_t)) get_absolute_address(
        "libwework_framework.so", OFFSET_UNWRAP_NATIVE_HANDLE);
    if (unwrapNativeHandle) {
        uintptr_t v10 = unwrapNativeHandle((uintptr_t) handle);
        uintptr_t v11 = CallVMethodByOffset(v10, OFFSET_SERVICE_MANAGER);
        uintptr_t intercept_service = CallVMethodByOffset(v11, OFFSET_CONV_SERVICE);
        // 3. 打印对比结果
        LOGD("checkConvService [对比测试] MyCreatedService: %p InterceptService: %p", (void*)my_conv_service,
             (void*)intercept_service);
        if (my_conv_service == intercept_service) {
            LOGD("checkConvService [结论] 指针完全一致！getConversationService 逻辑正确。");
        } else {
            LOGE("checkConvService [结论] 指针不一致！请检查偏移量或单例获取路径。");
        }
    }
}

// 3.拦截函数
void my_nativeSend(JNIEnv *env, jobject thiz, jlong handle, jobject conv, jobject msg, jobject cb) {
    LOGD(">>>> 拦截成功！当前消息 Handle: %lld <<<<", static_cast<long long>(handle));
    // 2. 验证：如果 conv 和 msg 不为空，说明参数对齐了
    if (conv != nullptr && msg != nullptr) {
        checkConvService(handle);
        // bool sendResult = hardcore_send_image_message();
        auto on_progress = [](int64_t current, int64_t total, uint64_t msg_lid) {
            double pct = total > 0 ? ((double) current / total) * 100.0 : 0.0;
            LOGD("[on_progress] 📈 正在上传，当前消息 localId: %lu | 进度: %.2f%% (%ld/%ld)", msg_lid, pct, current, total);
        };
        auto on_result = [](int code, uint64_t msg_lid) {
            if (code == 0) {
                LOGD("[on_result] 🎉 发送成功！ | 消息 localId: %lu", msg_lid);
            } else {
                LOGE("[on_result] ❌ 底层投递失败，错误码: %d", code);
            }
        };
        /*
         ** 发送图片测试消息
        std::vector<uint64_t> id_list = {
            7881299599906412ULL,
            7881301969920617ULL,
            7881303349316267ULL,
            // ... 后面有多少加多少
        };
        // 方案1：同一张图 N 个联系人只上传一次 CDN——
        // 首个联系人正常发送(上传一次)，其余用捕获的 fileid/aes_key/md5 构建复用模型直发
        const std::string image_path = "/storage/emulated/0/test.jpg";
        send_image_to_contacts(image_path, id_list, on_progress, on_result);
        */
        /**
         *  发送表情消息*/
        // 图片→表情全链路（文件驱动，一次性 emoji.req）：上传→换URL→组 contentType=29 content PB→群发。
        bool result_emotion = try_send_emotion_from_files(on_progress, on_result);
        LOGD("try_send_emotion_from_files result:%d", result_emotion);
        // 发送视频类型消息（文件驱动 video.req：video/preview/receivers）
        // video.req 不存在 = 该类型未启用；样例见仓库 configs/video.req
        const bool result_video = try_send_video_from_files(on_progress, on_result);
        LOGD("try_send_video_from_files result:%d", result_video);
        // 参数直传（不走配置文件时的等价调用，样例）：
        // send_video_to_contacts(
        //     "/storage/emulated/0/Android/data/com.tencent.wework/files/DCIM/temp/"
        //     "tempVideo/CustomCameraVideo.mp4",
        //     {7881299599906412ULL, 7881301969920617ULL});
        // 发送图文链接类型消息（文件驱动 link.req：url/image_url/title/description/receivers）
        // link.req 不存在 = 该类型未启用；样例见仓库 configs/link.req
        const bool result_link = try_send_link_from_files(on_progress, on_result);
        LOGD("try_send_link_from_files result:%d", result_link);
        // 参数直传（不走配置文件时的等价调用，样例）：
        // send_link_to_contacts(
        //     "https://mp.weixin.qq.com/s?__biz=MjM5NzAwMzU0MA==&mid=2247648593&idx=1&sn=...",
        //     "https://wework.qpic.cn/wwpic3az/245880_Wh3EWEkAS3-tgTO_1792668603/0",
        //     "“1999年那一幕，正在重演”",
        //     {7881299599906412ULL, 7881301969920617ULL}, "", on_progress, on_result);
        // 发送语音类型消息（文件驱动 content.bin + receivers.txt，一次性触发）
        // content.bin 装的是 content PB（样例 configs/voice_content.bin），外层
        // Message 由 generate_wwmessage_pb 现组；content_type 在此外传：
        // 16 = CDN 语音类型（复用免上传），21/50 等同族类型改这里即可
        bool result_voice = try_send_voice_from_files(16, on_progress, on_result);
        LOGD("try_send_voice_from_files result:%d", result_voice);
        // 发送聊天记录类型消息（文件驱动 forward_content.bin + receivers.txt，一次性触发）
        // 同 voice：文件装 content PB（样例 configs/forward_content.bin），外层
        // Message 由 generate_wwmessage_pb 现组；content_type 在此外传：
        // 4 = 聊天记录/合并转发（实证 configs/forward_message.bin 外层 Tag7=4）
        bool result_forward = try_send_forward_from_files(4, on_progress, on_result);
        LOGD("try_send_forward_from_files result:%d", result_forward);
        // 发送视频号类型消息（文件驱动 finder_content.bin + receivers.txt，一次性触发）
        // 同上：文件装 content PB（样例 configs/finder_content.bin，字段配方
        // 1/2/3/4/153，含 link_send 拼不出的 153 feed 子结构）；content_type 外传：
        // 13 = HyperLinkMessage，视频号分享卡是它的一种实例（与上面 link.req 通道
        // 同类型、不同触发文件，两者都在时一次触发各发一份）
        bool result_finder = try_send_finder_from_files(13, on_progress, on_result);
        LOGD("try_send_finder_from_files result:%d", result_finder);
        // 发送小程序类型消息（文件驱动 miniprogram_content.bin + receivers.txt，一次性触发）
        // 同上：文件装 content PB（样例 configs/miniprogram_content.bin，顶层唯一
        // Tag107 卡片子消息：gh账号/appid/页面路径/封面/标题/票据）；content_type 外传：
        // 78 = 小程序（实证 message/raw_pb.cpp 记载的 pb_miniprogram.hex 外层 Tag7=78）
        bool result_mini = try_send_miniprogram_from_files(78, on_progress, on_result);
        LOGD("try_send_miniprogram_from_files result:%d", result_mini);

        if (!try_send_raw_pb_from_files(on_progress, on_result)) {
            std::vector<uint64_t> id_list = {
                7881299599906412ULL,
                // 7881301969920617ULL,
                // 7881303349316267ULL,
                // ... 后面有多少加多少
            };
            // 发送数据库PB数据 小程序类型
            // send_wwmessage_from_db(id_list, on_progress, on_result); // ← DB 三字段直发

            // 3. 遍历发射
            for (uint64_t cid: id_list) {
                // 发送文本消息
                // send_model_message(cid,MSG_TYPE_TEXT, generate_text_message_pb("a message created by SoHook call native funcation"),on_progress,on_result);
                // 💡 逆向避坑小贴士：
                // 虽然我们做好了完美的引用计数管理，但在大批量（几十个甚至上百个群发）时，
                // 建议加上 50-100ms 的轻微延时，给企微底层的 TaskQueue 和网络线程让出缓冲时间。
                usleep(50000); // 50毫秒休眠

                // 发送图片消息
                uint64_t image_size = 0;
                uint32_t file_width = 0;
                uint32_t file_height = 0;
                const std::string path = "/storage/emulated/0/test.jpg";
                // 智能解析图片物理信息（仅在图片模式下跑，不污染文本模式）
                if (!get_image_info(path, image_size, file_width, file_height)) {
                    LOGE("[-] 解析本地图片参数失败，路径: %s", path.c_str());
                }
                uint32_t thumb_w = file_width * 3 / 4;
                uint32_t thumb_h = file_height * 3 / 4;
                // 发送图片消息
                // send_model_message(cid, MSG_TYPE_IMAGE,
                //                    generate_image_message_pb(path, file_width, file_height, image_size, false, "", "",
                //                                              file_width * 3 / 4, file_height * 3 / 4), on_progress,
                //                    on_result);
                // 发送文件
                const std::string file_path = "content://com.wxsdk.app.share/test.pdf";

                // std::string sandbox_path = resolve_content_uri_to_local(env, file_path);
                // LOGI("[my_nativeSend] 企业微信沙盒路径: %s", sandbox_path.c_str());
                // uint64_t file_size = get_file_size(sandbox_path);
                // send_model_message(cid,MSG_TYPE_FILE, generate_file_message_pb(sandbox_path,file_size),on_progress,on_result);
            }
        }
    }
    // 第一次拦截时，保存环境副本
    if (g_conv == nullptr) {
        g_conv = env->NewGlobalRef(conv);
        g_thiz = env->NewGlobalRef(thiz);
    }
    // 保存句柄供后续自动化使用
    g_wework_handle = handle;
    // 调用原函数，确保用户手动发送功能正常
    if (orig_nativeSend) {
        orig_nativeSend(env, thiz, handle, conv, msg, cb);
    }
}


// 4.初始化
void init_send_hook() {
    std::thread([]() {
        LOGD("Hook Thread Started: Monitoring maps...");
        uintptr_t base_addr = 0;
        // 轮询等待，直到在 maps 中看到该库
        int loop_count = 0;
        while (true) {
            loop_count++;
            base_addr = get_module_base("libwework_framework.so");
            if (base_addr != 0) {
                break;
            }
            // 每 5 秒打一次日志，确认子线程依然活跃
            if (loop_count % 10 == 0) {
                LOGD("[HookThread] Still searching for libwework_framework.so...");
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(500));
        }

        LOGD("Found libwework_framework.so in maps at: %lx", base_addr);
        // 使用你 IDA 里的偏移量
        void *target_addr = (void *) (base_addr + OFFSET_NATIVE_MSG_SEND);
        LOGD("Final Hook Address: %p", target_addr);
        int ret = DobbyHook(target_addr, (dobby_dummy_func_t) my_nativeSend, (dobby_dummy_func_t *) &orig_nativeSend);
        if (ret == 0) {
            LOGD(">>>> Dobby Hook Success! <<<<");
        } else {
            LOGE("Dobby Hook Failed!");
        }
        init_cdn_capture_hooks(base_addr); // CDN 结果捕获（方案1：fileid 免上传）
        // MainThreadExecutor::getInstance().post([]() {
        //     // 此处已经是纯正的 Android 主线程环境
        //     LOGI("Main Thread Executor Task Executed!");
        //
        // });
    }).detach();
}
