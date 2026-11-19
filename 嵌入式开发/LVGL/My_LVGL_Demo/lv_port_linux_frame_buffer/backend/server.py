#!/usr/bin/env python3
"""Local LAN display designer. Python stdlib + Pillow; no external service needed."""
import argparse
from copy import deepcopy
from datetime import datetime, timedelta
from hashlib import sha256
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import io
import json
from pathlib import Path
import re
import sqlite3
import struct
import threading
import time
from urllib.parse import urlsplit, parse_qs
from zoneinfo import ZoneInfo
import zlib
from render import render, planes, TEMPLATES

ROOT = Path(__file__).resolve().parent
ZONE = ZoneInfo("Asia/Shanghai")
DEFAULT = {
    "template": "dashboard", "title": "墨序 · 今日重点",
    "note": "把重要的事，留在眼前。\n每一次有效同步，都让计划更清晰。",
    "modules": {"date": True, "weather": True, "environment": True, "progress": True, "note": True},
    "weather": {"city": "所在地", "temperature": "", "condition": ""},
    "environment": {"temperature": "", "humidity": ""},
    "task_limit": 6, "show_completed": False, "priority_first": True,
    "rotation_minutes": 0, "rotation_anchor": 0,
}


class APIError(Exception):
    def __init__(self, message, code=400):
        self.message, self.code = message, code


def clean_string(value, maximum, label, empty=True):
    if not isinstance(value, str) or len(value) > maximum or (not empty and not value.strip()):
        raise APIError(f"{label}长度或类型不正确")
    if any((ord(c) < 32 and c != "\n") or 0xd800 <= ord(c) <= 0xdfff for c in value):
        raise APIError(f"{label}包含不支持的控制字符")
    return value.strip()


def config_patch(old, patch):
    result = deepcopy(old)
    allowed = set(DEFAULT) - {"rotation_anchor"}
    if set(patch) - allowed:
        raise APIError("包含未知的展示配置字段")
    for key, value in patch.items():
        if key in ("modules", "weather", "environment"):
            if not isinstance(value, dict) or set(value) - set(DEFAULT[key]):
                raise APIError("模块字段不正确")
            result[key].update(value)
        else:
            result[key] = value
    if result["template"] not in TEMPLATES:
        raise APIError("版式不存在")
    result["title"] = clean_string(result["title"], 28, "标题", False)
    result["note"] = clean_string(result["note"], 320, "便签")
    for key in result["modules"]:
        if type(result["modules"][key]) is not bool:
            raise APIError("模块开关必须为布尔值")
    for key in ("show_completed", "priority_first"):
        if type(result[key]) is not bool:
            raise APIError("展示选项必须为布尔值")
    if type(result["task_limit"]) is not int or not 3 <= result["task_limit"] <= 8:
        raise APIError("任务条数应为 3–8 条")
    if type(result["rotation_minutes"]) is not int or result["rotation_minutes"] not in (0, 5, 15, 30, 60):
        raise APIError("轮播间隔不正确")
    for group, key, low, high in [("weather", "temperature", -60, 70), ("environment", "temperature", -40, 85), ("environment", "humidity", 0, 100)]:
        v = clean_string(result[group][key], 8, key)
        if v:
            try:
                if not low <= float(v) <= high:
                    raise ValueError()
            except ValueError:
                raise APIError("温湿度数值超出有效范围")
        result[group][key] = v
    result["weather"]["city"] = clean_string(result["weather"]["city"], 14, "城市")
    result["weather"]["condition"] = clean_string(result["weather"]["condition"], 16, "天气")
    result["rotation_anchor"] = int(time.time())
    return result


