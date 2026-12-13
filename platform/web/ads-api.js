export class AdsApi {
  constructor() {
    this.web = null;
    this.shown = false;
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

  banner() {
    if (this.shown) {
      throw new Error("A banner is already shown.");
    }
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
    const slot = document.createElement("div");
    slot.id = "marino-ad-banner";
    slot.className = "ad-banner";
    slot.style.width = `${width}px`;
    slot.style.height = `${height}px`;
    const status = document.getElementById("status");
    if (status && status.parentElement === windowElement) {
      windowElement.insertBefore(slot, status);
    } else {
      windowElement.append(slot);
    }
    const pubads = window;
    pubads.googletag = pubads.googletag || { cmd: [] };
    pubads.googletag.cmd.push(() => {
      pubads.googletag.defineSlot(unit, [width, height], slot.id).addService(pubads.googletag.pubads());
      pubads.googletag.enableServices();
      pubads.googletag.display(slot.id);
    });
    if (!document.querySelector("script[data-marino-gpt]")) {
      const script = document.createElement("script");
      script.async = true;
      script.src = "https://securepubads.g.doubleclick.net/tag/js/gpt.js";
      script.dataset.marinoGpt = "true";
      document.head.append(script);
    }
  }
}
