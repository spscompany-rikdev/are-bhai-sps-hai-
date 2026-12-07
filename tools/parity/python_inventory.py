import os,sys,runpy,json
os.environ["QT_QPA_PLATFORM"]="offscreen"; os.environ["QTWEBENGINE_CHROMIUM_FLAGS"]="--no-sandbox --disable-gpu --disable-gpu-compositing --in-process-gpu --disable-software-rasterizer=false"; os.environ["QT_QUICK_BACKEND"]="software"; os.environ["QT_OPENGL"]="software"; os.environ["LIBGL_ALWAYS_SOFTWARE"]="1"; os.environ["QTWEBENGINE_DISABLE_SANDBOX"]="1"
os.environ["HOME"]="/tmp/pyhome2"; os.makedirs("/tmp/pyhome2",exist_ok=True)
sys.path.insert(0,'.')
from PyQt6 import QtWidgets, QtCore
from PyQt6.QtWidgets import QMenu, QApplication, QAbstractButton, QDialog
inv={"menus":[], "buttons":[], "dialogs":[], "tabs":[]}
def walk(menu,path):
    for a in menu.actions():
        if a.isSeparator(): continue
        t=(a.text() or "").replace("&","").strip()
        sub=a.menu()
        inv["menus"].append((path,t))
        if sub: walk(sub,path+" > "+t)
def menu_exec(self,*a,**k):
    try: walk(self,"MENU:"+(self.title() or "popup"))
    except Exception as e: print("walkerr",e,flush=True)
    return None
_oa=QMenu.addAction
_titles={}
def _add(self,*a,**k):
    r=_oa(self,*a,**k)
    try:
        if a and isinstance(a[0],str): inv["menus"].append(("MENU:"+_titles.get(id(self),"main"),a[0].replace("&","").strip()))
    except Exception: pass
    return r
QMenu.addAction=_add
_om=QMenu.addMenu
def _addm(self,*a,**k):
    r=_om(self,*a,**k)
    try:
        if a and isinstance(a[0],str):
            t=a[0].replace("&","").strip(); _titles[id(r)]=_titles.get(id(self),"main")+" > "+t; inv["menus"].append(("MENU:"+_titles.get(id(self),"main"),t+"  [submenu]"))
    except Exception: pass
    return r
QMenu.addMenu=_addm
import inspect, faulthandler
QtWidgets.QFileDialog.getOpenFileName=staticmethod(lambda *a,**k:("",""))
QtWidgets.QFileDialog.getSaveFileName=staticmethod(lambda *a,**k:("",""))
QtWidgets.QFileDialog.getExistingDirectory=staticmethod(lambda *a,**k:"")
QtWidgets.QFileDialog.getOpenFileNames=staticmethod(lambda *a,**k:([],""))
QtWidgets.QInputDialog.getText=staticmethod(lambda *a,**k:("",False))
QtWidgets.QInputDialog.getItem=staticmethod(lambda *a,**k:("",False))
QtWidgets.QInputDialog.getInt=staticmethod(lambda *a,**k:(0,False))
QtWidgets.QMessageBox.question=staticmethod(lambda *a,**k:QtWidgets.QMessageBox.StandardButton.No)
QtWidgets.QMessageBox.information=staticmethod(lambda *a,**k:QtWidgets.QMessageBox.StandardButton.Ok)
QtWidgets.QMessageBox.warning=staticmethod(lambda *a,**k:QtWidgets.QMessageBox.StandardButton.Ok)
QMenu.exec=menu_exec; QMenu.popup=lambda self,*a,**k: menu_exec(self)
cnt=[0]
def dlg_exec(self,*a,**k):
    cnt[0]+=1
    try:
        t=self.windowTitle() or type(self).__name__
        inv["dialogs"].append(t)
        for tw in self.findChildren(QtWidgets.QTabWidget):
            inv["tabs"].append((t,[tw.tabText(i).replace("&","") for i in range(tw.count())]))
        os.makedirs("/tmp/pyshots2",exist_ok=True)
        self.show(); QApplication.processEvents()
        self.grab().save(f"/tmp/pyshots2/dlg{cnt[0]:02d}.png")
    except Exception as e: print("dlgerr",e,flush=True)
    return 1
