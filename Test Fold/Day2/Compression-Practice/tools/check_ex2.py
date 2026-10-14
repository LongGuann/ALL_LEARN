#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
练习2 / 练习3 / 练习4挑战 自测脚本

用法（在本文件夹下运行）:
  python3 tools/check_ex2.py --program ./ex2              # 练习2：格式规范 + 随机往返
  python3 tools/check_ex2.py --program ./ex3 --long       # 练习3：再测到 10 万字符
  python3 tools/check_ex2.py --program ./ex4 --fallback   # 练习4挑战：防膨胀 + 往返

程序接口约定（题目里写明了）:
  ./程序 e   从 stdin 读一行，把编码结果写到 stdout（一行）
  ./程序 d   从 stdin 读一行，把解码结果写到 stdout（一行）
"""
import argparse
import pathlib
import random
import subprocess
import sys

# ---------- 练习2 的格式规范用例（题目里的表格） ----------
# (输入, 期望编码, 说明)
SPEC_CASES = [
    ("aabbbccc",     "2a3b3c",     "基本：三组游程"),
    ("a",            "a",          "单字符"),
    ("aa",           "2a",         "游程长度 2"),
    ("abc",          "abc",        "无相邻重复"),
    ("aaaaaaaaaaaa", "12a",        "两位数计数"),
    ("333",          "3\\3",       "游程字符本身是数字 → 要转义"),
    ("aaa3",         "3a\\3",      "计数后面跟孤立的数字字符"),
    ("2a3b",         "\\2a\\3b",   "字面数字全部转义（可反解的关键）"),
    ("12",           "\\1\\2",     "纯数字输入"),
    ("a\\a",         "a\\\\a",     "孤立的反斜杠"),
    ("\\\\",         "2\\\\",      "反斜杠游程"),
    ("  ",           "2 ",         "空格游程"),
    ("abcabcabc",    "abcabcabc",  "远处重复压不动——这正是练习5 要解决的"),
]

ALPHABET = "ab z39\\"            # 普通字符 + 空格 + 数字 + 反斜杠（练习2/3/4随机用）
MAX_SHOWN_FAILURES = 6


def run(program, mode, s: str, timeout=60):
    """把 s+'\\n' 喂给程序，返回 (返回码, stdout字节, stderr字节)"""
    p = subprocess.run([program, mode], input=(s + "\n").encode(),
                       capture_output=True, timeout=timeout)
    return p.returncode, p.stdout, p.stderr


def one_line(b: bytes) -> str:
    return b.rstrip(b"\n").decode("utf-8", errors="replace")


class Checker:
    def __init__(self):
        self.failed = 0
        self.failures = []

    def ok(self, label):
        print(f"  [通过] {label}")

    def bad(self, label, detail=""):
        self.failed += 1
        self.failures.append(label)
        if len(self.failures) <= MAX_SHOWN_FAILURES:
            print(f"  [未通过] {label}")
            if detail:
                print(f"      {detail}")

    def summary(self):
        n = len(self.failures)
        if n == 0:
            print("== 全部通过，收工 ==")
            return 0
        print(f"== 结果：{n} 个用例未通过 ==")
        print("提示：")
        print("  - 报错含「编码结果不符」且输入里有数字 → 检查「数字必须转义」这条规则")
        print("  - 报错含「解码结果不符」→ 对着规范，手算一遍该输入的解码过程")
        print("  - 报错含「长度也对不上」→ 很像输入被截断（练习3 的目标），先看输入缓冲区")
        print("  - 程序里不要在 stdout 打印调试信息，自测脚本会把它们当成结果")
        return 1


# ---------------- 练习2 / 练习3 ----------------

def check_spec(c: Checker, program):
    print("[1/2] 格式规范用例（题目里的表格）")
    for src, expect_enc, label in SPEC_CASES:
        try:
            rc, out, err = run(program, "e", src)
        except subprocess.TimeoutExpired:
            c.bad(f"{label}：编码超时", f"输入 {src!r}")
            continue
        if rc != 0:
            c.bad(f"{label}：编码退出码 {rc}", f"stderr: {one_line(err)[:200]}")
            continue
        got = one_line(out)
        if got != expect_enc:
            c.bad(f"{label}：编码结果不符",
                  f"输入={src!r} 期望={expect_enc!r} 实际={got!r}")
            continue
        # 再解回去应得原文
        try:
            rc, out, _ = run(program, "d", expect_enc)
        except subprocess.TimeoutExpired:
            c.bad(f"{label}：解码超时", f"输入 {expect_enc!r}")
            continue
        got = one_line(out)
        if rc != 0 or got != src:
            c.bad(f"{label}：解码结果不符",
                  f"编码={expect_enc!r} 解码期望={src!r} 实际={got!r}")
        else:
            c.ok(f"{label}：{src!r} <-> {expect_enc!r}")


def gen_uniform(rng, maxlen):
    n = rng.randint(0, maxlen)
    return "".join(rng.choice(ALPHABET) for _ in range(n))


def gen_sticky(rng, maxlen):
    """偏向连续重复的随机串，专门制造各种长度的游程"""
    out = []
    n = rng.randint(0, maxlen)
    while len(out) < n:
        ch = rng.choice(ALPHABET)
        out.extend([ch] * rng.randint(1, 12))
    return "".join(out[:n])


def roundtrip_case(c: Checker, program, s: str):
    try:
        rc, out, _ = run(program, "e", s)
        if rc != 0:
            c.bad(f"编码退出码 {rc}", f"输入长度 {len(s)}")
            return
        enc = one_line(out)
        rc, out, _ = run(program, "d", enc)
        dec = one_line(out)
    except subprocess.TimeoutExpired:
        c.bad("超时", f"输入长度 {len(s)}（算法是不是 O(n²) 或死循环？）")
        return
    if dec != s:
        if len(dec) != len(s):
            c.bad("往返不一致，长度也对不上（疑似输入被截断）",
                  f"输入长 {len(s)}，解码回来长 {len(dec)}")
        else:
            c.bad("往返不一致",
                  f"输入={s[:50]!r}... 解码={dec[:50]!r}...")
    # 单个成功用例不单独打印，避免刷屏


def check_roundtrip(c: Checker, program, rng, trials, maxlen):
    print(f"[2/2] 随机往返测试（{trials} 组，最长 {maxlen} 字符）")
    cases = [gen_uniform(rng, maxlen) for _ in range(trials // 2)]
    cases += [gen_sticky(rng, maxlen) for _ in range(trials - len(cases))]
    before = len(c.failures)
    for s in cases:
        roundtrip_case(c, program, s)
    if len(c.failures) == before:
        c.ok(f"{len(cases)} 组随机输入全部往返一致")


def check_long(c: Checker, program, rng):
    print("[3/3] 任意长度往返（最大 10 万字符 + samples/ 里的真实样本）")
    cases = []
    for n in (1024, 9999, 100000):
        cases.append("".join(rng.choice(ALPHABET) for _ in range(n)))
    for n in (1000, 65535, 100000):
        cases.append(gen_sticky(rng, n))
    cases.append("a" * 100000)      # 单个超长游程
    cases.append("abcd" * 25000)    # 无相邻重复的长串
    sample_dir = pathlib.Path(__file__).resolve().parent.parent / "samples"
    n_samples = 0
    if sample_dir.is_dir():
        for f in sorted(sample_dir.glob("*.txt")):
            text = f.read_text(encoding="utf-8")
            if text.endswith("\n"):
                text = text[:-1]     # 去掉文件末尾换行（程序读的是"一行"）
            cases.append(text)
            n_samples += 1
    before = len(c.failures)
    for s in cases:
        roundtrip_case(c, program, s)
    if len(c.failures) == before:
        extra = f"，其中 {n_samples} 个是 samples/ 真实样本" if n_samples else ""
        c.ok(f"{len(cases)} 组超长输入全部往返一致（没有被截断）{extra}")


# ---------------- 练习4挑战：防膨胀 ----------------

def check_fallback(c: Checker, program, rng):
    print("[1/2] 防膨胀性质：任意输入，编码结果 <= 原文 + 1 字节")
    cases = [gen_uniform(rng, 60) for _ in range(150)]
    cases += [gen_sticky(rng, 120) for _ in range(100)]
    cases += ["1", "12", "1234567890", "\\", "\\\\", "!", "!!", "a!b",
              " " * 30, "9" * 40, "a1b2c3"]
    before = len(c.failures)
    for s in cases:
        try:
            rc, out, _ = run(program, "e", s)
        except subprocess.TimeoutExpired:
            c.bad("编码超时", f"输入={s[:40]!r}")
            continue
        if rc != 0:
            c.bad(f"编码退出码 {rc}", f"输入={s[:40]!r}")
            continue
        enc = one_line(out)
        if len(enc.encode()) > len(s.encode()) + 1:
            c.bad("防膨胀失败",
                  f"原文 {len(s)} 字节，编码 {len(enc)} 字节（上限 {len(s)+1}），输入={s!r}")
    if len(c.failures) == before:
        c.ok(f"{len(cases)} 组输入都没有膨胀")
    print("[2/2] 往返测试（含数字、反斜杠、'!' 的刁钻输入）")
    before = len(c.failures)
    for s in cases:
        roundtrip_case(c, program, s)
    if len(c.failures) == before:
        c.ok(f"{len(cases)} 组往返一致")


def main():
    ap = argparse.ArgumentParser(description="练习2/3/4 自测脚本")
    ap.add_argument("--program", default="./ex2", help="要测试的程序（默认 ./ex2）")
    ap.add_argument("--long", action="store_true", help="练习3：测到 10 万字符")
    ap.add_argument("--fallback", action="store_true", help="练习4挑战：测防膨胀性质")
    ap.add_argument("--trials", type=int, default=400, help="随机用例组数（默认 400）")
    ap.add_argument("--seed", type=int, default=None, help="随机种子（默认每次不同）")
    args = ap.parse_args()

    rng = random.Random(args.seed)
    c = Checker()
    print(f"== 自测程序：{args.program} ==")
    try:
        if args.fallback:
            check_fallback(c, args.program, rng)
        elif args.long:
            check_spec(c, args.program)
            check_roundtrip(c, args.program, rng, 100, 200)
            check_long(c, args.program, rng)
        else:
            check_spec(c, args.program)
            check_roundtrip(c, args.program, rng, args.trials, 200)
    except FileNotFoundError:
        print(f"找不到程序 {args.program}。先编译，例如：gcc -Wall -Wextra -o ex2 ex2.c")
        return 1
    except PermissionError:
        print(f"{args.program} 没有执行权限：chmod +x {args.program}")
        return 1
    return c.summary()


if __name__ == "__main__":
    sys.exit(main())
