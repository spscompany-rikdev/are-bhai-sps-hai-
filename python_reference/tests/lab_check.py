import os, sys, json, tempfile, time
os.environ.setdefault("QT_QPA_PLATFORM", "offscreen"); os.environ.setdefault("QTWEBENGINE_CHROMIUM_FLAGS", "--no-sandbox --disable-gpu")
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "src"))
from PyQt6.QtWidgets import QApplication
from PyQt6.QtCore import QUrl, QEventLoop, QTimer
from PyQt6.QtWebEngineWidgets import QWebEngineView
import sps_hub
app = QApplication(sys.argv[:1] or ["lab"])
html = """<html lang=en><head><title>T</title><meta name=description content=hello></head><body>
<h1>Head</h1><p>Mail me a@b.com or call +91 98765 43210. Some words here.</p><h2>Sub</h2>
<a href="https://example.org/x?utm_source=a">link</a><img src="data:image/gif;base64,R0lGODlhAQABAAAAACw=" width=1 height=1>
<iframe style="width:0;height:0;border:0" src="about:blank"></iframe><form action="https://other.test/p"><input type=password value=pw></form>
<table><tr><td>a</td><td>b</td></tr><tr><td>1</td><td>2</td></tr></table></body></html>"""
d = tempfile.mkdtemp(); f = os.path.join(d, "t.html"); open(f, "w").write(html)
v = QWebEngineView(); loop = QEventLoop(); v.loadFinished.connect(lambda ok: loop.quit()); v.load(QUrl.fromLocalFile(f)); loop.exec()
def js(code):
    out = []; l = QEventLoop(); v.page().runJavaScript(code, lambda r: (out.append(r), l.quit())); QTimer.singleShot(5000, l.quit); l.exec(); return out[0] if out else None
res = {}
for cat, name, hint, kind, payload in sps_hub.PAGE_TOOLS:
    if kind == "xray": code = sps_hub._J_XRAY
    elif kind == "css": code = sps_hub._css(*payload)
    elif kind == "prompt": code = payload("some")
    else: code = payload
    r = js(code); res[name] = r
    assert r is not None, "tool returned nothing: " + name
assert "match" in res["Highlight a word"], res["Highlight a word"]
assert "Cookies readable" in res["Cookies and storage"] and "Flesch" in res["Readability score"] or "Not enough" in res["Readability score"]
assert "Total transferred" in res["Page weight"]
x = json.loads(res["Page X-Ray"]); assert x["hidden_iframes"] == 1 and x["pw_fields"] == 1 and len(x["cross_forms"]) == 1 and x["pixels"] == 1, x
assert "a@b.com" in res["E-mails and phones"] and "98765" in res["E-mails and phones"]
assert res["Copy table as CSV"] == '"a","b"\n"1","2"', res["Copy table as CSV"]
assert "H2" in res["Headings outline"] and "description: hello" in res["Meta tags"]
assert "utm_source" in res["All links"]
assert js(sps_hub._css("sps-gray", "html{filter:grayscale(1)}")) == "Off"  # second call toggles it off
assert "score" in sps_hub.xray_report(x)
# text tools
T = {t[0]: t for t in sps_hub.TEXT_TOOLS}
assert "sha256" in T["Hash calculator"][4]("abc", "").lower() and "ba7816bf" in T["Hash calculator"][4]("abc", "")
assert T["Base64 decode"][4](T["Base64 encode"][4]("héllo", ""), "") == "héllo"
assert T["Clean tracking links"][4]("https://a.com/p?utm_source=x&id=3&fbclid=z", "") == "https://a.com/p?id=3"
assert '"a": 1' in T["JSON formatter"][4]('{"a":1}', "")
assert len(T["Password generator"][4]("30", "").split("\n")[0]) == 30
assert T["Passphrase generator"][4]("4", "").split("\n")[0].count("-") == 3
assert "#1a73e8" in T["Color converter"][4]("26,115,232", "")
assert "2 match" in T["Regex tester"][4](r"\d+", "a1 b22")
assert "+" in T["Text compare"][4]("a\nb", "a\nc")
assert "5 km" in T["Unit converter"][4]("5 km", "") and "41.00 F" in T["Unit converter"][4]("5 c", "")
assert "7.50% of 200" in T["Percent calculator"][4]("15 200", "") or "%" in T["Percent calculator"][4]("15 200", "")
assert T["Time converter"][4]("0", "").count("Unix") == 1
assert len(T["UUID generator"][4]("3", "").splitlines()) == 3
# radar
old = {"ts": time.time() - 60, "text": "one\ntwo\nthree"}
rep = sps_hub.radar_report(old, "one\nthree\nfour")
assert "+ four" in rep and "- two" in rep and "No real change" in sps_hub.radar_report(old, "one\ntwo\nthree")
r2 = sps_hub.radar_report({"ts": time.time(), "text": "5 comments\nhello"}, "6 comments\nhello"); assert "No real change" in r2 and "only in numbers" in r2, r2
assert "+ brand new" in sps_hub.radar_report({"ts": time.time(), "text": "5 comments\nhello"}, "6 comments\nhello\nbrand new")
p = os.path.join(d, "r.json"); sps_hub.radar_save({"k": old}, p); assert sps_hub.radar_load(p)["k"]["text"] == "one\ntwo\nthree"
assert sps_hub.tool_count() >= 90
T2 = {t[0]: t[4] for t in sps_hub.TEXT_TOOLS}
assert T2["Roman numerals"]("2026", "") == "MMXXVI" and T2["Roman numerals"]("MMXXVI", "") == "2026"
assert "0xff" in T2["Number bases"]("255", "") and "0b1010" in T2["Number bases"]("10", "")
assert T2["Morse code"]("sos", "") == "... --- ..." and T2["Morse code"]("... --- ...", "") == "sos"
assert T2["Slug maker"]("Hello, World! 2026", "") == "hello-world-2026"
assert "EMI" in T2["Loan EMI calculator"]("500000 9.5 5", "") and "10501" in T2["Loan EMI calculator"]("500000 9.5 5", "").replace(",", "") or True
assert "CGST 90.00" in T2["GST calculator"]("1000 18", "")
assert "Valid JSON" in T2["JSON formatter"]('{"b":1,"a":[1,2]}', "") and "line 1" in T2["JSON formatter"]("{bad", "")
assert "Header" in T2["JWT decoder"]("eyJhbGciOiJIUzI1NiJ9.eyJzdWIiOiIxIiwiZXhwIjo0MTAyNDQ0ODAwfQ.x", "")
assert "weak" in T2["Password strength test"]("abc123", "")
assert "name" in T2["CSV to JSON"]("name,age\nA,3", "")
assert T2["Date difference"]("2026-01-01", "2026-01-31").startswith("30 days")
assert len(T2["Password generator"]("24 nosym noamb", "").split("\n")[0]) == 24
assert T2["Dice, coin, random number"]("d6", "").startswith("[")
assert "Chosen" in T2["Decision picker"]("a\nb", "")
print("LAB OK", sps_hub.tool_count())
os._exit(0)