class Store:
    def __init__(self, directory):
        self.directory = Path(directory)
        self.directory.mkdir(parents=True, exist_ok=True)
        self.frames = self.directory / "frames"
        self.frames.mkdir(exist_ok=True)
        self.lock = threading.RLock()
        self.db = sqlite3.connect(self.directory / "ink.sqlite3", check_same_thread=False)
        self.db.row_factory = sqlite3.Row
        self.db.executescript("""
            PRAGMA journal_mode=WAL;
            CREATE TABLE IF NOT EXISTS state (id INTEGER PRIMARY KEY, version INTEGER, config TEXT);
            CREATE TABLE IF NOT EXISTS tasks (id INTEGER PRIMARY KEY AUTOINCREMENT, title TEXT, deadline TEXT, high INTEGER, done INTEGER);
            CREATE TABLE IF NOT EXISTS commands (id TEXT PRIMARY KEY, digest TEXT, receipt TEXT);
        """)
        if not self.db.execute("SELECT 1 FROM state").fetchone():
            self.db.execute("INSERT INTO state VALUES(1,1,?)", (json.dumps(DEFAULT, ensure_ascii=False),))
            today = datetime.now(ZONE).date()
            for title, offset, high in [("完成墨水屏黑红双色点屏", 0, True), ("整理 MQTT 消息与回执字段", 0, False), ("核对中文任务的字号与排版", 0, False), ("实现自然语言提案确认", 1, True), ("记录电池独立供电测试", 2, False)]:
                self.db.execute("INSERT INTO tasks(title,deadline,high,done) VALUES(?,?,?,0)", (title, (today + timedelta(days=offset)).isoformat(), high))
            self.db.commit()

    def snapshot(self):
        with self.lock:
            row = self.db.execute("SELECT * FROM state WHERE id=1").fetchone()
            config = json.loads(row["config"])
            selected = config["template"]
            if config["rotation_minutes"]:
                start = list(TEMPLATES).index(selected)
                step = max(0, int(time.time()) - config["rotation_anchor"]) // (config["rotation_minutes"] * 60)
                selected = list(TEMPLATES)[(start + step) % len(TEMPLATES)]
            tasks = [dict(t) for t in self.db.execute("SELECT * FROM tasks ORDER BY id")]
            for task in tasks:
                task["high"], task["done"] = bool(task["high"]), bool(task["done"])
            return {"version": row["version"], "config": config, "tasks": tasks,
                    "today": datetime.now(ZONE).date().isoformat(), "selected_template": selected,
                    "templates": TEMPLATES, "physical_device": "not_connected"}

    def mutate(self, path, body):
        command = body.get("command_id")
        if not isinstance(command, str) or not 1 <= len(command) <= 100:
            raise APIError("缺少有效 command_id")
        digest = sha256(json.dumps([path, body], sort_keys=True, ensure_ascii=False).encode()).hexdigest()
        with self.lock, self.db:
            self.db.execute("BEGIN IMMEDIATE")
            prior = self.db.execute("SELECT * FROM commands WHERE id=?", (command,)).fetchone()
            if prior:
                if prior["digest"] != digest:
                    raise APIError("相同命令编号不能用于不同内容", 409)
                return json.loads(prior["receipt"])
            version = self.db.execute("SELECT version FROM state WHERE id=1").fetchone()[0]
            if type(body.get("expected_version")) is not int or body["expected_version"] != version:
                raise APIError("内容已变化，请先重新载入再保存", 409)
            if path == "/api/display":
                config = json.loads(self.db.execute("SELECT config FROM state WHERE id=1").fetchone()[0])
                patch = body.get("config")
                if not isinstance(patch, dict):
                    raise APIError("缺少展示配置")
                config = config_patch(config, patch)
                self.db.execute("UPDATE state SET config=? WHERE id=1", (json.dumps(config, ensure_ascii=False),))
            else:
                match = re.fullmatch(r"/api/tasks(?:/(\d+))?(/delete)?", path)
                if not match:
                    raise APIError("操作不存在", 404)
                task_id = int(match[1]) if match[1] else None
                if task_id and not self.db.execute("SELECT 1 FROM tasks WHERE id=?", (task_id,)).fetchone():
                    raise APIError("任务不存在", 404)
                if match[2]:
                    self.db.execute("DELETE FROM tasks WHERE id=?", (task_id,))
                else:
                    task = body.get("task")
                    if not isinstance(task, dict) or set(task) - {"title", "deadline", "high", "done"}:
                        raise APIError("任务字段不正确")
                    if any(flag in task and type(task[flag]) is not bool for flag in ("high", "done")):
                        raise APIError("任务状态必须为布尔值")
                    if task_id:
                        task = dict(self.db.execute("SELECT * FROM tasks WHERE id=?", (task_id,)).fetchone()) | task
                    else:
                        task = {"deadline": None, "high": False, "done": False} | task
                        if self.db.execute("SELECT COUNT(*) FROM tasks").fetchone()[0] >= 50:
                            raise APIError("最多保存 50 条任务")
                    title = clean_string(task.get("title"), 80, "任务标题", False)
                    deadline = task.get("deadline") or None
                    if deadline:
                        try:
                            deadline = datetime.strptime(deadline, "%Y-%m-%d").date().isoformat()
                        except (TypeError, ValueError):
                            raise APIError("截止日期不正确")
                    if task["high"] not in (True, False) or task["done"] not in (True, False):
                        raise APIError("任务状态不正确")
                    if task_id:
                        self.db.execute("UPDATE tasks SET title=?,deadline=?,high=?,done=? WHERE id=?", (title, deadline, task["high"], task["done"], task_id))
                    else:
                        self.db.execute("INSERT INTO tasks(title,deadline,high,done) VALUES(?,?,?,?)", (title, deadline, task["high"], task["done"]))
            self.db.execute("UPDATE state SET version=version+1 WHERE id=1")
            receipt = {"ok": True, "version": version + 1}
            self.db.execute("INSERT INTO commands VALUES(?,?,?)", (command, digest, json.dumps(receipt)))
            return receipt

    def frame(self, template=None):
        state = self.snapshot()
        if template:
            if template not in TEMPLATES:
                raise APIError("版式不存在")
            state["selected_template"] = template
        image = render(state)
        digest = sha256(image.tobytes()).hexdigest()
        png_path = self.frames / (digest + ".png")
        if not png_path.exists():
            temp = self.frames / (digest + ".tmp-" + str(threading.get_ident()))
            image.save(temp, format="PNG")
            temp.replace(png_path)
        return state, image, digest


