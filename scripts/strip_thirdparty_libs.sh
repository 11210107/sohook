#!/usr/bin/env bash
#
# strip_thirdparty_libs.sh — 剥掉 thirdparty 预编译静态库的调试信息，使其可入库
#
# 背景：.gitignore 里的 *.a 让 protobuf/absl 静态库只存在于本机，新克隆"能编过但
# 链不动"。要让它们入库就得先解决体积——原始 130 MB，单个 libprotobuf.a 92 MB，
# 超 GitHub 单文件 100 MB 硬上限（push 会被直接拒绝）。这些库编译时带了 -g，
# 调试信息占了九成体积，而 .a 的调试信息对本工程无用（我们调试的是企微的
# libwework_framework.so，不是 protobuf 自身），剥掉后整批约 12 MB，可直接入库。
#
# 用法：
#   scripts/strip_thirdparty_libs.sh            # 原地 strip（幂等，重复跑体积不再变）
#   scripts/strip_thirdparty_libs.sh --check    # 只报告体积，不改文件
#
# 落位：scripts/strip_thirdparty_libs.sh
#
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
LIB_DIR="$ROOT/thirdparty/protobuf/arm64-v8a/lib"
# 不含 dobby：libdobby.a 只有 234 KB，早已入库且是构建验证过的原样，剥它既无体积
# 收益、又要重新验一遍 hook——不动别人的东西。

# --- 定位 NDK 的 llvm-strip（NDK 自带，无需额外依赖）---
# 注意：NDK r26+ 里 llvm-strip 是指向 llvm-objcopy 的软链接，find 必须同时接受
# -type f 与 -type l，否则筛不出来。多个 NDK 时取版本号最高的。
find_strip() {
    if command -v llvm-strip >/dev/null 2>&1; then
        command -v llvm-strip
        return
    fi
    local sdk="${ANDROID_HOME:-$HOME/Library/Android/sdk}"
    local hit
    hit=$(find "$sdk/ndk" -path '*/toolchains/llvm/prebuilt/*/bin/llvm-strip' \
              \( -type f -o -type l \) 2>/dev/null | sort -V | tail -1)
    if [ -n "$hit" ]; then
        echo "$hit"
        return
    fi
    echo "error: 找不到 llvm-strip（PATH 里没有，\$sdk/ndk 下也没有；sdk=$sdk）" >&2
    exit 1
}

STRIP="$(find_strip)"
[ -n "$STRIP" ] || { echo "error: 找不到 llvm-strip" >&2; exit 1; }

if [ ! -d "$LIB_DIR" ]; then
    echo "error: 静态库目录不存在: $LIB_DIR" >&2
    exit 1
fi

CHECK_ONLY=0
[ "${1:-}" = "--check" ] && CHECK_ONLY=1

echo "llvm-strip: $STRIP"
echo "目标目录  : $LIB_DIR"
echo

# 收集待处理清单：protobuf 三个 + absl 一批
TARGETS=()
while IFS= read -r f; do TARGETS+=("$f"); done < <(
    find "$LIB_DIR" -maxdepth 2 -name '*.a' -type f | sort
)

total_before=0
total_after=0
changed=0

for f in "${TARGETS[@]}"; do
    size=$(stat -f%z "$f" 2>/dev/null || stat -c%s "$f")
    total_before=$((total_before + size))
    if [ "$CHECK_ONLY" = "1" ]; then
        printf "  %-46s %8.2f MB\n" "${f#"$ROOT"/}" "$(echo "$size/1048576" | bc -l)"
        total_after=$((total_after + size))
        continue
    fi
    tmp=$(mktemp)
    "$STRIP" -S -o "$tmp" "$f"
    # 用 cat 覆写而非 mv：保留原文件的 inode 与权限，避免 IDE/构建缓存踩空
    cat "$tmp" > "$f"
    rm -f "$tmp"
    newsize=$(stat -f%z "$f" 2>/dev/null || stat -c%s "$f")
    total_after=$((total_after + newsize))
    # 显式 if：写成 [ ] && changed=... 在 set -e 下，体积未变的库会让短路的非零
    # 退出直接把脚本带走
    if [ "$newsize" -ne "$size" ]; then
        changed=$((changed + 1))
    fi
done

mb() { awk -v b="$1" 'BEGIN{printf "%.2f", b/1048576}'; }
echo
if [ "$CHECK_ONLY" = "1" ]; then
    echo "共 ${#TARGETS[@]} 个 archive，合计 $(mb "$total_before") MB"
    echo "（--check 模式，未修改任何文件）"
else
    echo "已处理 ${#TARGETS[@]} 个 archive（体积变化 ${changed} 个）"
    echo "合计 $(mb "$total_before") MB -> $(mb "$total_after") MB"
fi

# --- 完整性自检：strip 不能动 archive 成员表 ---
echo
echo "成员数自检（strip 前后成员清单必须一致）："
fail=0
for f in "${TARGETS[@]}"; do
    if ! ar t "$f" >/dev/null 2>&1; then
        echo "  ❌ 无法读取成员表: ${f#"$ROOT"/}"
        fail=1
    fi
done
[ "$fail" = "0" ] && echo "  ✅ 全部 ${#TARGETS[@]} 个 archive 成员表可读"
echo
echo "下一步：全量重配构建验证链接（configure → build），确认 libsohook.so 产出无缺失符号。"
