#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
练习5 自测脚本（LZ77 简化版）

用法（在本文件夹下运行）:
  python3 tools/check_ex5.py --program ./ex5

检查三件事:
  1. 题目里手算的两个例子，token 串必须一字不差
  2. 随机输入往返一致（含 '#'、数字、空格、反斜杠）
  3. 重复性强的输入必须真能压小（这是 LZ77 相对的 RLE 的意义所在）
"""
import argparse
import random
import subprocess
import sys

ALPHABET = "ab #z39\\"     # 字母 + 空格 + 数字 + 反斜杠 + '#'（专测 '#' 的转义）
EXACT_CASES = [
    ("aaaaaaaa",  "a#1,7;",    "手算例1：重叠匹配（距离1）"),
    ("abcabcabc", "abc#3,6;",  "手算例2：远处重复（距离3）"),
]
# (输入, 压缩率上限)  编码结果字节数 / 原文字节数 必须 <= 上限
COMPRESS_CASES = [
    ("abc" * 120,  0.30, "远处重复：abcabc...（RLE 压不动的那种）"),
    ("x" * 1000,   0.30, "超长游程：1000 个 x"),
    ("ab" * 300,   0.30, "两字符循环：abab..."),
]


def run(program, mode, s: str, timeout=60):
    p = subprocess.run([program, mode], input=(s + "\n").encode(),
                       capture_output=True, timeout=timeout)
    return p.returncode, p.stdout.rstrip(b"\n").decode("utf-8", errors="replace")


def gen_sticky(rng, maxlen):
    out = []
    n = rng.randint(0, maxlen)
    while len(out) < n:
        ch = rng.choice(ALPHABET)
        out.extend([ch] * rng.randint(1, 15))
    return "".join(out[:n])


def main():
    ap = argparse.ArgumentParser(description="练习5 自测脚本")
    ap.add_argument("--program", default="./ex5")
    ap.add_argument("--trials", type=int, default=300)
    ap.add_argument("--seed", type=int, default=None)
    args = ap.parse_args()
    rng = random.Random(args.seed)

    failed = 0
    print(f"== 练习5 自测：{args.program} ==")

    print("[1/3] 手算例子（token 串必须完全一致）")
    for src, expect, label in EXACT_CASES:
        try:
            rc, got = run(args.program, "e", src)
        except subprocess.TimeoutExpired:
            print(f"  [未通过] {label}：编码超时")
            failed += 1
            continue
        if rc != 0:
            print(f"  [未通过] {label}：退出码 {rc}")
            failed += 1
        elif got != expect:
            print(f"  [未通过] {label}")
            print(f"      输入={src!r} 期望={expect!r} 实际={got!r}")
            failed += 1
        else:
            print(f"  [通过] {label}：{src!r} -> {got!r}")

    print(f"[2/3] 随机往返测试（{args.trials} 组，最长 120 字符，字母表含 '#'）")
    cases = [gen_sticky(rng, 120) for _ in range(args.trials)]
    cases += [("".join(rng.choice(ALPHABET) for _ in range(rng.randint(0, 120))))
              for _ in range(args.trials // 3)]
    bad_rt = 0
    for s in cases:
        try:
            rc, enc = run(args.program, "e", s)
            if rc != 0:
                bad_rt += 1
                continue
            rc, dec = run(args.program, "d", enc)
        except subprocess.TimeoutExpired:
            bad_rt += 1
            continue
        if rc != 0 or dec != s:
            bad_rt += 1
            if bad_rt <= 5:
                print(f"  [未通过] 往返不一致：输入={s[:50]!r} 编码={enc[:50]!r} 解码={dec[:50]!r}")
    if bad_rt == 0:
        print(f"  [通过] {len(cases)} 组全部往返一致")
    else:
        print(f"  [未通过] {bad_rt}/{len(cases)} 组往返不一致")
        print("      提示：输入里带 '#' 的先怀疑 '#' 的转义（##）；带数字的怀疑回引 token 的解析")
        failed += 1

    print("[3/3] 压缩效果（编码字节数 / 原文字节数）")
    for src, limit, label in COMPRESS_CASES:
        try:
            rc, enc = run(args.program, "e", src)
        except subprocess.TimeoutExpired:
            print(f"  [未通过] {label}：超时")
            failed += 1
            continue
        ratio = len(enc.encode()) / len(src.encode())
        verdict = "通过" if (rc == 0 and ratio <= limit) else "未通过"
        print(f"  [{verdict}] {label}：{len(src)} -> {len(enc)} 字节，压缩率 {ratio:.1%}（要求 <= {limit:.0%}）")
        if verdict == "未通过":
            print("      提示：确认「最长匹配」真的在找最长的（允许重叠、距离可>1），而不是只看了距离1")
            failed += 1

    print("== 结果：" + ("全部通过，厉害！" if failed == 0 else f"{failed} 个检查未通过") + " ==")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
