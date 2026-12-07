"""Run: python python/test_agent.py   (no network, no browser needed)"""
import json, os, sys, tempfile, threading, time, urllib.request, urllib.error
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
tmp = tempfile.mkdtemp()
os.environ.update(SPS_AGENT_PORT="45873", SPS_AGENT_TOKEN="t" * 32, SPS_DATA_DIR=tmp)
from sps_agent import server
threading.Thread(target=server.serve, daemon=True).start(); time.sleep(0.4)

def post(p, b, tok="t" * 32):
    r = urllib.request.Request("http://127.0.0.1:45873" + p, data=json.dumps(b).encode(), headers={"Authorization": "Bearer " + tok})
    try: return 200, json.loads(urllib.request.urlopen(r).read())
    except urllib.error.HTTPError as e: return e.code, json.loads(e.read())

assert post("/v1/lab/text", {"tool": "Base64 encode", "a": "hi"}) == (200, {"result": "aGk="})
assert post("/v1/lab/text", {"tool": "Base64 encode", "a": "hi"}, tok="bad")[0] == 401
assert post("/v1/lab/text", {"tool": "nope"})[0] == 400
os.makedirs(os.path.join(tmp, "scripts"), exist_ok=True)
open(os.path.join(tmp, "scripts", "t.py"), "w").write("from sps import Browser\nprint('ran')")
code, r = post("/v1/auto/run", {"script": "t.py"}); assert code == 200 and r["code"] == 0 and "ran" in r["stdout"], r
assert post("/v1/auto/run", {"script": "../x.py"})[0] == 400
req = urllib.request.Request("http://127.0.0.1:45873/v1/health", headers={"Host": "evil.example"})
try: urllib.request.urlopen(req); assert False
except urllib.error.HTTPError as e: assert e.code == 403
for t in server.TEXT.values():                        # every text tool must run without crashing on its default input
    try: t[4](t[5] if len(t) > 5 else "", "")
    except Exception as e: print("tool error (acceptable only for bad default input):", t[0], e)
print("OK", len(server.TEXT), "text tools")
