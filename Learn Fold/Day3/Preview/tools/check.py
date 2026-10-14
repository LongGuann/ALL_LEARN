#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Day3 预习 · 练习自测脚本

在 Preview/ 目录下运行：

    python3 tools/check.py ex1                # 检查你写的 ex1
    python3 tools/check.py ex2 --reference     # 拿参考实现跑一遍（验证脚本本身可靠）
    python3 tools/check.py all                 # 五个练习全跑一遍
    python3 tools/check.py ex5 --asan          # 额外开 AddressSanitizer 再跑一遍

它做的事：
    1. 把练习文件和你写的实现，一起编进 tools/harness/ 里对应的测试台；
    2. 跑测试台，逐个检查行为对不对；
    3. ex2 额外用 nm 看符号可见性（static 是不是真的生效了）；
    4. ex3 / ex5 额外扫一遍源码，看看有没有真的用递归（粗略自查，见下）。
"""

import argparse
import os
import re
import subprocess
import sys
import tempfile

# ---------------------------------------------------------------- 路径

TOOLS = os.path.dirname(os.path.abspath(__file__))
PREVIEW = os.path.dirname(TOOLS)
EXERCISES = os.path.join(PREVIEW, "exercises")
REFERENCE = os.path.join(TOOLS, "reference")
HARNESS = os.path.join(TOOLS, "harness")

# 练习编号 -> (文件名, 测试台文件, 标题)
EX = {
    "ex1": ("ex1_callback.c",    "harness_ex1.c", "练习 1 · 函数与回调"),
    "ex2": ("ex2_static.c",      "harness_ex2.c", "练习 2 · static"),
    "ex3": ("ex3_recursion.c",   "harness_ex3.c", "练习 3 · 递归"),
    "ex4": ("ex4_struct.c",      "harness_ex4.c", "练习 4 · 结构体初步"),
    "ex5": ("ex5_integration.c", "harness_ex5.c", "练习 5 · 综合挑战"),
}

# ---------------------------------------------------------------- 输出着色

USE_COLOR = sys.stdout.isatty()


def c(text, code):
    return "\033[%sm%s\033[0m" % (code, text) if USE_COLOR else text


def ok(t):   return c(t, "32")
def bad(t):  return c(t, "31")
def warn(t): return c(t, "33")
def dim(t):  return c(t, "2")
def bold(t): return c(t, "1")


def rule(ch="=", n=66):
    print(ch * n)


# ---------------------------------------------------------------- 小工具

# 编译该很快；跑测试台也可能卡住 —— 比如漏了递归出口，
# 在 -O2 下编译器可能把递归改写成死循环，那就永远不会自己结束。
COMPILE_TIMEOUT = 120
RUN_TIMEOUT = 30
RUN_TIMEOUT_ASAN = 90          # ASan 版慢一些


class Timeout(Exception):
    """命令超时。带上已经拿到的部分输出，方便排查。"""

    def __init__(self, out, err):
        super().__init__("超时")
        self.out = out or ""
        self.err = err or ""


def run(cmd, env=None, timeout=COMPILE_TIMEOUT):
    e = dict(os.environ)
    if env:
        e.update(env)
    try:
        return subprocess.run(cmd, capture_output=True, text=True, env=e,
                              timeout=timeout)
    except subprocess.TimeoutExpired as ex:
        def dec(v):
            if v is None:
                return ""
            return v.decode("utf-8", "replace") if isinstance(v, bytes) else v
        raise Timeout(dec(ex.stdout), dec(ex.stderr))


def strip_comments(src):
    src = re.sub(r"/\*.*?\*/", " ", src, flags=re.S)
    src = re.sub(r"//[^\n]*", " ", src)
    return src


# C 关键字：它们后面也会跟 '('，但不是函数调用，得排掉，
# 否则 "if (...) { ... if (...) ... }" 会被当成"if 自己调用自己"。
C_KEYWORDS = frozenset("""
    if else while for do switch case default break continue return goto sizeof
    typedef struct union enum static const void int long char short float double
    unsigned signed extern inline register volatile _Bool _Complex
