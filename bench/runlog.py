"""Append-only JSON-lines log so a long bench run can be stopped and resumed."""

import json
import os


class RunLog:
    def __init__(self, path: str):
        self.path = path
        self._done = {}
        self._points = []
        if os.path.exists(path):
            self._load()

    def _load(self):
        with open(self.path, "rb") as f:
            content = f.read()
        good = content[:content.rfind(b"\n") + 1]   # drop a partial last line (run killed mid-write)
        if len(good) != len(content):
            with open(self.path, "r+b") as f:
                f.truncate(len(good))
        for line in good.decode().splitlines():
            if not line.strip():
                continue
            entry = json.loads(line)
            self._done[entry["key"]] = True
            if "data" in entry:
                self._points.append(dict(entry["data"], key=entry["key"]))

    def _append(self, entry: dict):
        with open(self.path, "a") as f:
            f.write(json.dumps(entry) + "\n")
            f.flush()
            os.fsync(f.fileno())
        self._done[entry["key"]] = True

    def done(self, key: str) -> bool:
        return key in self._done

    def record(self, key: str, data: dict):
        self._append({"key": key, "data": data})
        self._points.append(dict(data, key=key))

    def skip(self, key: str, reason: str):
        self._append({"key": key, "skip": reason})

    def points(self) -> list:
        return list(self._points)
