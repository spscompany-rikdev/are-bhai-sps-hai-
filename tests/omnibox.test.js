// Run: node tests/omnibox.test.js  (pure logic of ui/assets/omnibox.js)
const assert = require("assert");
const O = require("../ui/assets/omnibox.js");
let n = 0;
const t = (name, fn) => { fn(); n++; console.log("ok -", name); };

t("calculator basics", () => {
  assert.strictEqual(O.calc("2+2"), 4);
  assert.strictEqual(O.calc("=3*(4+5)"), 27);
  assert.strictEqual(O.calc("2^10"), 1024);
  assert.strictEqual(O.calc("50%"), 0.5);
  assert.strictEqual(O.calc("sqrt(81)+1"), 10);
  assert.ok(Math.abs(O.calc("pi*2") - 6.283185307) < 1e-6);
  assert.strictEqual(O.calc("-3+5"), 2);
});
t("calculator ignores things that are not maths", () => {
  assert.strictEqual(O.calc("hello"), null);
  assert.strictEqual(O.calc("12345"), null);
  assert.strictEqual(O.calc("2024-05-01"), null);
  assert.strictEqual(O.calc("1/0"), null);
  assert.strictEqual(O.calc("2+"), null);
  assert.strictEqual(O.calc("alert(1)+1"), null);
});
t("units", () => {
  assert.strictEqual(O.convert("10 km to mi").value, "6.2137119224");
  assert.strictEqual(O.convert("1 kg in lb").value, "2.2046226218");
  assert.strictEqual(O.convert("100 c to f").value, "212");
  assert.strictEqual(O.convert("32 f to c").value, "0");
  assert.strictEqual(O.convert("1 gib to mib").value, "1024");
  assert.strictEqual(O.convert("5 km to kg"), null);
  assert.strictEqual(O.convert("pizza to hut"), null);
});
t("emoji by name", () => {
  assert.strictEqual(O.emoji(":heart")[0].ch, "❤️");
  assert.ok(O.emoji(":ar").length >= 4);
  assert.deepStrictEqual(O.emoji("heart"), []);
});
t("suggestion list", () => {
  const base = { answers: true, calc: true, units: true, emoji: true, keys: true, addr: true, history: [{ url: "https://a.example/cats", title: "Cats" }, { url: "https://b.example/dogs", title: "Dogs" }], bookmarks: [{ url: "https://c.example", title: "Cat shelter" }] };
  let r = O.build("2+2", base);
  assert.strictEqual(r[0].kind, "answer"); assert.strictEqual(r[0].copy, "4");
  r = O.build("cat", Object.assign({}, base, { web: ["cat food", "cat names"] }));
  assert.deepStrictEqual(r.map(x => x.kind), ["bookmark", "history", "search", "search"]);
  r = O.build("?", base);
  assert.ok(r.length >= 10 && r.every(x => x.kind === "key"));
  r = O.build("2+2", Object.assign({}, base, { answers: false }));
  assert.ok(!r.some(x => x.kind === "answer"));
  r = O.build("cat", Object.assign({}, base, { addr: false }));
  assert.strictEqual(r.length, 0);
});
console.log(n + " groups passed");
// ---- new-tab additions: keywords and weather questions ----
(() => {
  const O2 = require("../ui/assets/omnibox.js"); const as = require("assert");
  as.strictEqual(O2.weatherCity("weather in paris"), "paris"); as.strictEqual(O2.weatherCity("Berlin weather"), "Berlin"); as.strictEqual(O2.weatherCity("weather today"), null); as.strictEqual(O2.weatherCity("cats"), null);
  as.strictEqual(O2.keywordRow("wiki cats", [{ k: "wiki", n: "Wikipedia" }]).label, "Search Wikipedia for “cats”"); as.strictEqual(O2.keywordRow("cats", [{ k: "wiki", n: "Wikipedia" }]), null);
  as.strictEqual(O2.weatherRow({ ok: true, temp: 21.4, text: "Clear", city: "Paris" }).label, "21°C · Clear"); as.strictEqual(O2.weatherRow({ ok: false }), null);
  console.log("ok - weather and keyword rows");
})();
