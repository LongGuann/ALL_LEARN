"""The shared 880x528 black/red/white renderer used by web and RK3568."""
from datetime import date, timedelta
from functools import lru_cache
import os
from pathlib import Path
from PIL import Image, ImageChops, ImageDraw, ImageFont

WIDTH, HEIGHT = 880, 528
BLACK, RED, WHITE = (0, 0, 0), (180, 45, 37), (255, 255, 255)
TEMPLATES = {"dashboard": "综合看板", "tasks": "任务清单", "week": "一周安排", "note": "便签公告"}
FONT = os.environ.get("INK_FONT", "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc")


@lru_cache(maxsize=32)
def font(size):
    return ImageFont.truetype(FONT, size, index=2 if FONT.endswith(".ttc") else 0)


def fit(text, width, size):
    text = str(text).replace("\n", " ")
    if font(size).getlength(text) <= width:
        return text
    while text and font(size).getlength(text + "…") > width:
        text = text[:-1]
    return text + "…"


def text(draw, xy, value, size=24, color=BLACK, width=None):
    draw.text(xy, fit(value, width, size) if width else str(value), font=font(size), fill=color, anchor="lt")


def wrapped(draw, xy, value, width, size, max_lines, color=BLACK):
    lines = []
    for paragraph in value.split("\n"):
        line = ""
        for ch in paragraph:
            if line and font(size).getlength(line + ch) > width:
                lines.append(line)
                line = ""
            line += ch
        lines.append(line)
    truncated = len(lines) > max_lines
    for i, line in enumerate(lines[:max_lines]):
        if truncated and i == max_lines - 1:
            line = fit(line + "…", width, size)
        text(draw, (xy[0], xy[1] + i * (size + 12)), line, size, color)


def due_label(value, today):
    if not value:
        return "未设截止"
    day = date.fromisoformat(value)
    delta = (day - today).days
    return {-1: "昨天", 0: "今天", 1: "明天"}.get(delta, day.strftime("%m-%d"))


def visible_tasks(state):
    config = state["config"]
    tasks = [t for t in state["tasks"] if config["show_completed"] or not t["done"]]
    if config["priority_first"]:
        tasks.sort(key=lambda t: (not t["high"], t["id"]))
    return tasks


def row(draw, task, x, y, width, today, size=25):
    color = RED if task["high"] else BLACK
    draw.rectangle((x, y + 3, x + 17, y + 20), outline=color, width=2)
    if task["done"]:
        draw.line((x + 3, y + 11, x + 8, y + 16, x + 15, y + 6), fill=color, width=2)
    text(draw, (x + 33, y), task["title"], size, color, width - 172)
    text(draw, (x + width - 116, y + 3), due_label(task["deadline"], today), 20, color, 116)


def footer(draw, state, today):
    draw.line((28, 486, 852, 486), fill=BLACK, width=1)
    text(draw, (28, 499), "墨序 / " + TEMPLATES[state["selected_template"]], 17)
    text(draw, (674, 499), today.isoformat(), 17)


