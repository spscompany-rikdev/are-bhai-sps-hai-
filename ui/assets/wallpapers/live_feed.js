/* SPS Browser — Free Live 4K Wallpaper Feed (Keyless NASA + Wikimedia Commons, plus optional Pexels / Unsplash / APOD keys) */
(function (w) {
  "use strict";

  var KEY_STORE = "sps_wp_keys_v1";
  var CACHE = new Map();

  var CATEGORIES = [
    { id: "earth",     label: "Earth View",   wiki: "aerial view mountain landscape geology", nasa: "earth observatory satellite terrain" },
    { id: "canyons",   label: "Canyons",      wiki: "canyon rock formation landscape",        nasa: "canyon terrain earth" },
    { id: "deserts",   label: "Deserts",      wiki: "desert sand dunes aerial landscape",     nasa: "desert dunes satellite" },
    { id: "birds",     label: "Birds",        wiki: "eagle falcon kingfisher bird flight",    nasa: "" },
    { id: "planets",   label: "Planets",      wiki: "saturn jupiter mars planet space",       nasa: "planet surface nebula galaxy" },
    { id: "mountains", label: "Mountains",    wiki: "alpine mountain peak sunrise landscape", nasa: "mountain range snow" },
    { id: "ocean",     label: "Ocean & Reefs",wiki: "coral reef atoll turquoise ocean aerial",nasa: "coral reef ocean earth" },
    { id: "forest",    label: "Forests",      wiki: "ancient forest canopy mist landscape",   nasa: "rainforest canopy earth" },
    { id: "city",      label: "Cities",       wiki: "city skyline night architecture",        nasa: "city lights night earth" },
    { id: "aurora",    label: "Aurora & Sky", wiki: "aurora borealis milky way night sky",    nasa: "aurora borealis earth" },
    { id: "flora",     label: "Flora & Macro",wiki: "botanical flower macro nature",          nasa: "" },
    { id: "abstract",  label: "Abstract",     wiki: "salt flat geothermal abstract aerial",   nasa: "abstract earth surface" }
  ];

  var SOURCES = [
    { id: "auto",     label: "All Free" },
    { id: "wiki",     label: "Wikimedia 4K" },
    { id: "nasa",     label: "NASA Library" },
    { id: "apod",     label: "NASA APOD" },
    { id: "unsplash", label: "Unsplash" },
    { id: "pexels",   label: "Pexels" }
  ];

  function safeUrl(u) {
    u = String(u || "").trim();
    return /^https:\/\/[^\s"'<>]+$/i.test(u) ? u : "";
  }

  var UNSAFE_RE = /\b(?:porn|porno|pornography|pornhub|xvideos|xnxx|xhamster|redtube|brazzers|onlyfans|nsfw|r18|18\+|xxx|hentai|rule34|ecchi|doujin|waifu\s*nsfw|erotic|erotica|erotism|sex|sexual|sexy|sexting|nude|nudes|nudity|nudist|naked|topless|bottomless|undressed|strip|stripper|striptease|lingerie|bikini|swimsuit|boudoir|cleavage|boob|boobs|breasts?|nipple|nipples|areola|tits|titties|butt|buttocks|booty|twerk|milf|bdsm|fetish|kinky|dominatrix|bondage|spanking|pussy|vagina|vulva|clit|clitoris|penis|dick|cock|cunt|blowjob|handjob|footjob|cum|cumshot|orgasm|masturbat\w*|dildo|vibrator|anal|doggystyle|threesome|orgy|incest|rape|camgirl|escort|prostitut\w*|playboy|penthouse|hustler|fhm|maxim|centerfold|pinup|pin-up|adult\s*(?:only|content|video|photo|pic|image|model)|explicit|gore|gory|behead\w*|corpse|autopsy|mutilat\w*|self[-\s]?harm)\b/i;
  var UNSAFE_WIKI_CAT_RE = /(?:nudity|nude|naked|erotic|erotica|pornograph|sexual|topless|lingerie|bikini|boudoir|fetish|bdsm|pin-?up|playboy|nsfw|adult\s*content|explicit)/i;

  function normalizeCheckText(s) {
    return String(s || "")
      .toLowerCase()
      .replace(/[._*+|~`^]+/g, " ")
      .replace(/0/g, "o")
      .replace(/1/g, "i")
      .replace(/3/g, "e")
      .replace(/4/g, "a")
      .replace(/5/g, "s")
      .replace(/@/g, "a")
      .replace(/\$/g, "s");
  }

  function isUnsafeText(s) {
    var raw = String(s || "");
    if (!raw) return false;
    if (UNSAFE_RE.test(raw)) return true;
    var norm = normalizeCheckText(raw);
    if (UNSAFE_RE.test(norm)) return true;
    // Catch spaced-out obfuscations like "p o r n", "n u d e", "s e x"
    var despaced = norm.replace(/\b([a-z])\s+(?=[a-z]\b)/g, "$1");
    if (despaced !== norm && UNSAFE_RE.test(despaced)) return true;
    return false;
  }

  function isSafeItem(item) {
    if (!item) return false;
    return !isUnsafeText(item.title) && !isUnsafeText(item.url) && !isUnsafeText(item.credit) && !isUnsafeText(item.meta);
  }

  function cleanTitle(s) {
    s = String(s || "Wallpaper")
      .replace(/^File:/i, "")
      .replace(/\.(jpe?g|png|webp|tif|tiff)$/i, "")
      .replace(/[_]+/g, " ")
      .replace(/\s+/g, " ")
      .trim();
    return s.length > 52 ? s.slice(0, 49).trim() + "…" : s;
  }

  function getKeys() {
    try {
      var raw = w.localStorage ? w.localStorage.getItem(KEY_STORE) : "";
      var obj = raw ? JSON.parse(raw) : {};
      return {
        unsplash: String(obj.unsplash || "").trim(),
        pexels: String(obj.pexels || "").trim(),
        nasa: String(obj.nasa || "").trim()
      };
    } catch (_) {
      return { unsplash: "", pexels: "", nasa: "" };
    }
  }

  function saveKeys(next) {
    var cur = getKeys();
    var out = {
      unsplash: String(next.unsplash != null ? next.unsplash : cur.unsplash).trim(),
      pexels: String(next.pexels != null ? next.pexels : cur.pexels).trim(),
      nasa: String(next.nasa != null ? next.nasa : cur.nasa).trim()
    };
    try {
      if (w.localStorage) w.localStorage.setItem(KEY_STORE, JSON.stringify(out));
    } catch (_) {}
    return out;
  }

  function fetchJson(url, opts, timeoutMs) {
    var ctrl = typeof AbortController === "function" ? new AbortController() : null;
    var timer = ctrl ? setTimeout(function () { ctrl.abort(); }, timeoutMs || 12000) : 0;
    var init = Object.assign({ headers: { Accept: "application/json" } }, opts || {});
    if (ctrl) init.signal = ctrl.signal;
    return fetch(url, init).then(function (r) {
      if (!r.ok) throw new Error("HTTP " + r.status);
      return r.json();
    }).finally(function () {
      if (timer) clearTimeout(timer);
    });
  }

  function fetchWikimedia(query, page) {
    var offset = Math.max(0, ((page || 1) - 1) * 18);
    var q = encodeURIComponent(query + " filetype:bitmap -nude -nudity -naked -erotic -erotica -nsfw -porn -lingerie -boudoir -bikini -topless -sexual -fetish -bdsm -pinup -playboy");
    var url = "https://commons.wikimedia.org/w/api.php"
      + "?action=query&format=json&origin=*"
      + "&generator=search&gsrnamespace=6"
      + "&gsrsearch=" + q
      + "&gsrlimit=24&gsroffset=" + offset
      + "&prop=imageinfo&iiprop=url|size|mime|extmetadata"
      + "&iiextmetadatafilter=Categories|ImageDescription|ObjectName"
      + "&iiurlwidth=640";
    return fetchJson(url).then(function (data) {
      var pages = (data && data.query && data.query.pages) || {};
      var out = [];
      Object.keys(pages).forEach(function (k) {
        var p = pages[k];
        var ii = p && p.imageinfo && p.imageinfo[0];
        if (!ii) return;
        var mime = String(ii.mime || "");
        if (mime !== "image/jpeg" && mime !== "image/png" && mime !== "image/webp") return;
        var wpx = Number(ii.width || 0), hpx = Number(ii.height || 0);
        if (wpx < 900 || hpx < 500) return;
        if (wpx / hpx < 0.9 || wpx / hpx > 3.2) return;
        var em = ii.extmetadata || {};
        var metaText = [
          (em.Categories && em.Categories.value) || "",
          (em.ImageDescription && em.ImageDescription.value) || "",
          (em.ObjectName && em.ObjectName.value) || ""
        ].join(" ");
        if (UNSAFE_WIKI_CAT_RE.test(metaText) || isUnsafeText(p.title) || isUnsafeText(metaText)) return;
        var full = safeUrl(ii.url);
        var thumb = safeUrl(ii.thumburl || ii.url);
        if (!full || !thumb || isUnsafeText(full)) return;
        out.push({
          id: "wiki-" + p.pageid,
          source: "Wikimedia",
          title: cleanTitle(p.title),
          thumb: thumb,
          url: full,
          width: wpx,
          height: hpx,
          credit: "Wikimedia Commons"
        });
      });
      return out.slice(0, 18);
    });
  }

  function fetchNasaLibrary(query, page) {
    var url = "https://images-api.nasa.gov/search?media_type=image&page_size=18"
      + "&page=" + (page || 1)
      + "&q=" + encodeURIComponent(query);
    return fetchJson(url).then(function (data) {
      var items = (data && data.collection && data.collection.items) || [];
      var out = [];
      items.forEach(function (it) {
        var meta = (it && it.data && it.data[0]) || null;
        var links = (it && it.links) || [];
        if (!meta) return;
        var img = links.filter(function (l) { return l && l.render === "image" && l.href; })[0];
        if (!img) return;
        var thumb = safeUrl(String(img.href).replace(/^http:\/\//i, "https://"));
        if (!thumb) return;
        var full = thumb.replace(/~thumb\./i, "~orig.").replace(/~small\./i, "~large.");
        if (!safeUrl(full)) full = thumb;
        out.push({
          id: "nasa-" + String(meta.nasa_id || out.length),
          source: "NASA",
          title: cleanTitle(meta.title),
          thumb: thumb,
          url: full,
          fallbackUrl: thumb,
          width: 0,
          height: 0,
          credit: "NASA Image Library"
        });
      });
      return out;
    });
  }

  function fetchNasaApod() {
    var keys = getKeys();
    var apiKey = keys.nasa || "DEMO_KEY";
    var url = "https://api.nasa.gov/planetary/apod?api_key=" + encodeURIComponent(apiKey) + "&count=12";
    return fetchJson(url).then(function (arr) {
      if (!Array.isArray(arr)) return [];
      return arr.filter(function (it) {
        return it && it.media_type === "image" && (safeUrl(it.hdurl) || safeUrl(it.url));
      }).map(function (it, idx) {
        var full = safeUrl(it.hdurl || it.url);
        var thumb = safeUrl(it.url || it.hdurl);
        return {
          id: "apod-" + String(it.date || idx),
          source: "APOD",
          title: cleanTitle(it.title),
          thumb: thumb,
          url: full,
          fallbackUrl: thumb,
          width: 0,
          height: 0,
          credit: "NASA APOD" + (it.date ? " (" + it.date + ")" : "")
        };
      });
    });
  }

  function fetchUnsplash(query, page) {
    var key = getKeys().unsplash;
    if (!key) return Promise.reject(new Error("Add your free Unsplash Access Key in Keys to enable Unsplash search."));
    var url = "https://api.unsplash.com/search/photos?per_page=18&orientation=landscape&content_filter=high"
      + "&page=" + (page || 1)
      + "&query=" + encodeURIComponent(query);
    return fetchJson(url, { headers: { Authorization: "Client-ID " + key, Accept: "application/json" } }).then(function (data) {
      var arr = (data && data.results) || [];
      return arr.map(function (it) {
        var raw = safeUrl(it && it.urls && it.urls.raw);
        var full = raw ? raw + (raw.indexOf("?") >= 0 ? "&" : "?") + "auto=format&fit=crop&w=3840&q=90" : safeUrl(it && it.urls && it.urls.full);
        var thumb = safeUrl(it && it.urls && it.urls.small) || full;
        if (!full || !thumb) return null;
        return {
          id: "uns-" + String(it.id),
          source: "Unsplash",
          title: cleanTitle(it.alt_description || it.description || query),
          thumb: thumb,
          url: full,
          fallbackUrl: safeUrl(it && it.urls && it.urls.regular) || thumb,
          width: Number(it.width || 0),
          height: Number(it.height || 0),
          credit: (it.user && it.user.name ? it.user.name + " · " : "") + "Unsplash"
        };
      }).filter(Boolean);
    });
  }

  function fetchPexels(query, page) {
    var key = getKeys().pexels;
    if (!key) return Promise.reject(new Error("Add your free Pexels API Key in Keys to enable Pexels search."));
    var url = "https://api.pexels.com/v1/search?per_page=18&orientation=landscape"
      + "&page=" + (page || 1)
      + "&query=" + encodeURIComponent(query);
    return fetchJson(url, { headers: { Authorization: key, Accept: "application/json" } }).then(function (data) {
      var arr = (data && data.photos) || [];
      return arr.map(function (it) {
        var full = safeUrl(it && it.src && (it.src.original || it.src.large2x));
        var thumb = safeUrl(it && it.src && (it.src.medium || it.src.large)) || full;
        if (!full || !thumb) return null;
        return {
          id: "pex-" + String(it.id),
          source: "Pexels",
          title: cleanTitle(it.alt || query),
          thumb: thumb,
          url: full,
          fallbackUrl: safeUrl(it && it.src && it.src.large2x) || thumb,
          width: Number(it.width || 0),
          height: Number(it.height || 0),
          credit: (it.photographer ? it.photographer + " · " : "") + "Pexels"
        };
      }).filter(Boolean);
    });
  }

  function dedupe(items) {
    var seen = Object.create(null);
    return items.filter(function (it) {
      if (!it || !it.url || seen[it.url]) return false;
      seen[it.url] = 1;
      return true;
    });
  }

  function findCat(catId) {
    return CATEGORIES.filter(function (c) { return c.id === catId; })[0] || CATEGORIES[0];
  }

  function search(opts) {
    var source = (opts && opts.source) || "auto";
    var page = Math.max(1, Number((opts && opts.page) || 1));
    var cat = findCat(opts && opts.category);
    var customQ = String((opts && opts.query) || "").trim();
    if (customQ && isUnsafeText(customQ)) {
      return Promise.reject(new Error("Adult or unsafe searches are blocked in Live 4K Wallpapers."));
    }
    var wikiQ = customQ || cat.wiki;
    var nasaQ = customQ || cat.nasa;
    var cacheKey = [source, cat.id, customQ, page].join("|");
    if (CACHE.has(cacheKey)) return Promise.resolve(CACHE.get(cacheKey));

    var task;
    if (source === "wiki") {
      task = fetchWikimedia(wikiQ, page);
    } else if (source === "nasa") {
      task = fetchNasaLibrary(nasaQ || wikiQ, page);
    } else if (source === "apod") {
      task = fetchNasaApod();
    } else if (source === "unsplash") {
      task = fetchUnsplash(customQ || cat.label, page);
    } else if (source === "pexels") {
      task = fetchPexels(customQ || cat.label, page);
    } else {
      var tasks = [fetchWikimedia(wikiQ, page).catch(function () { return []; })];
      if (nasaQ || customQ) {
        tasks.push(fetchNasaLibrary(nasaQ || customQ, page).catch(function () { return []; }));
      }
      var keys = getKeys();
      if (keys.unsplash) tasks.push(fetchUnsplash(customQ || cat.label, page).catch(function () { return []; }));
      if (keys.pexels) tasks.push(fetchPexels(customQ || cat.label, page).catch(function () { return []; }));
      task = Promise.all(tasks).then(function (groups) {
        var merged = [];
        var maxLen = 0;
        groups.forEach(function (g) { if (g.length > maxLen) maxLen = g.length; });
        for (var i = 0; i < maxLen; i++) {
          groups.forEach(function (g) { if (g[i]) merged.push(g[i]); });
        }
        return dedupe(merged);
      });
    }

    return task.then(function (list) {
      var safe = (list || []).filter(isSafeItem);
      CACHE.set(cacheKey, safe);
      return safe;
    });
  }

  function downloadPhoto(item) {
    var url = safeUrl(item && (item.url || item.fallbackUrl));
    if (!url) return Promise.reject(new Error("Invalid image URL."));
    var safeName = (cleanTitle(item && item.title).replace(/[^a-z0-9_-]+/gi, "-").replace(/^-|-$/g, "") || "sps-wallpaper") + ".jpg";
    return fetch(url).then(function (r) {
      if (!r.ok) throw new Error("HTTP " + r.status);
      return r.blob();
    }).then(function (blob) {
      var blobUrl = URL.createObjectURL(blob);
      var a = document.createElement("a");
      a.href = blobUrl;
      a.download = safeName;
      document.body.appendChild(a);
      a.click();
      a.remove();
      setTimeout(function () { URL.revokeObjectURL(blobUrl); }, 2500);
      return { ok: true, mode: "blob" };
    }).catch(function () {
      var a = document.createElement("a");
      a.href = url;
      a.target = "_blank";
      a.rel = "noopener noreferrer";
      document.body.appendChild(a);
      a.click();
      a.remove();
      return { ok: true, mode: "tab" };
    });
  }

  w.SPSLiveWallpapers = {
    CATEGORIES: CATEGORIES,
    SOURCES: SOURCES,
    getKeys: getKeys,
    saveKeys: saveKeys,
    search: search,
    downloadPhoto: downloadPhoto,
    isUnsafeText: isUnsafeText,
    clearCache: function () { CACHE.clear(); }
  };
})(window);
