const VERIFIER_KEY = "keyviper-oauth-verifier";
const STATE_KEY = "keyviper-oauth-state";
const REDIRECT_KEY = "keyviper-oauth-redirect";

function base64Url(bytes) {
  let text = "";
  for (const byte of bytes) {
    text += String.fromCharCode(byte);
  }
  return btoa(text).replace(/=+$/g, "").replace(/\+/g, "-").replace(/\//g, "_");
}

function redirectUri() {
  return window.location.origin + window.location.pathname;
}

export class OauthBrowser {
  random(size) {
    const count = Math.max(32, Math.min(64, Number(size) || 32));
    if (!window.crypto || typeof window.crypto.getRandomValues !== "function") {
      throw new Error("This browser cannot start Google sign-in.");
    }
    const bytes = new Uint8Array(count);
    window.crypto.getRandomValues(bytes);
    return base64Url(bytes);
  }

  begin() {
    return Promise.resolve(redirectUri());
  }

  finish(url, pending) {
    if (!pending || !pending.verifier || !pending.state || !pending.redirectUri) {
      return Promise.reject("Google sign-in could not be started.");
    }
    sessionStorage.setItem(VERIFIER_KEY, String(pending.verifier));
    sessionStorage.setItem(STATE_KEY, String(pending.state));
    sessionStorage.setItem(REDIRECT_KEY, String(pending.redirectUri));
    window.location.assign(String(url));
    return new Promise(() => {});
  }

  takeResult() {
    const params = new URLSearchParams(window.location.search);
    const code = params.get("code");
    const error = params.get("error");
    if (!code && !error) {
      return Promise.resolve(null);
    }
    const verifier = sessionStorage.getItem(VERIFIER_KEY);
    const expectedState = sessionStorage.getItem(STATE_KEY);
    const storedRedirect = sessionStorage.getItem(REDIRECT_KEY);
    sessionStorage.removeItem(VERIFIER_KEY);
    sessionStorage.removeItem(STATE_KEY);
    sessionStorage.removeItem(REDIRECT_KEY);
    const clean = window.location.pathname + window.location.hash;
    window.history.replaceState({}, "", clean);
    if (error) {
      return Promise.reject(error === "access_denied" ? "Google sign-in was canceled." : error);
    }
    if (!verifier || !expectedState || params.get("state") !== expectedState) {
      return Promise.reject("Google sign-in returned an unexpected response.");
    }
    return Promise.resolve({
      code,
      state: params.get("state"),
      expectedState,
      verifier,
      redirectUri: storedRedirect || redirectUri(),
      pickedFileIds: params.get("picked_file_ids") || "",
    });
  }
}