class Handler(BaseHTTPRequestHandler):
    server_version = "MoxuLAN/2"

    def reply(self, content, kind="application/json; charset=utf-8", code=200, headers=None):
        if isinstance(content, (dict, list)):
            content = json.dumps(content, ensure_ascii=False).encode()
        self.send_response(code)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(content)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        for key, value in (headers or {}).items():
            self.send_header(key, str(value))
        self.end_headers()
        self.wfile.write(content)

    def do_GET(self):
        try:
            parsed = urlsplit(self.path)
            path = parsed.path
            store = self.server.store
            if path == "/api/state":
                self.reply(store.snapshot() | {"preview_client": getattr(self.server, "preview_client", None)})
            elif path in ("/api/preview.png", "/api/device/manifest", "/api/device/preview.bin", "/api/device/planes.bin"):
                state, image, digest = store.frame(parse_qs(parsed.query).get("template", [None])[0])
                headers = {"ETag": '"' + digest + '"', "X-State-Version": state["version"], "X-Template": list(TEMPLATES).index(state["selected_template"])}
                if path == "/api/device/preview.bin":
                    self.server.preview_client = {"last_seen": int(time.time()), "address": self.client_address[0], "received_version": state["version"]}
                if self.headers.get("If-None-Match") == headers["ETag"]:
                    self.reply(b"", code=304, headers=headers)
                elif path == "/api/device/manifest":
                    self.reply({"state_version": state["version"], "render_id": digest, "content_hash": digest,
                                "width": 880, "height": 528, "template": state["selected_template"],
                                "png_url": "/frames/" + digest + ".png", "planes_url": "/api/device/planes.bin?hash=" + digest,
                                "plane_bytes": 58080, "plane_order": ["black", "red"], "bit_order": "MSB-first", "ink_bit": 0,
                                "device_status": "not_connected"}, headers=headers)
                elif path == "/api/device/preview.bin":
                    rgba = image.resize((528, 317)).convert("RGBA").tobytes("raw", "BGRA")
                    header = struct.pack("<4sHHIIII", b"INK2", 528, 317, state["version"], len(rgba), zlib.crc32(rgba), list(TEMPLATES).index(state["selected_template"]))
                    self.reply(header + rgba, "application/octet-stream", headers=headers)
                elif path == "/api/device/planes.bin":
                    requested = parse_qs(parsed.query).get("hash", [digest])[0]
                    if requested != digest:
                        frame = store.frames / (requested + ".png")
                        if not re.fullmatch(r"[a-f0-9]{64}", requested) or not frame.is_file():
                            raise APIError("帧不存在", 404)
                        from PIL import Image
                        image = Image.open(frame).convert("RGB")
                    self.reply(planes(image), "application/octet-stream", headers={"X-Content-SHA256": requested})
                else:
                    self.reply((store.frames / (digest + ".png")).read_bytes(), "image/png", headers=headers)
            elif re.fullmatch(r"/frames/[a-f0-9]{64}\.png", path):
                file = store.frames / path.rsplit("/", 1)[1]
                if not file.is_file():
                    raise APIError("帧不存在", 404)
                self.reply(file.read_bytes(), "image/png")
            elif path in ("/", "/app.js", "/style.css"):
                file = ROOT / "web" / {"/": "index.html", "/app.js": "app.js", "/style.css": "style.css"}[path]
                kind = {".html": "text/html; charset=utf-8", ".js": "text/javascript; charset=utf-8", ".css": "text/css; charset=utf-8"}[file.suffix]
                self.reply(file.read_bytes(), kind)
            else:
                raise APIError("页面不存在", 404)
        except APIError as e:
            self.reply({"error": e.message}, code=e.code)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def do_POST(self):
        try:
            origin = self.headers.get("Origin")
            if origin and urlsplit(origin).netloc != self.headers.get("Host"):
                raise APIError("来源不匹配", 403)
            if self.headers.get_content_type() != "application/json":
                raise APIError("请使用 JSON 提交")
            length = int(self.headers.get("Content-Length", "0"))
            if not 0 < length <= 65536:
                raise APIError("请求长度不正确")
            body = json.loads(self.rfile.read(length))
            if not isinstance(body, dict):
                raise APIError("请求内容必须为对象")
            if urlsplit(self.path).path == "/api/preview":
                state = self.server.store.snapshot()
                state["config"] = config_patch(state["config"], body.get("config", {}))
                state["selected_template"] = state["config"]["template"]
                stream = io.BytesIO()
                render(state).save(stream, format="PNG")
                self.reply(stream.getvalue(), "image/png")
                return
            self.reply(self.server.store.mutate(urlsplit(self.path).path, body))
        except APIError as e:
            self.reply({"error": e.message}, code=e.code)
        except (ValueError, UnicodeDecodeError, TypeError):
            self.reply({"error": "请求数据格式不正确"}, code=400)


class Server(ThreadingHTTPServer):
    daemon_threads = True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="0.0.0.0")
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--data-dir", default=str(ROOT / "data"))
    args = parser.parse_args()
    server = Server((args.host, args.port), Handler)
    server.store = Store(args.data_dir)
    print(f"墨序展示后台：http://127.0.0.1:{server.server_port} （手机与 RK3568 使用本机局域网 IP）", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()
        server.store.db.close()


if __name__ == "__main__":
    main()