""".split())


def function_body(src, name):
    """把 name 这个函数的函数体掏出来（花括号配对）。找不到返回 None。"""
    pattern = r"(?<![\w.])" + re.escape(name) + r"\s*\("
    for m in re.finditer(pattern, src):
        i = m.end()
        depth = 1
        # 先跳过参数表（里面可能有括号）
        while i < len(src) and depth > 0:
            if src[i] == "(":
                depth += 1
            elif src[i] == ")":
                depth -= 1
            i += 1
        # 参数表之后应该是 '{'（是定义）或者 ';'（只是声明）
        while i < len(src) and src[i] in " \t\r\n":
            i += 1
        if i >= len(src) or src[i] != "{":
            continue
        depth = 0
        j = i
        while j < len(src):
            if src[j] == "{":
                depth += 1
            elif src[j] == "}":
                depth -= 1
                if depth == 0:
                    return src[i + 1:j]
            j += 1
    return None


def calls_itself(src, name):
    body = function_body(src, name)
    if body is None:
        return None
    return re.search(r"(?<![\w.])" + re.escape(name) + r"\s*\(", body) is not None


def find_recursive_functions(src):
    """扫一遍源码，列出"函数体里调用了自己"的函数名。粗略自查，不是编译器定论。"""
    names = set(re.findall(r"(?<![\w.])([A-Za-z_]\w*)\s*\(", src))
    found = []
    for n in sorted(names):
        if n in C_KEYWORDS:
            continue
        if calls_itself(src, n) is True:
            found.append(n)
    return found


# ---------------------------------------------------------------- 编译 & 运行


def build(harness, incdir, out, asan=False, optimize="-O2"):
    cmd = ["gcc"]
    if asan:
        cmd += ["-O1", "-g", "-fsanitize=address,undefined"]
    else:
        cmd += [optimize]
    cmd += [
        "-Wall", "-Wextra",
        "-DTEST_NO_MAIN",
        "-I", incdir,
        "-o", out,
        os.path.join(HARNESS, harness),
    ]
    return cmd


def parse_result(text):
    m = re.search(r"__RESULT__\s+pass=(\d+)\s+fail=(\d+)", text)
    if not m:
        return None
    return int(m.group(1)), int(m.group(2))


def run_one(key, incdir, label, asan=False, quiet=False):
    """编译并运行一个练习。返回 (是否通过, 通过数, 失败数)。"""
    fname, harness, title = EX[key]

    src = os.path.join(incdir, fname)
    if not os.path.isfile(src):
        rule()
        print(bold("%s   %s" % (title, dim("(%s)" % label))))
        rule()
        print(bad("找不到文件：%s" % src))
        print(dim("  （--reference 模式下应该读 tools/reference/；"
                  "正常模式读 exercises/）"))
        return False, 0, 0

    rule()
    tag = "参考实现" if "--reference" in sys.argv else "你的实现"
    print(bold("%s   %s" % (title, dim("%s：%s" % (tag, os.path.relpath(src, PREVIEW))))))
    rule()

    with tempfile.TemporaryDirectory() as td:
        binpath = os.path.join(td, "t")
        cmd = build(harness, incdir, binpath, asan=asan, optimize="-O1" if asan else "-O2")
        try:
            p = run(cmd, timeout=COMPILE_TIMEOUT)
        except Timeout:
            print(bad("[编译超时] 编译器跑了 %d 秒还没结束，这不太正常。"
                      % COMPILE_TIMEOUT))
            print(dim("  编译命令：\n    " + " ".join(cmd)))
            print()
            return False, 0, 0

        if p.returncode != 0:
            print(bad("[编译失败]"))
            print(dim("  编译命令：\n    " + " ".join(cmd)))
            err = (p.stderr or "").strip()
            print("  " + err.replace("\n", "\n  "))
            print()
            return False, 0, 0

        warnings = [ln for ln in (p.stderr or "").splitlines() if ln.strip()]
        n_warn = sum(1 for ln in warnings if "warning:" in ln)
        if n_warn:
            print(warn("[编译通过，但有 %d 条警告]" % n_warn))
            for ln in warnings:
                if "warning:" in ln:
                    print("  " + ln)
            print(dim("  （警告值得看：Day2 评审里那个真 bug 就是 gcc 早就点名过的）"))
        else:
            print(ok("[编译通过]") + dim("  无警告"))

        env = {"ASAN_OPTIONS": "detect_leaks=1"} if asan else None
        tmo = RUN_TIMEOUT_ASAN if asan else RUN_TIMEOUT
        try:
            r = run([binpath], env=env, timeout=tmo)
        except Timeout as ex:
            print(bad("[运行超时] 程序跑了 %d 秒还没结束，已经把它掐掉了。" % tmo))
            partial = ex.out
            if partial.strip():
                print("[掐掉之前它打印的内容]")
                for ln in partial.splitlines():
                    if not ln.startswith("__RESULT__"):
                        print("  " + ln)
            print()
            print(dim("  超时几乎都是「停不下来」。最常见的两个原因："))
            print(dim("    · 递归漏了出口 —— 更阴的是，-O2 下编译器可能把递归"))
            print(dim("      改写成循环，于是不是爆栈崩掉，而是永远转下去；"))
            print(dim("    · 循环的终止条件写错了（比如下标忘了往前推）。"))
            print(dim("  定位办法：看上面最后打印到哪一步，问题就在那一步的函数里。"))
            print()
            return False, 0, 0

        out = r.stdout or ""
        err = r.stderr or ""

        print("[运行]")
        if not quiet:
            for ln in out.splitlines():
                if ln.startswith("__RESULT__"):
                    continue
                print("  " + ln)
        else:
            print(dim("  （--quiet：省略输出）"))

        parsed = parse_result(out)

        # ASan / UBSan 报了问题，就算测试台的断言全过，这一轮也算没通过
        asan_bad = asan and ("ERROR: AddressSanitizer" in err
                             or "ERROR: LeakSanitizer" in err
                             or "runtime error:" in err)
        if asan_bad:
            print(bad("[AddressSanitizer / UBSan 报告了问题]"))
            print("  " + err.strip().replace("\n", "\n  "))
            print(dim("  地址检查器抓到的东西都是真问题：越界读写、用了已释放的内存、"
                      "内存泄漏。"))
            print(dim("  （ASan 在退出时会直接 _exit，所以测试台的输出可能没有全部打出来）"))
            print()
            return False, 0, 0

        if asan and err.strip():
            print(dim("[AddressSanitizer / UBSan 没有报问题]"))

        if r.returncode not in (0, 1):
            print(bad("[进程异常退出] 返回码 %d" % r.returncode))
            if r.returncode < 0:
                print(dim("  负的数字一般是信号：-11 = 段错误，-6 = abort"))
            if err.strip() and not asan:
                print("  " + err.strip().replace("\n", "\n  "))

        if parsed is None:
            print(bad("[没拿到结果] 测试台没跑出结果，多半是中途崩了。"))
            return False, 0, 0

        np, nf = parsed
        wasan = "（ASan 版）" if asan else ""
        if nf == 0:
            print(ok("[结果] %s 全部通过（%d 项）" % (wasan, np)))
        else:
            print(bad("[结果] %s 通过 %d 项，失败 %d 项" % (wasan, np, nf)))
        print()
        return nf == 0, np, nf


# ---------------------------------------------------------------- 附加检查


def check_symbols_ex2(incdir, reference):
    """用 nm 看符号可见性：helper_only_local 到底有没有真的变成"本文件可见"。"""
    rule()
    print(bold("附加检查 · 符号可见性（nm）"))
    rule()

    src = os.path.join(incdir, "ex2_static.c")
    with tempfile.TemporaryDirectory() as td:
        obj = os.path.join(td, "x.o")
        p = run(["gcc", "-O2", "-DTEST_NO_MAIN", "-I", incdir, "-c", src, "-o", obj])
        if p.returncode != 0:
            print(bad("  编译目标文件失败，跳过这项检查。"))
            return False
        n = run(["nm", obj])
        if n.returncode != 0:
            print(warn("  这台机器上没有可用的 nm，跳过这项检查。"))
            print(dim("  （不影响其他测试结果）"))
            return True

    syms = {}
    for line in n.stdout.splitlines():
        parts = line.split()
        if len(parts) == 3:
            syms[parts[2]] = parts[1]

    passed = True

    caller = syms.get("call_helper")
    if caller == "T":
        print(ok("  call_helper          -> 全局可见（nm 里是大写 T）"))
    elif caller in ("t", "T"):
        print(bad("  call_helper          -> 变成只在本文件可见了（小写 t）"))
        print(dim("     它要保持可见，把那个 static 去掉。"))
        passed = False
    else:
        print(bad("  call_helper          -> 符号表里找不到它"))
        passed = False

    helper = syms.get("helper_only_local")
    if helper is None:
        print(ok("  helper_only_local    -> 符号表里根本没有它"))
        print(dim("     （被内联掉了，这当然也算「只在本文件可见」）"))
    elif helper == "t":
        print(ok("  helper_only_local    -> 只在本文件可见（nm 里是小写 t）"))
    elif helper == "T":
        print(bad("  helper_only_local    -> 还是全局可见（nm 里是大写 T）"))
        print(dim("     别的文件现在能直接调用它。给它加上 static。"))
        passed = False
    else:
        print(warn("  helper_only_local    -> 符号类型是 %s（没预料到的情况）" % helper))

    print()
    return passed


def check_realloc_failure(incdir):
    """练习 5 的扩容失败专项：用 --wrap 把 realloc 换成"想让它失败就失败"的版本。

    为什么需要它：正常环境里内存从来不缺，所以"忘了接住 realloc 的返回值"
    这种写法平时跑得好好的 —— 只有内存紧张时才炸。人为注入故障才测得到。
    """
    rule()
    print(bold("附加检查 · 扩容失败专项（用 --wrap 注入故障）"))
    rule()
    print(dim("  正常环境里内存从来不缺，所以「忘了接住 realloc 的返回值」这种写法"))
    print(dim("  平时跑得好好的。这里人为让 realloc 失败，看你的代码扛不扛得住。"))
    print()

    with tempfile.TemporaryDirectory() as td:
        binpath = os.path.join(td, "f")
        cmd = ["gcc", "-O2", "-Wall", "-Wextra", "-DTEST_NO_MAIN", "-I", incdir,
               "-Wl,--wrap=realloc", "-o", binpath,
               os.path.join(HARNESS, "harness_ex5_fail.c")]
        try:
            p = run(cmd, timeout=COMPILE_TIMEOUT)
        except Timeout:
            print(warn("  编译超时，跳过这项检查。"))
            print()
            return True

        if p.returncode != 0:
            err = (p.stderr or "").strip()
            if "wrap" in err or "unrecognized" in err:
                print(warn("  这台机器的链接器不支持 --wrap，跳过这项检查。"))
                print(dim("  （不影响其他测试结果）"))
                print()
                return True
            print(bad("  专项测试台编译失败："))
            print("  " + err.replace("\n", "\n  "))
            print()
            return False

        try:
            r = run([binpath], timeout=RUN_TIMEOUT)
        except Timeout:
            print(bad("  运行超时 —— 多半是扩容失败之后走进了死循环。"))
            print()
            return False

        out = r.stdout or ""
        for ln in out.splitlines():
            if not ln.startswith("__RESULT__"):
                print("  " + ln)

        if r.returncode not in (0, 1):
            print(bad("  进程异常退出（返回码 %d）" % r.returncode))
            if r.returncode < 0:
                print(dim("  负数是信号：-11 = 段错误。"))
            print(dim("  原因八成是：realloc 失败返回了 NULL，而你把 NULL 直接赋给了"))
            print(dim("  v->data，紧接着又去写 v->data[...] —— 往空指针上写，当然崩。"))
            print(dim("  正解：先把返回值接到一个临时指针上，确认不是 NULL 再赋给 v->data。"))
            print()
            return False

        parsed = parse_result(out)
        if parsed is None:
            print(bad("  没拿到结果，测试台可能中途崩了。"))
            print()
            return False

        np, nf = parsed
        if nf == 0:
            print(ok("  扩容失败专项全部通过（%d 项）" % np))
            print()
            return True
        print(bad("  扩容失败专项：通过 %d 项，失败 %d 项" % (np, nf)))
        print()
        return False


def check_recursion(incdir, key):
    """源码级递归自查（粗略）。不计入通过/失败，只做提示。"""
    fname = EX[key][0]
    path = os.path.join(incdir, fname)
    if not os.path.isfile(path):
        return

    with open(path, encoding="utf-8") as f:
        src = strip_comments(f.read())

    rule()
    print(bold("附加检查 · 递归自查（扫源码，粗略）"))
    rule()
    print(dim("  说明：这只是「函数体里有没有出现它自己的名字」的粗略检查，"))
    print(dim("        不是编译器的定论。用来拦「用循环糊过去」，也可能误判 ——"))
    print(dim("        比如你把递归藏在辅助函数里。误判了就以你自己的判断为准。"))
    print()

    if key == "ex3":
        for fn, desc in (("fact", "任务 A"), ("my_strlen", "任务 B"),
                         ("bsearch_rec", "任务 D")):
            r = calls_itself(src, fn)
            if r is True:
                print(ok("  %-14s %s -> 函数体里调用了自己，是递归" % (fn, desc)))
            elif r is False:
                print(warn("  %-14s %s -> 没看到自己调用自己（你确定用的是递归吗？）"
                           % (fn, desc)))
            else:
                print(warn("  %-14s %s -> 没找到这个函数（改名了？）" % (fn, desc)))
        print(dim("  is_palindrome 的写法自由度高，这一项不查。"))
    else:  # ex5
        found = find_recursive_functions(src)
        if found:
            print(ok("  找到的递归函数：%s" % "、".join(found)))
        else:
            print(warn("  没找到任何一个「自己调用自己」的函数"))
            print(dim("     任务 D 要求递归求和，检查一下是不是用循环写的。"))
    print()


# ---------------------------------------------------------------- 主流程


def main():
    ap = argparse.ArgumentParser(
        description="Day3 预习练习自测",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog=__doc__.split("它做的事：")[0].split("Day3 预习 · 练习自测脚本")[-1].strip(),
    )
    ap.add_argument("which", help="ex1 / ex2 / ex3 / ex4 / ex5 / all")
    ap.add_argument("--reference", action="store_true",
                    help="用 tools/reference/ 里的参考实现跑（验证脚本本身）")
    ap.add_argument("--asan", action="store_true",
                    help="额外用 AddressSanitizer + UBSan 再跑一遍")
    ap.add_argument("--quiet", action="store_true", help="少打印点测试台输出")
    args = ap.parse_args()

    if args.which == "all":
        keys = ["ex1", "ex2", "ex3", "ex4", "ex5"]
    elif args.which in EX:
        keys = [args.which]
    else:
        print(bad("不认识这个练习：%s" % args.which))
        print("可选：ex1 ex2 ex3 ex4 ex5 all")
        return 2

    incdir = REFERENCE if args.reference else EXERCISES
    label = "工具链：gcc + python3"

    if args.reference:
        print(bold("\n【参考实现模式】用 tools/reference/ 里的实现跑 —— "
                   "全过说明测试台本身是可靠的。\n"))

    results = {}
    for k in keys:
        passed, np, nf = run_one(k, incdir, label, asan=False, quiet=args.quiet)
        results[k] = passed

        if k == "ex2":
            if not check_symbols_ex2(incdir, args.reference):
                results[k] = False

        if k == "ex5":
            if not check_realloc_failure(incdir):
                results[k] = False

        if k in ("ex3", "ex5"):
            check_recursion(incdir, k)

        # 内存相关的练习默认也过一遍 ASan
        if args.asan or k == "ex5":
            passed_a, _, _ = run_one(k, incdir, label, asan=True, quiet=args.quiet)
            if not passed_a:
                results[k] = False

    # ---------------- 汇总 ----------------
    rule()
    print(bold("汇总"))
    rule()
    n_ok = 0
    for k in keys:
        fname, _, title = EX[k]
        if results[k]:
            n_ok += 1
            print("  " + ok("通过") + "  " + title)
        else:
            print("  " + bad("未通过") + "  " + title)

    print()
    if n_ok == len(keys):
        print(ok("全部通过。"))
        if not args.reference:
            print(dim("  想确认脚本本身没问题，可以跑：python3 tools/check.py %s --reference"
                      % args.which))
    else:
        print(bad("还有 %d 个练习没通过。" % (len(keys) - n_ok)))
        print("  建议顺序：先看上面每条 [失败] 的具体提示 → 再看对应预习文档的"
              "「常见坑」→ 还是卡住就跑 --reference 看参考实现对照。")
    print()
    return 0 if n_ok == len(keys) else 1


if __name__ == "__main__":
    sys.exit(main())
