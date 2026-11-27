//
// Created by user_wangzhen on 2026/5/20.
//

#ifndef SOHOOK_PROTOCOL_UTILS_H
#define SOHOOK_PROTOCOL_UTILS_H
#include <string>
#include <vector>

std::string generate_conversation_proto(uint64_t conversation_id);

std::vector<uint8_t> generate_image_message_proto(
    const std::string &file_name,
    const std::string &orig_path,
    uint64_t file_size,
    uint32_t width, uint32_t height,
    uint32_t thumb_w, uint32_t thumb_h,
    const std::string &thumb_path = "",
    const std::string &mid_path = ""
);

std::vector<uint8_t> generate_text_message_proto(const std::string &text_content);

/**
 * 序列化 WeCom native 侧任意 protobuf 对象（MessageLite 派生实例，如 pb::Message impl）
 * 底层对应 OFFSET_PB_SERIALIZE (0x6DFC0D8) = MessageLite::SerializeAsString。
 * 注意真实签名为 std::string SerializeAsString() const——返回值经 X8 (sret) 带回，
 * 因此必须按“返回 std::string 的单参函数”类型调用，不能用双参 C 写法。
 * 对外按项目约定返回 vector<uint8_t>（PB 流默认载体）。
 */
std::vector<uint8_t> serialize_native_pb(const void *native_pb_obj);

/** 便捷封装：model::Message 句柄 → +OFFSET_HANDLE_IMPL 解出 impl 后序列化 */
std::vector<uint8_t> serialize_message_pb(const void *msg_handle);

void dump_protobuf_hex(const std::vector<uint8_t> &data);
#endif //SOHOOK_PROTOCOL_UTILS_H
