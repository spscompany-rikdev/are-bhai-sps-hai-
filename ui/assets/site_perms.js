// Every per-site switch the browser can enforce (the same list is used by the site-information drop-down and by Settings > Site permissions).
// [key, label, what it does, options]   options: AB = allow / block, OO = on / off
(function (w) {
  var AB = ["", "allow", "block"], OO = ["", "on", "off"];
  w.SPS_SITE_PERMS = [
    { g: "Permissions", items: [
      ["geolocation", "Location", "Know where you are", AB], ["camera", "Camera", "Use your camera", AB], ["mic", "Microphone", "Use your microphone", AB],
      ["notifications", "Notifications", "Show notifications", AB], ["screen", "Screen sharing", "See your screen and its sound", AB], ["clipboard", "Clipboard", "Read what you copied", AB],
      ["fonts", "Fonts on this computer", "See installed fonts", AB], ["sensors", "Motion sensors", "Use motion and light sensors", AB], ["idle", "Idle detection", "Know when you are away", AB],
      ["windows", "Window management", "Place windows on other screens", AB], ["wake", "Keep screen awake", "Stop the screen from sleeping", AB], ["ptz", "Camera move and zoom", "Pan, tilt and zoom a camera", AB],
      ["storage_access", "Cross-site cookie access", "Let embedded content use its own cookies", AB], ["federated", "Sign in with other accounts", "Google, Facebook ... sign-in prompts", AB], ["payment", "Payment handlers", "Install payment apps", AB]] },
    { g: "Devices", items: [
      ["usb", "USB devices", "Talk to USB devices", AB], ["serial", "Serial ports", "Talk to serial devices", AB], ["hid", "HID devices", "Talk to game pads and keyboards", AB],
      ["bluetooth", "Bluetooth", "Connect to Bluetooth devices", AB], ["bt_scan", "Bluetooth scanning", "Look for nearby Bluetooth devices", AB], ["midi", "MIDI devices", "Use music instruments", AB],
      ["vr", "Virtual reality", "Use VR headsets", AB], ["ar", "Augmented reality", "Use AR", AB]] },
    { g: "Page content", items: [
      ["js", "JavaScript", "Run the page's programs", AB], ["jit", "JavaScript speed-up (JIT)", "Faster but larger attack surface", AB], ["images", "Images", "Load pictures", AB],
      ["sound", "Sound", "Let the page play audio", AB], ["autoplay", "Autoplay", "Start videos by themselves", AB], ["popups", "Pop-ups and redirects", "Open extra windows", AB],
      ["ads", "Intrusive ads", "Allow ads on sites that show intrusive ones", AB], ["insecure", "Insecure content", "Load http items inside https", AB], ["cookies", "Cookies", "Keep cookies", AB],
      ["autodark", "Auto dark mode", "Darken the page automatically", AB], ["protocol", "Open apps", "Open links in other programs", AB], ["downloads", "Automatic downloads", "Download several files", AB],
      ["filesystem", "Files and folders", "Change files you pick", AB], ["bgsync", "Background sync", "Finish work after you leave", AB], ["persistent", "Persistent storage", "Keep data when space is low", AB]] },
    { g: "SPS protection", items: [["adblock", "Ad blocker", "Block ads and trackers", OO], ["fingerprint", "Fingerprint shield", "Hide device details", OO]] }
  ];
  w.SPS_SITE_LABELS = { "": "Default", allow: "Allow", block: "Block", on: "On", off: "Off" };
  w.SPS_SITE_FLAT = [].concat.apply([], w.SPS_SITE_PERMS.map(function (g) { return g.items; }));
})(window);