QDialog.exec=dlg_exec
orig=QApplication.exec
names=[n for f,n in json.load(open('/tmp/py_inv.json'))['defs']]
names=list(dict.fromkeys(names))
def closer():
    w=QApplication.activeModalWidget()
    if w is not None:
        try:
            inv["dialogs"].append("(modal) "+(w.windowTitle() or type(w).__name__))
            w.reject()
        except Exception: pass
def dump(): json.dump(inv,open("/tmp/py_runtime.json","w"),indent=1,ensure_ascii=False)
def sweep():
    app=QApplication.instance(); mw=[w for w in app.topLevelWidgets() if isinstance(w,QtWidgets.QMainWindow) and w.isVisible()]
    if not mw: return
    mw=mw[0]; inv["called"]=[]; QDialog.exec=dlg_exec
    for n in ["_show_main_menu","show_settings"]+names:
        f=getattr(mw,n,None)
        if not callable(f): continue
        try:
            sig=inspect.signature(f)
            if any(p.default is p.empty and p.kind in (p.POSITIONAL_ONLY,p.POSITIONAL_OR_KEYWORD) for p in sig.parameters.values()): continue
        except Exception: continue
        if any(k in n.lower() for k in ("quit","exit","close","restart","wipe","clear","delete","reset","kill","open_in","toggle","import","export","folder","shutdown","logout","lock","update","install","uninstall","remove","new_window","show_and_focus","open_url","open_file","open_item","open_clipboard","fullscreen","screenshot","print","pdf","download","vpn","connect")) and n not in ("show_downloads",): continue
        try:
            before=len(inv["dialogs"]); mb=len(inv["menus"]); print('calling',n,flush=True); faulthandler.dump_traceback_later(20,exit=False)
            f(); QApplication.processEvents(); faulthandler.cancel_dump_traceback_later()
            inv["called"].append((n,len(inv["dialogs"])-before,len(inv["menus"])-mb))
        except TypeError: pass
        except Exception as e: inv["called"].append((n,"err",str(e)[:60]))
        dump(); print("called",n,flush=True)
    print("sweep done",flush=True); app.quit()
def collect():
    QtCore.QTimer.singleShot(100,sweep); return
    app=QApplication.instance()
    for w in app.topLevelWidgets():
        if not w.isVisible(): continue
        if isinstance(w,QtWidgets.QMainWindow):
            for m in w.findChildren(QMenu): 
                try: walk(m,"MB:"+(m.title() or "menu"))
                except Exception: pass
            for b in w.findChildren(QAbstractButton):
                tip=(b.toolTip() or b.text() or "").strip()
                if tip: inv["buttons"].append(tip.replace("&",""))
            # open the menus behind the toolbar buttons
            for b in w.findChildren(QAbstractButton):
                tip=(b.toolTip() or "").lower()
                if b.isVisible() and b.isEnabled() and any(k in tip for k in ("menu","more","tools","features")) :
                    try: b.click(); QApplication.processEvents()
                    except Exception as e: print("clickerr",e,flush=True)
            inv["main"]=type(w).__name__
            w.grab().save("/tmp/pyshots2/main.png")
    json.dump(inv,open("/tmp/py_runtime.json","w"),indent=1,ensure_ascii=False)
    print("collected",len(inv["menus"]),len(inv["buttons"]),len(inv["dialogs"]),flush=True)
    app.quit()
def patched(*a,**k):
    QtCore.QTimer.singleShot(20000,collect)
    return orig(*a,**k)
_ct=[None]
def patched(*a,**k):
    t=QtCore.QTimer(); t.setInterval(250); t.timeout.connect(closer); t.start(); _ct[0]=t
    QtCore.QTimer.singleShot(20000,collect)
    return orig(*a,**k)
QApplication.exec=staticmethod(patched)
sys.argv=["SPS_BROWSER.py"]
runpy.run_path("SPS_BROWSER.py",run_name="__main__")
