#!/usr/bin/env python3
"""Check an OpenAI-compatible LLM endpoint before installing/running 3dsLLM."""

from __future__ import annotations

import argparse
import json
import os
import sys
import urllib.error
import urllib.request
from typing import Any


def _request(base_url: str, path: str, *, timeout: float, api_key: str | None,
             payload: dict[str, Any] | None = None) -> tuple[int, Any]:
    base = base_url.rstrip("/")
    if not base.startswith(("http://", "https://")):
        raise ValueError("URL must begin with http:// or https://")
    if "/v1" in base:
        raise ValueError("Give the server base URL (for example http://192.168.1.20:1234), without /v1")
    data = json.dumps(payload).encode("utf-8") if payload is not None else None
    headers = {"Accept": "application/json", "User-Agent": "3dsLLM-preflight/1.0"}
    if data is not None:
        headers["Content-Type"] = "application/json"
    if api_key:
        headers["Authorization"] = f"Bearer {api_key}"
    req = urllib.request.Request(base + path, data=data, headers=headers)
    try:
        with urllib.request.urlopen(req, timeout=timeout) as response:
            raw = response.read(1024 * 1024 + 1)
            if len(raw) > 1024 * 1024:
                raise ValueError("Server response exceeded 1 MiB")
            return response.status, json.loads(raw.decode("utf-8"))
    except urllib.error.HTTPError as exc:
        detail = exc.read(512).decode("utf-8", errors="replace").strip()
        raise RuntimeError(f"HTTP {exc.code}: {detail or exc.reason}") from exc
    except urllib.error.URLError as exc:
        raise RuntimeError(f"connection failed: {exc.reason}") from exc
    except (TimeoutError, OSError) as exc:
        raise RuntimeError(f"connection failed: {exc}") from exc


def get_models(base_url: str, timeout: float, api_key: str | None) -> list[str]:
    _, body = _request(base_url, "/v1/models", timeout=timeout, api_key=api_key)
    data = body.get("data") if isinstance(body, dict) else None
    if not isinstance(data, list):
        raise RuntimeError("server replied, but response has no /v1/models data list")
    models = [entry["id"] for entry in data if isinstance(entry, dict) and isinstance(entry.get("id"), str)]
    if not models:
        raise RuntimeError("server replied, but returned no model IDs")
    return models


def chat_smoke(base_url: str, model: str, timeout: float, api_key: str | None) -> str:
    payload = {
        "model": model,
        "messages": [{"role": "user", "content": "Reply with OK."}],
        "stream": False,
        "max_tokens": 8,
        "temperature": 0,
    }
    _, body = _request(base_url, "/v1/chat/completions", timeout=timeout,
                       api_key=api_key, payload=payload)
    try:
        return body["choices"][0]["message"]["content"]
    except (TypeError, KeyError, IndexError) as exc:
        raise RuntimeError("server replied, but response has no choices[0].message.content") from exc


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("base_url", help="Server address, e.g. http://192.168.1.20:1234")
    parser.add_argument("--model", help="Model ID to verify or use for --chat")
    parser.add_argument("--chat", action="store_true", help="also send a tiny non-streaming chat request")
    parser.add_argument("--timeout", type=float, default=8.0, help="per-request timeout in seconds (default: 8)")
    args = parser.parse_args(argv)
    if args.timeout <= 0:
        parser.error("--timeout must be greater than zero")
    key = os.environ.get("OPENAI_API_KEY")
    try:
        models = get_models(args.base_url, args.timeout, key)
        print("PASS: server is reachable; GET /v1/models succeeded")
        print("Models:")
        for model in models:
            print(f"  - {model}")
        if args.model and args.model not in models:
            raise RuntimeError(f"configured model {args.model!r} was not returned by /v1/models")
        if args.chat:
            selected = args.model or models[0]
            reply = chat_smoke(args.base_url, selected, args.timeout, key)
            print(f"PASS: POST /v1/chat/completions succeeded for {selected!r}; reply: {reply[:200]!r}")
        return 0
    except (ValueError, RuntimeError) as exc:
        print(f"FAIL: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
