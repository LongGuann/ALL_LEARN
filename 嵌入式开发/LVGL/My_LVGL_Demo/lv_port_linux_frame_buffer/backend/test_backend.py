#!/usr/bin/env python3
"""HTTP, persistence, frame protocol and real C-client integration checks."""
from copy import deepcopy
from datetime import datetime
from hashlib import sha256
import io
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import threading
import unittest
from urllib.error import HTTPError
from urllib.request import Request, urlopen
import zlib
from PIL import Image, ImageChops
from server import Store, Server, Handler, APIError, DEFAULT, config_patch
from render import TEMPLATES, planes


class QuietHandler(Handler):
    def log_message(self, *args):
        pass


class BackendTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temporary = tempfile.TemporaryDirectory(prefix="moxu-test-")
        cls.directory = Path(cls.temporary.name)
        cls.store = Store(cls.directory / "data")
        cls.server = Server(("127.0.0.1", 0), QuietHandler)
        cls.server.store = cls.store
        cls.thread = threading.Thread(target=cls.server.serve_forever, daemon=True)
        cls.thread.start()
        cls.url = f"http://127.0.0.1:{cls.server.server_port}"
        cls.counter = 0

    @classmethod
    def tearDownClass(cls):
        cls.server.shutdown()
        cls.server.server_close()
        cls.thread.join()
        cls.store.db.close()
        cls.temporary.cleanup()

    def request(self, path, body=None, headers=None):
        request = Request(self.url + path, json.dumps(body, ensure_ascii=False).encode() if body is not None else None,
                          headers={"Content-Type": "application/json"} | (headers or {}))
        try:
            with urlopen(request, timeout=12) as response:
                return response.status, response.headers, response.read()
        except HTTPError as error:
            result = error.code, error.headers, error.read()
            error.close()
            return result

    def write(self, path, body):
        self.__class__.counter += 1
        return self.request(path, body | {"expected_version": self.store.snapshot()["version"], "command_id": "test-" + str(self.counter)})

    def test_01_atomic_commands_and_persistence(self):
        state = self.store.snapshot()
        body = {"command_id": "fixed-id", "expected_version": state["version"], "config": {"title": "毕业设计 · 联网桌面"}}
        self.assertEqual(self.request("/api/display", body)[0], 200)
        self.assertEqual(self.request("/api/display", body)[0], 200)
        self.assertEqual(self.store.snapshot()["version"], state["version"] + 1)
        self.assertEqual(self.request("/api/display", body | {"config": {"title": "different"}})[0], 409)
        self.assertEqual(self.request("/api/display", body | {"command_id": "stale"})[0], 409)
        again = Store(self.directory / "data")
        self.assertEqual(again.snapshot()["config"]["title"], "毕业设计 · 联网桌面")
        self.assertEqual(again.mutate("/api/display", body)["version"], state["version"] + 1)
        again.db.close()

    def test_02_all_templates_and_draft_is_read_only(self):
        state = self.store.snapshot()
        for key in TEMPLATES:
            status, _, data = self.request("/api/preview", {"config": {"template": key, "note": "多模块中文内容\n确认后发布，不改变草稿之前的数据。"}})
            self.assertEqual(status, 200)
            image = Image.open(io.BytesIO(data)).convert("RGB")
            self.assertEqual(image.size, (880, 528))
            colors = {color for _, color in image.getcolors(880 * 528)}
            self.assertLessEqual(colors, {(255, 255, 255), (0, 0, 0), (180, 45, 37)})
        self.assertEqual(self.store.snapshot(), state)

    def test_03_manifest_immutable_frames_and_bitplanes(self):
        status, _, data = self.request("/api/device/manifest")
        self.assertEqual(status, 200)
        manifest = json.loads(data)
        original = self.request(manifest["png_url"])[2]
        self.write("/api/display", {"config": {"template": "note"}})
        self.assertEqual(self.request(manifest["png_url"])[2], original)
        raw = self.request(manifest["planes_url"])[2]
        self.assertEqual(len(raw), 116160)
        image = Image.open(io.BytesIO(original)).convert("RGB")
        self.assertEqual(raw, planes(image))
        pixels = image.load()
        for y in range(0, 528, 17):
            for x in range(0, 880, 11):
                index, bit = y * 110 + x // 8, 1 << (7 - x % 8)
                self.assertEqual(bool(raw[index] & bit), pixels[x, y] != (0, 0, 0))
                self.assertEqual(bool(raw[58080 + index] & bit), pixels[x, y] != (180, 45, 37))

    def test_04_raw_frame_crc_and_conditional_download(self):
        status, headers, raw = self.request("/api/device/preview.bin")
        self.assertEqual(status, 200)
        magic, width, height, version, length, crc, layout = struct.unpack("<4sHHIIII", raw[:24])
        self.assertEqual((magic, width, height, length), (b"INK2", 528, 317, 528 * 317 * 4))
        self.assertEqual(len(raw), 24 + length)
        self.assertEqual(zlib.crc32(raw[24:]), crc)
        self.assertEqual(version, self.store.snapshot()["version"])
        self.assertEqual(self.request("/api/device/preview.bin", headers={"If-None-Match": headers["ETag"]})[0], 304)

    def test_05_crud_capacity_and_validation(self):
        count = len(self.store.snapshot()["tasks"])
        self.assertEqual(self.write("/api/tasks", {"task": {"title": "检查任意中文字体：温湿度测试", "high": True, "deadline": None}})[0], 200)
        task_id = self.store.snapshot()["tasks"][-1]["id"]
        self.assertEqual(self.write(f"/api/tasks/{task_id}", {"task": {"done": True}})[0], 200)
        self.assertTrue(self.store.snapshot()["tasks"][-1]["done"])
        self.assertEqual(self.write(f"/api/tasks/{task_id}/delete", {})[0], 200)
        self.assertEqual(len(self.store.snapshot()["tasks"]), count)
        for value in [{"template": "unknown"}, {"task_limit": 99}, {"modules": {"weather": 1}}, {"weather": {"temperature": "nan"}}, {"environment": {"humidity": "101"}}, {"rotation_minutes": 1}]:
            self.assertEqual(self.write("/api/display", {"config": value})[0], 400)
        self.assertEqual(self.write("/api/tasks", {"task": {"title": "x" * 81}})[0], 400)
        self.assertEqual(self.write("/api/tasks", {"task": {"title": "valid", "deadline": "2026-02-31"}})[0], 400)
        isolated = Store(self.directory / "capacity")
        for i in range(45):
            isolated.mutate("/api/tasks", {"command_id": str(i), "expected_version": isolated.snapshot()["version"], "task": {"title": "容量检查"}})
        with self.assertRaises(APIError):
            isolated.mutate("/api/tasks", {"command_id": "overflow", "expected_version": isolated.snapshot()["version"], "task": {"title": "超出容量"}})
        self.assertEqual(len(isolated.snapshot()["tasks"]), 50)
        isolated.db.close()

    def test_06_rotation_and_module_changes(self):
        prior = self.store.snapshot()
        self.assertEqual(self.write("/api/display", {"config": {"template": "dashboard", "modules": {"weather": False, "environment": False}, "rotation_minutes": 5}})[0], 200)
        self.assertFalse(self.store.snapshot()["config"]["modules"]["weather"])
        with self.store.lock, self.store.db:
            config = self.store.snapshot()["config"]
            config["rotation_anchor"] -= 300
            self.store.db.execute("UPDATE state SET config=? WHERE id=1", (json.dumps(config),))
        self.assertEqual(self.store.snapshot()["selected_template"], "tasks")
        self.write("/api/display", {"config": {"rotation_minutes": 0, "template": "dashboard"}})

    def test_07_real_c_client_and_offline_cache(self):
        project = ROOT = Path(__file__).resolve().parents[1]
        binary = project / "ink-simulator"
        if not binary.exists():
            self.skipTest("Run make simulator first")
        cache = self.directory / "client-cache.bin"
        output = self.directory / "client-shots"
        environment = os.environ | {"INK_BACKEND_URL": self.url, "INK_CACHE_PATH": str(cache)}
        result = subprocess.run([str(binary), "--remote-cycle", str(output)], cwd=project, env=environment, capture_output=True, text=True, timeout=45)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(len(list(output.glob("*.png"))), 4)
        self.assertTrue(cache.is_file())
        screenshot = Image.open(output / "remote-3.png").convert("RGB").crop((226, 198, 754, 515))
        png = self.request("/api/preview.png")[2]
        expected = Image.open(io.BytesIO(png)).convert("RGB").resize((528, 317))
        self.assertIsNone(ImageChops.difference(screenshot, expected).getbbox())
        self.assertEqual(self.store.snapshot()["selected_template"], "note")
        # Same cache is available immediately, before any network round trip.
        result = subprocess.run([str(binary), "--cache-shot", str(self.directory / "cached.png")], cwd=project, env=environment, capture_output=True, text=True, timeout=12)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        cached = Image.open(self.directory / "cached.png").convert("RGB").crop((226, 198, 754, 515))
        self.assertIsNone(ImageChops.difference(cached, screenshot).getbbox())
        cache.write_bytes(b"invalid partial download")
        result = subprocess.run([str(binary), "--cache-shot", str(self.directory / "bad.png")], cwd=project, env=environment, capture_output=True, text=True, timeout=12)
        self.assertNotEqual(result.returncode, 0)


if __name__ == "__main__":
    unittest.main(verbosity=2)
