export class AdsApi {
  constructor() {
    this.web = null;
    this.shown = false;
    this.place = "bottom";
    this.slot = null;
    this.windowElement = null;
    this.watching = false;
    this.unit = "";
    this.width = 0;
    this.height = 0;
    this.gptSlot = null;
    this.definedKey = "";
    this.gptStarted = false;
  }

  configure(ads) {
    if (ads == null) {
      this.web = null;
      return;
    }
    if (typeof ads !== "object") {
      throw new Error("ads must be an object.");
    }
    this.web = ads.web ?? null;
  }

  banner(position) {
    if (this.shown) {
      throw new Error("A banner is already shown.");
    }
    const place = bannerPlace(position);
    const web = this.web;
    const unit = web && typeof web.unit === "string" ? web.unit.trim() : "";
    const width = web ? web.width : undefined;
    const height = web ? web.height : undefined;
    if (unit === "") {
      throw new Error("ads.web.unit is required.");
    }
    if (!Number.isInteger(width) || width <= 0 || !Number.isInteger(height) || height <= 0) {
      throw new Error("ads.web.width and ads.web.height must be positive integers.");
    }
    const windowElement = document.getElementById("window");
    if (!windowElement) {
      throw new Error("The window is not ready to add a banner.");
    }
    this.shown = true;
    this.place = place;
    this.unit = unit;
    this.width = width;
    this.height = height;
    const slot = document.createElement("div");
    slot.id = "marino-ad-banner";
    slot.className = "ad-banner";
    this.slot = slot;
    this.windowElement = windowElement;
    if (place === "top") {
      windowElement.prepend(slot);
    } else {
      const status = document.getElementById("status");
      if (status && status.parentElement === windowElement) {
        windowElement.insertBefore(slot, status);
      } else {
        windowElement.append(slot);
      }
    }
    this.applyPlacement();
    if (!this.watching && typeof window.addEventListener === "function") {
      this.watching = true;
      const apply = () => this.applyPlacement();
      window.addEventListener("resize", apply);
      window.addEventListener("orientationchange", apply);
    }
  }

  sidePlacement() {
    return this.place === "top" && window.innerWidth > window.innerHeight;
  }

  desiredSize() {
    if (!this.sidePlacement()) return [this.width, this.height];
    // 120x600 is a standard skyscraper. The slot clips it to the window height.
    return [120, 600];
  }

  ensureGpt() {
    const pubads = window;
    pubads.googletag = pubads.googletag || { cmd: [] };
    if (this.gptStarted) return;
    this.gptStarted = true;
    pubads.googletag.cmd.push(() => {
      pubads.googletag.enableServices();
    });
    if (!document.querySelector("script[data-marino-gpt]")) {
      const script = document.createElement("script");
      script.async = true;
      script.src = "https://securepubads.g.doubleclick.net/tag/js/gpt.js";
      script.dataset.marinoGpt = "true";
      document.head.append(script);
    }
  }

  defineSlot() {
    const googletag = window.googletag;
    const slot = this.slot;
    if (!googletag || !slot || this.unit === "") return;
    const size = this.desiredSize();
    const key = `${size[0]}x${size[1]}`;
    if (this.definedKey === key && this.gptSlot) return;
    if (this.gptSlot) {
      googletag.destroySlots([this.gptSlot]);
      this.gptSlot = null;
      slot.replaceChildren();
    }
    const created = googletag.defineSlot(this.unit, size, slot.id);
    if (!created) return;
    this.gptSlot = created.addService(googletag.pubads());
    googletag.display(slot.id);
    this.definedKey = key;
  }

  applyPlacement() {
    const slot = this.slot;
    const windowElement = this.windowElement;
    if (!slot || !windowElement) return;
    const side = this.sidePlacement();
    slot.classList.toggle("top", this.place === "top" && !side);
    slot.classList.toggle("left", side);
    slot.classList.toggle("bottom", this.place === "bottom");
    windowElement.classList.toggle("ad-side", side);
    if (side) {
      slot.style.width = "120px";
      slot.style.height = "100%";
      slot.style.maxHeight = "none";
      slot.style.overflow = "hidden";
    } else {
      slot.style.width = `${this.width}px`;
      slot.style.height = `${this.height}px`;
      slot.style.maxHeight = "";
      slot.style.overflow = "";
    }
    this.ensureGpt();
    window.googletag.cmd.push(() => this.defineSlot());
  }
}

function bannerPlace(position) {
  if (position === undefined) return "bottom";
  if (position === "top" || position === "bottom") return position;
  throw new Error("Banner position must be \"top\" or \"bottom\".");
}
