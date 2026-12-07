#!/usr/bin/env python3
"""Exports the page tools (JavaScript snippets) of the SPS Lab to ui/assets/lab_tools.json for the browser's Lab panel.
Text tools stay in Python (python/sps_agent/lab_core.py) and are served by the local agent."""
import json, os, sys
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(root, "python"))
from sps_agent import lab_core as L

tools = []
for cat, name, hint, kind, payload in L.PAGE_TOOLS:
    t = {"cat": cat, "name": name, "hint": hint, "kind": kind}
    if kind == "css": t["js"] = L._css(*payload)
    elif kind in ("js", "copy", "report", "save"): t["js"] = payload
    elif kind == "prompt": t["js"] = payload("\u0001ARG\u0001")      # placeholder replaced in the panel
    elif kind == "xray": t["js"] = L._J_XRAY
    tools.append(t)
text = []
for tt in L.TEXT_TOOLS:
    text.append({"name": tt[0], "hint": tt[1], "label_a": tt[2] or "Input", "label_b": tt[3] or "", "default": tt[5] if len(tt) > 5 else ""})
out = os.path.join(root, "ui", "assets", "lab_tools.js")   # a script, not JSON: fetch() of file:// is blocked in Chromium
open(out, "w", encoding="utf-8").write("window.LAB_DATA=" + json.dumps({"page": tools, "text": text}, ensure_ascii=False).replace("</", "<\\/") + ";")
print("page tools:", len(tools), " text tools:", len(text), "->", out)
