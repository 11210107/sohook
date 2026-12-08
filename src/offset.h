//
// Created by user_wangzhen on 2026/7/27.
//

#pragma once

#include <cstdint>

#define OFFSET_JAVA_VM                      (0x92520D8) // java_vm

#define OFFSET_NATIVE_GET_CURRENT_PROFILE   (0x1349A90)  // nativeGetCurrentProfile
#define OFFSET_NATIVE_VID                   (0x1348284) // nativeVid
#define OFFSET_NATIVE_GET_STATE             (0x1348188) // nativeGetState 登录状态
#define OFFSET_NATIVE_MSG_SEND              (0x10E79F8) // 消息发送 nativeSendModelMessage
#define OFFSET_MSG_SEND                     (0x24613B0) // 消息发送
#define OFFSET_UNWRAP_NATIVE_HANDLE         (0xF9D90C)  // currentProfile 解引用
#define OFFSET_MSG_SEND_CB                  (0x6D35F60) // 消息发送闭包回调
#define OFFSET_NATIVE_GET_SERVICE_MANAGER   (0x1348264) // nativeGetServiceManager
#define OFFSET_NATIVE_GET_CONV_SERVICE      (0x13B3068) // nativeGetConversationService
#define OFFSET_ADD_REF                      (0x6D4E100) // 引用增加
#define OFFSET_DEC_REF                      (0x6D4E0E8) // 引用减少
#define OFFSET_CREATE_CONV                  (0x151D6C0) // 创建空会话
#define OFFSET_INIT_PB                      (0x1596B20) // 初始化PB
#define OFFSET_PARSE_FROM_MEM               (0x6DFB758) // 从内存解析
#define OFFSET_SYNC_TO_CONV                 (0x159AAC0) // 同步到会话
#define OFFSET_DESTROY_PB_STRUCT            (0x1597A88) // 销毁PB结构体
#define OFFSET_CREATE_MSG_PTR               (0x151D7F4) // 创建消息指针
#define OFFSET_FIND_CONV_BY_CACHE           (0x50CE9D0) // 根据会话key查找会话
#define OFFSET_GET_PROFILE_MS               (0x23D6F28) // 获取 ProfileManagerService 在ProfileManager_nativeGetCurrentProfile
#define OFFSET_PB_SERIALIZE                 (0x6DFC0D8) // MessageLite::SerializeAsString：native pb 对象→字节流（this走X0，返回 std::string 经 X8/sret 带回）nativeGetPath


// ===== native 句柄对象内存布局（Message/Conversation 同构；版本升级时只需核对此处）=====
#define OFFSET_HANDLE_REF_COUNT             (96)    // uint32 侵入式引用计数器，适配位置在 OFFSET_DEC_REF 方法入参。
#define OFFSET_HANDLE_IMPL                  (120)   // internal_impl 核心指针，适配位置在 OFFSET_CREATE_CONV 方法中，处理operator new(296LL);分配内存

#define OFFSET_CONVERSATION_ID              (200)   // sub_14E7EB8  *(_BYTE *)(a1 + 200) = 0;
#define OFFSET_HANDLE_VTABLE_DTOR           (8)     // vtable 内 deleting destructor 偏移，适配位置在 nativeSendModelMessage方法中，处理delete this;释放内存

#define OFFSET_MSG_LOCAL_ID                 (64)   // msg impl 内 local_id，适配位置在 OFFSET_CREATE_MSG_PTR 方法中
#define OFFSET_IMPL_HAS_BITS                (16)    // msg/conv impl 内 has_bits，适配位置在 OFFSET_CREATE_CONV 方法中
#define OFFSET_CONV_LOCAL_ID                (192)   // conv impl 内 localId，适配位置在 OFFSET_CREATE_CONV 方法中
#define OFFSET_CONV_SERVICE_MAP_HOLDER      (288)   // ConversationService 内会话缓存 map_holder 指针，适配位置在 OFFSET_FIND_CONV_BY_CACHE 方法中


#define OFFSET_MAP_HOLDER_ROOT              (112)   // map_holder 内红黑树根节点，适配位置在 OFFSET_FIND_CONV_BY_CACHE 方法中
#define OFFSET_PROFILE_MANAGER              (24)    // ProfileManager_nativeGetCurrentProfile   v1 = (*(__int64 (__fastcall **)(unsigned __int64))(*(_QWORD *)v0 + 24LL))(v0);

#define OFFSET_CURRENT_PROFILE              (24)    // ProfileManager_nativeGetCurrentProfile   result = (_QWORD *)(*(__int64 (__fastcall **)(__int64))(*(_QWORD *)v1 + 24LL))(v1);

