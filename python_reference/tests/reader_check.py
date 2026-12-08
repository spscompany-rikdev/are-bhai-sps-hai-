"""Reader mode must work inside the page and send nothing anywhere (it used to open readability.com, a service that no longer exists).
Runs in its own process with its own window.  Exit code 0 = pass."""
import os, sys, tempfile
os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
os.environ.setdefault("QTWEBENGINE_CHROMIUM_FLAGS", "--no-sandbox --disable-gpu")
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src"))
os.environ["HOME"] = tempfile.mkdtemp(prefix="spshome_"); os.environ["USERPROFILE"] = os.environ["HOME"]
os.environ["SPS_DISABLE_UPDATER"] = "1"
sys.argv = ["sps"]
import SPS_BROWSER as S
from PyQt6.QtWidgets import QApplication
from PyQt6.QtCore import QEventLoop, QTimer, QUrl
from PyQt6.QtWebEngineWidgets import QWebEngineView

def wait(ms):
    l = QEventLoop(); QTimer.singleShot(ms, l.quit); l.exec()

S.MainWindow._ask_username_once = lambda self, *a, **k: None
app = QApplication.instance() or QApplication(["sps"])
w = S.MainWindow("Default"); w.show(); wait(500)
b = QWebEngineView(); b.resize(600, 400); b.show()
w.tabs.currentWidget = lambda: b
b.setHtml("<title>Reader demo</title><nav>menu menu</nav><article><h1>Big title</h1><p>First paragraph of the story.</p><p>Second paragraph of the story.</p></article><footer>ads ads</footer>")

def js(code):
    res = []; b.page().runJavaScript(code, lambda r: res.append(r))
    for _ in range(40):
        if res: break
        wait(50)
    return res[0] if res else None

for _ in range(100):
    if js("document.title") == "Reader demo": break
    wait(100)
def check(cond, msg):
    if not cond:
        print("FAIL:", msg); os._exit(1)
check(js("document.title") == "Reader demo", "test page did not load")
before = b.url().toString(); w._reading_mode = False
w.toggle_reader_mode(); wait(300)
check(w._reading_mode, "reader mode did not switch on")
check(b.url().toString() == before, "reader mode navigated away (it must stay in the page)")
text = js("document.getElementById('sps-reader') ? document.getElementById('sps-reader').innerText : ''") or ""
check("First paragraph" in text and "Second paragraph" in text and "Reader demo" in text, "article text missing: %r" % text)
check("ads ads" not in text and "menu menu" not in text, "menu/footer leaked into the reader view")
w.toggle_reader_mode(); wait(300)
check(not w._reading_mode, "reader mode did not switch off")
check(not js("!!document.getElementById('sps-reader')"), "reader view was not removed")
check(b.url().toString() == before, "url changed")
print("reader mode OK"); os._exit(0)
