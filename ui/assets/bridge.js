/* JS <-> C++ bridge. Only pages inside the browser's own ui/ folder get cefQuery (enforced in C++ too). */
(function (w) {
  var cbs = [];
  w.sps = {
    handlers: {},
    call: function (msg) {
      return new Promise(function (ok, err) {
        if (!w.cefQuery) { ok(null); return; }                      // opened in a plain browser (design preview)
        w.cefQuery({ request: JSON.stringify(msg), persistent: false,
          onSuccess: function (r) { try { ok(r ? JSON.parse(r) : null); } catch (e) { ok(r); } },
          onFailure: function (c, m) { err(new Error(m)); } });
      });
    },
    send: function (cmd, extra) { var m = { cmd: cmd }; for (var k in (extra || {})) m[k] = extra[k]; return w.sps.call(m); },
    on: function (name, fn) { w.sps.handlers[name] = fn; },
    emit: function (name, data) { var f = w.sps.handlers[name]; if (f) f(data); }
  };
  /* C++ calls sps.emit('state', {...}) through ExecuteJavaScript */
  w.store = {
    get: function (k, d) { return w.sps.send('storeGet', { key: k }).then(function (v) { return v == null || v.value === undefined || v.value === null ? d : v.value; }); },
    set: function (k, v) { return w.sps.send('storeSet', { key: k, value: v }); }
  };
})(window);