#define OFFSET_SERVICE_MANAGER              (264)   // ConversationService_nativeSendModelMessage
#define OFFSET_CONV_SERVICE                 (40)    // ServiceManager 虚表内获取 ConversationService
#define OFFSET_CONTACT_SERVICE              (96)    // ContactService_nativeIsContactAdded
#define OFFSET_GET_CACHE_CONV               (520)   // ConversationService_nativeGetCacheConversationByKey
#define OFFSET_SEND_MSG_VIRT                (848)   // ConversationService 发送消息虚函数，适配位置在 nativeSendModelMessage 方法中
#define FLAG_CONV_HAS_UNIQUE_ID             (0x20)  // conv impl 内 localId，适配位置在 OFFSET_CREATE_CONV 方法中,OFFSET_CONV_LOCAL_ID的标志开关
#define FLAG_MSG_HAS_UNIQUE_ID              (8)     // OFFSET_CREATE_MSG_PTR 创建消息指针时的标志开关
// ===== CDN 上传结果捕获（方案1：fileid 免上传复用）=====
// CdnUploadTask 虚表 0xA631080：slot2=Start、slot8=OnUploadFinish
// 图片(msgtype=7)走 DoUploadBinWithFtn(0x51130B4) 通道，完成回调不经 sub_5114DC0，
// 必须在两通道共同汇聚点 OnUploadFinish 捕获（a4=fileid票据/a5=aeskey/a6=md5，this+88=本地路径）
#define OFFSET_CDN_UPLOAD_START             (0x2B87DEC) // CdnUploadTask::Start（"CDNLOG Upload Start!"，计数验证用）适配关键"CDNLOG Upload Start! task id: "
#define OFFSET_CDN_ON_UPLOAD_FINISH         (0x2B88B70) // CdnUploadTask::OnUploadFinish（所有上传完成唯一汇聚点）适配关键"CDNLOG Upload Finish! task id: "
#define OFFSET_CHAT_TASK_DISPATCH (0x5106E10)  // sub_5106E10 ChatTask状态机 适配关键"ChatTask DoPrepareUpload state_: "
#define OFFSET_CHECK_CDN_TYPE     (0x5104AB4)  // sub_5104AB4 CheckCdnType 适配关键 ChatTask case 13 sub_5104AB4(msgtype): {13,14,15,16,17,23,29,78} → CDN 通道

// ===== CDN 上传 + 换 URL 通道（ServiceManager → FileService / CollectionBackend）=====
// 原为 cdn_url_exchange.cpp 匿名 namespace 内的局部定义（当时为"免改 offset.h"），
// 现归本文件单点——虚表槽位与函数偏移都是版本相关量，升级时只动这里。
// 虚表槽位（对象 vtable 内的方法位移，非 so 内地址）
#define OFFSET_SVC_MGR_GET_FILE_SERVICE    (48)        // ServiceManager 虚表：GetFileService（0x11EA680 L38-39）nativeCdnUploadFileOnPathSceneAndSubScene
#define OFFSET_FILE_SVC_CDN_UPLOAD_ON_PATH (192)       // FileService 虚表：CdnUploadFileOnPath(请求*, &result_ref, &progress_ref)
#define OFFSET_SVC_MGR_GET_COLLECTION_SVC  (376)       // ServiceManager 虚表：GetCollectionProtocol 服务（0x10B6838 L40-41）nativeGetGifUrlByFileId
#define OFFSET_COLLECTION_GET_BACKEND      (112)       // Collection 服务虚表：GetCollectionBackend collectionService
#define OFFSET_BACKEND_GET_GIF_URL         (440)       // CollectionBackend 虚表：GetGifUrlByFileId(fileId&,aeskey&,md5&,ClosureRef&) GetGifUrlByFileId
// 函数偏移（libwework_framework.so 内地址）
#define OFFSET_CDN_UPLOAD_REQ_CTOR         (0x15CF4C8) // 上传请求 pbc ctor（64B 布局见 media/cdn_url_exchange.cpp 文件头）适配关键 pb.CdnUploadParam
#define OFFSET_CDN_UPLOAD_REQ_DTOR         (0x15CF6A0) // 上传请求 pbc dtor（内部处理哨兵值，勿手撕）适配关键 虚表 `vtable for'pb::CdnUploadParam 第一个方法
#define OFFSET_CLOSURE_CTOR                (0x6D35F44) // 闭包 ctor(closure, invoke, destroy)：+0=1/+8/+16/+24=noop 适配关键 创建闭包
#define OFFSET_CLOSURE_REF_RELEASE         (0x6D36044) // ClosureRef 释放（null 安全；计数归零→调 closure+16）适配关键 sub_6D36044

// 取句柄 OFFSET_HANDLE_REF_COUNT 处的 32 位引用计数器
inline uint32_t *handle_ref_count(void *handle) {
    return reinterpret_cast<uint32_t *>(
        reinterpret_cast<char *>(handle) + OFFSET_HANDLE_REF_COUNT);
}

// 取句柄 OFFSET_HANDLE_IMPL 处的 internal_impl 核心指针
inline void *handle_impl(void *handle) {
    return *reinterpret_cast<void **>(reinterpret_cast<char *>(handle) + OFFSET_HANDLE_IMPL);
}

// 计数归零时调 vtable + OFFSET_HANDLE_VTABLE_DTOR 的 deleting destructor
inline void handle_destroy(void *handle) {
    (*reinterpret_cast<void (**)(void *)>(
        *reinterpret_cast<uintptr_t *>(handle) + OFFSET_HANDLE_VTABLE_DTOR))(handle);
}