def render(state):
    config = state["config"]
    today = date.fromisoformat(state["today"])
    image = Image.new("RGB", (WIDTH, HEIGHT), WHITE)
    draw = ImageDraw.Draw(image)
    template = state["selected_template"]
    modules = config["modules"]
    tasks = visible_tasks(state)
    if template == "dashboard":
        enabled = [key for key in ("date", "weather", "environment") if modules[key]]
        cell_width = 824 // max(1, len(enabled))
        for i, key in enumerate(enabled):
            x = 28 + i * cell_width
            if i:
                draw.line((x - 14, 28, x - 14, 143), fill=BLACK, width=1)
            if key == "date":
                text(draw, (x, 28), today.strftime("%Y / %m / %d"), 27)
                text(draw, (x, 75), "星期" + "一二三四五六日"[today.weekday()], 30)
                text(draw, (x, 121), "让计划安静地留在桌面", 17, width=cell_width - 24)
            elif key == "weather":
                weather = config["weather"]
                text(draw, (x, 28), weather["city"] or "所在地", 20, width=cell_width - 24)
                text(draw, (x, 64), (weather["temperature"] or "--") + " °C", 36)
                text(draw, (x, 116), weather["condition"] or "天气尚未接入", 19, width=cell_width - 24)
                text(draw, (x, 143), "手动填写" if weather["temperature"] or weather["condition"] else "等待天气数据源", 14)
            else:
                env = config["environment"]
                text(draw, (x, 28), "室内环境", 20)
                text(draw, (x, 67), (env["temperature"] or "--") + " °C", 31)
                text(draw, (x, 113), "湿度 " + (env["humidity"] or "--") + " %", 22)
                text(draw, (x, 145), "手动填写" if env["temperature"] or env["humidity"] else "传感器未接入", 14)
        top = 181 if enabled else 28
        draw.line((28, top, 852, top), fill=BLACK, width=2)
        text(draw, (28, top + 18), config["title"], 27, width=640)
        count = min(config["task_limit"], 5 if enabled else 8)
        for i, task in enumerate(tasks[:count]):
            row(draw, task, 28, top + 66 + i * 41, 824, today, 23)
        if not tasks:
            text(draw, (28, top + 87), "任务已完成，给自己留一点空白。", 26)
        if modules["progress"]:
            done = sum(t["done"] for t in state["tasks"])
            text(draw, (665, top + 22), f"已完成 {done}/{len(state['tasks'])}", 17)
        if modules["note"]:
            text(draw, (28, 459), config["note"].split("\n")[0], 17, width=824)
    elif template == "tasks":
        text(draw, (28, 27), config["title"], 34, width=650)
        text(draw, (697, 38), "重点优先" if config["priority_first"] else "创建顺序", 18)
        draw.line((28, 89, 852, 89), fill=BLACK, width=2)
        for i, task in enumerate(tasks[:config["task_limit"]]):
            row(draw, task, 28, 112 + i * 43, 824, today)
        if not tasks:
            text(draw, (80, 240), "暂无待办，享受片刻留白。", 32)
    elif template == "week":
        monday = today - timedelta(days=today.weekday())
        text(draw, (28, 28), "一周安排", 36)
        text(draw, (560, 42), monday.strftime("%m.%d") + " — " + (monday + timedelta(days=6)).strftime("%m.%d"), 22)
        draw.line((28, 91, 852, 91), fill=BLACK, width=2)
        for i in range(7):
            day = monday + timedelta(days=i)
            x = 28 + i * 118
            if i:
                draw.line((x - 8, 109, x - 8, 415), fill=BLACK)
            color = RED if day == today else BLACK
            text(draw, (x + 9, 113), "周" + "一二三四五六日"[i], 21, color)
            text(draw, (x + 21, 149), str(day.day), 32, color)
            day_tasks = [t for t in tasks if t["deadline"] == day.isoformat()]
            for j, task in enumerate(day_tasks[:2]):
                wrapped(draw, (x + 1, 214 + j * 98), task["title"], 99, 18, 3, RED if task["high"] else BLACK)
            if len(day_tasks) > 2:
                text(draw, (x + 1, 404), f"另 {len(day_tasks)-2} 项", 15)
        text(draw, (28, 449), "未设截止的任务可在任务清单中查看。", 19)
    else:
        text(draw, (36, 34), config["title"], 38, RED, 800)
        draw.line((36, 103, 844, 103), fill=BLACK, width=2)
        wrapped(draw, (38, 140), config["note"] or "在后台写下一段想留在桌面的话。", 800, 32, 7)
    footer(draw, state, today)
    # Classify chroma before luminance. Nearest-palette quantization would turn
    # grey antialiased edges of BLACK text red, because red can be closer to grey.
    r, g, b = image.split()
    red_mask = ImageChops.multiply(ImageChops.subtract(r, g).point(lambda v: 255 if v > 32 else 0),
                                   ImageChops.subtract(r, b).point(lambda v: 255 if v > 32 else 0))
    black_mask = image.convert("L").point(lambda v: 255 if v < 180 else 0)
    result = Image.new("RGB", image.size, WHITE)
    result.paste(BLACK, mask=black_mask)
    result.paste(RED, mask=red_mask)
    return result


def planes(image):
    # MSB first, row-major; 0 means ink and 1 means white in each plane.
    black = image.convert("L").point(lambda p: 0 if p < 60 else 255).convert("1", dither=Image.Dither.NONE)
    red = image.getchannel("R").point(lambda p: 0 if 60 <= p < 240 else 255).convert("1", dither=Image.Dither.NONE)
    return black.tobytes() + red.tobytes()
