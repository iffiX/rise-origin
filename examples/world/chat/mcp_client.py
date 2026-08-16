# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""A small client for the MCP interface a running world hosts.

The world session can host an MCP server, which is how something outside
the process reaches in: list what tools the world offers, call one, and
read what it answers. A tool that takes a while answers ``pending`` with
an id, so a call polls ``get_result`` until the real answer lands.
"""

import base64
import json
import time
from typing import Dict, List, Optional

import requests

DEFAULT_ADDRESS = "http://127.0.0.1:8765/mcp"

# How long one call may take before it is given up on (unit: s).
CALL_TIMEOUT_S = 60.0


class WorldMcpClient:
    """One address of a running world's MCP interface."""

    def __init__(
        self, address: str = DEFAULT_ADDRESS, token: Optional[str] = None
    ) -> None:
        """Hold the address and the bearer token calls carry.

        Args:
            address: The MCP endpoint, such as
                ``"http://127.0.0.1:8765/mcp"``.
            token: The bearer token the interface asks for; None sends none.
        """
        self.address = address
        self.token = token

    def list_tools(self) -> List[Dict]:
        """Return the tools the world offers, each with its name and doc."""
        result = self._post("tools/list", {})
        return list(result.get("tools", []))

    def call_tool(
        self,
        name: str,
        arguments: Optional[Dict] = None,
        timeout_s: float = CALL_TIMEOUT_S,
    ):
        """Call one tool and return its answer, waiting out a pending one.

        Args:
            name: The tool name.
            arguments: The tool arguments; None sends an empty object.
            timeout_s: How long to keep waiting for a pending answer.
        """
        started = time.monotonic()
        inner = self._call_once(name, arguments or {}, timeout_s)
        while isinstance(inner, dict) and inner.get("status") == "pending":
            if time.monotonic() - started > timeout_s:
                raise RuntimeError(f"tool '{name}' stayed pending past {timeout_s:g} s")
            time.sleep(0.05)
            inner = self._call_once("get_result", {"id": inner["id"]}, timeout_s)
        if isinstance(inner, dict) and inner.get("ok") is False:
            raise RuntimeError(f"tool '{name}' failed: {inner.get('error')}")
        return inner

    def save_image(self, answer: Dict, path: str) -> str:
        """Write a picture a tool answered with and return where it went.

        Args:
            answer: What the tool answered, an image part.
            path: The file the picture is written to.
        """
        if not isinstance(answer, dict) or answer.get("type") != "image":
            raise RuntimeError(f"that answer carries no picture: {answer}")
        with open(path, "wb") as image:
            image.write(base64.b64decode(answer["data"]))
        return path

    def _call_once(self, name: str, arguments: Dict, timeout_s: float):
        """Post one tools/call and unwrap the answer it carries.

        A tool that answers with a picture hands back the image part as it
        stands, since its bytes ride base64 rather than the text field.
        """
        result = self._post(
            "tools/call", {"name": name, "arguments": arguments}, timeout_s
        )
        content = result.get("content", [])
        part = content[0] if content else {}
        text = part.get("text", "")
        if result.get("isError"):
            raise RuntimeError(f"tool '{name}' failed: {text}")
        if part.get("type") == "image":
            return part
        try:
            return json.loads(text)
        except ValueError:
            return text

    def _post(
        self, method: str, params: Dict, timeout_s: float = CALL_TIMEOUT_S
    ) -> Dict:
        """Post one json rpc call and return its result object."""
        headers = {"Content-Type": "application/json"}
        if self.token:
            headers["Authorization"] = f"Bearer {self.token}"
        payload = {"jsonrpc": "2.0", "id": 1, "method": method, "params": params}
        response = requests.post(
            self.address, json=payload, headers=headers, timeout=timeout_s
        )
        response.raise_for_status()
        return response.json().get("result", {})
