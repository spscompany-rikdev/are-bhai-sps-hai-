# Side-by-side parity check (Python browser vs CEF browser)
1. `python_inventory.py` runs the REAL Python browser offscreen (PyQt6, software rendering), opens its main menu, Settings and ~100 dialog functions, and writes every menu item, button tooltip, dialog title and tab title to `/tmp/py_runtime.json`. Run it from `python_reference/src` (it needs `/tmp/py_inv.json`, produced by the extraction snippet in docs/PARITY_REPORT.md).
2. `cef_inventory.js` loads the CEF UI pages in headless Chromium with a mocked bridge and writes the palette, side-panel menu and every label to `/tmp/cef_runtime.json`.
3. Compare the two lists (the matching snippet is in docs/PARITY_REPORT.md) and triage what is left by hand.
The real CEF window cannot be started where the CEF engine cannot be downloaded (the sandbox of this session); on your computer build with CMake, start both browsers and click through the same list.
