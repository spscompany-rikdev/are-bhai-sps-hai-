/* SPS Dino: game rules without any drawing, so they can be tested. Port of the Python browser's sps://dino with the same speeds and jump.
   Fixes against the original: spawn timing used a fractional modulo (could stop spawning for good), and the dino and the obstacles stood
   below the ground line.  Here everything stands ON the ground. */
(function (root) {
  "use strict";
  var W = 800, H = 180, GROUND = 176, DINO_W = 40, DINO_H = 50;
  function create(rand) {
    rand = rand || Math.random;
    var g = { w: W, h: H, ground: GROUND, best: 0, running: false, dead: false, score: 0, speed: 4, frame: 0, obstacles: [],
              dino: { x: 60, y: GROUND - DINO_H, w: DINO_W, h: DINO_H, vy: 0, jumping: false } };
    g.reset = function () {
      g.dino.y = GROUND - DINO_H; g.dino.vy = 0; g.dino.jumping = false;
      g.obstacles = []; g.score = 0; g.speed = 4; g.frame = 0; g.running = true; g.dead = false;
    };
    g.jump = function () {
      if (!g.running) { g.reset(); return; }
      if (!g.dino.jumping) { g.dino.vy = -14; g.dino.jumping = true; }
    };
    g.step = function () {
      if (!g.running) return;
      var d = g.dino, i, o;
      g.frame++;
      d.vy += 0.7; d.y += d.vy;
      if (d.y >= GROUND - DINO_H) { d.y = GROUND - DINO_H; d.vy = 0; d.jumping = false; }
      if (g.frame % Math.max(40, 80 - Math.floor(g.score / 5)) === 0) {
        var h = 30 + rand() * 40;
        g.obstacles.push({ x: W, y: GROUND - h, w: 20 + rand() * 20, h: h });
      }
      g.speed = 4 + g.score / 50;
      for (i = g.obstacles.length - 1; i >= 0; i--) {
        o = g.obstacles[i];
        o.x -= g.speed;
        if (o.x + o.w < 0) { g.obstacles.splice(i, 1); g.score++; continue; }
        if (d.x + d.w - 4 > o.x && d.x < o.x + o.w && d.y + d.h - 4 > o.y) {
          g.dead = true; g.running = false;
          if (g.score > g.best) g.best = g.score;
        }
      }
    };
    return g;
  }
  var api = { create: create, W: W, H: H, GROUND: GROUND };
  if (typeof module !== "undefined" && module.exports) module.exports = api; else root.SPSDinoCore = api;
})(typeof window !== "undefined" ? window : this);
