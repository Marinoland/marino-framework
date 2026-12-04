var gdrive = new function() {
  var CONFIG_FILE = "gdrive-auth.json";
  var AUTH_URL = "https://accounts.google.com/o/oauth2/v2/auth";
  var TOKEN_URL = "https://oauth2.googleapis.com/token";
  var FILES_URL = "https://www.googleapis.com/drive/v3/files";
  var UPLOAD_URL = "https://www.googleapis.com/upload/drive/v3/files";
  var DRIVE_SCOPE = "https://www.googleapis.com/auth/drive.file";
  var FOLDER_MIME = "application/vnd.google-apps.folder";
  var FILE_MIME = "application/octet-stream";
  var FOLDER_NAME = "Password Manager";
  var FILE_NAME = "passwords.keyviper";
  var FILE_FIELDS = "id,name,mimeType,trashed,parents,md5Checksum,headRevisionId,modifiedTime,appProperties,size";
  var CONFLICT = "The vault on Google Drive changed after it was opened. This copy was not uploaded, and the Drive file was left unchanged. Lock the vault and open it again to load the Drive copy.";

  var state = {
    oauthClientId: "",
    accessToken: "",
    refreshToken: "",
    expiresAt: 0,
    folderName: FOLDER_NAME,
    fileName: FILE_NAME,
    folderId: "",
    fileId: "",
    backupFileId: "",
    revisionId: "",
    contentMd5: "",
    contentSha256: "",
    vaultChosen: false,
    vaultChosenLegacy: false
  };

  function defer() {
    var settled = false;
    var failed = false;
    var value;
    var waiters = [];

    function settle(isFailure, result) {
      if (settled) return;
      settled = true;
      failed = isFailure;
      value = result;
      var list = waiters.slice();
      waiters = [];
      for (var i = 0; i < list.length; i += 1) {
        list[i]();
      }
    }

    function adopt(next, returned) {
      if (returned && typeof returned.then === "function") {
        if (returned === next.promise) {
          next.reject("Async operation cannot wait on itself.");
          return;
        }
        returned.then(function (v) {
          next.resolve(v);
        }, function (e) {
          next.reject(e);
        });
      } else {
        next.resolve(returned);
      }
    }

    var promise = {
      then: function (onFulfilled, onRejected) {
        var next = defer();
        function run() {
          try {
            if (failed) {
              if (typeof onRejected === "function") {
                adopt(next, onRejected(value));
              } else {
                next.reject(value);
              }
            } else if (typeof onFulfilled === "function") {
              adopt(next, onFulfilled(value));
            } else {
              next.resolve(value);
            }
          } catch (error) {
            next.reject(error && error.message ? error.message : String(error));
          }
        }
        if (settled) {
          run();
        } else {
          waiters.push(run);
        }
        return next.promise;
      },
      "catch": function (onRejected) {
        return promise.then(null, onRejected);
      }
    };

    return {
      promise: promise,
      resolve: function (v) { settle(false, v); },
      reject: function (e) { settle(true, e); }
    };
  }

  function wrapThenable(thenable) {
    var d = defer();
    thenable.then(function (result) {
      d.resolve(result);
    }, function (error) {
      d.reject(error);
    });
    return d.promise;
  }

  function resolved(value) {
    var d = defer();
    d.resolve(value);
    return d.promise;
  }

  function rejected(message) {
    var d = defer();
    d.reject(message);
    return d.promise;
  }

  var busyStack = [];

  function pushBusy(message) {
    busyStack.push(String(message || "Contacting Google Drive..."));
    if (api.setBusy) api.setBusy(busyStack[busyStack.length - 1]);
  }

  function popBusy() {
    if (busyStack.length) busyStack.pop();
    if (!api.setBusy) return;
    api.setBusy(busyStack.length ? busyStack[busyStack.length - 1] : "");
  }

  function withBusy(message, work) {
    pushBusy(message);
    var pending;
    try {
      pending = work();
    } catch (error) {
      popBusy();
      return rejected(error && error.message ? error.message : String(error));
    }
    return wrapThenable(pending).then(function (value) {
      popBusy();
      return value;
    }, function (error) {
      popBusy();
      throw error;
    });
  }

  function formEncode(params) {
    var parts = [];
    for (var key in params) {
      if (!Object.prototype.hasOwnProperty.call(params, key)) continue;
      if (params[key] == null || params[key] === "") continue;
      parts.push(encodeURIComponent(key) + "=" + encodeURIComponent(String(params[key])));
    }
    return parts.join("&");
  }

  function escapeQuery(text) {
    return String(text).replace(/\\/g, "\\\\").replace(/'/g, "\\'");
  }

  function parseJson(text, fallbackMessage) {
    try {
      return text ? JSON.parse(text) : {};
    } catch (error) {
      throw new Error(fallbackMessage || "Invalid JSON response from Google.");
    }
  }

  function extractError(response, fallback) {
    if (!response) return fallback || "Request failed.";
    try {
      var parsed = JSON.parse(response.body || "{}");
      if (parsed.error_description) return String(parsed.error_description);
      if (parsed.error && typeof parsed.error === "object" && parsed.error.message) {
        return String(parsed.error.message);
      }
      if (typeof parsed.error === "string") return parsed.error;
    } catch (ignored) {}
    return fallback || ("HTTP " + response.status + " " + (response.statusText || "")).trim();
  }

  function oauthClientId() {
    var configured = typeof keyviperOauth === "object" && keyviperOauth ? keyviperOauth : {};
    var clients = configured.clients || {};
    var platform = api.platform ? api.platform() : "";
    var specific = clients[platform];
    if (specific && String(specific).trim()) return String(specific).trim();
    return String(configured.clientId || "").trim();
  }

  // Linux uses the public Android client. That client rejects loopback and
  // has no secret, so the browser must return through its custom scheme.
  function linuxRedirectUri() {
    if (!api.platform || api.platform() !== "linux") return "";
    var clientId = oauthClientId();
    var suffix = ".apps.googleusercontent.com";
    if (!clientId || clientId.indexOf(suffix) !== clientId.length - suffix.length) return "";
    var prefix = clientId.substring(0, clientId.length - suffix.length);
    if (!prefix) return "";
    return "com.googleusercontent.apps." + prefix + ":/oauth2redirect";
  }

  function rightRotate(value, bits) {
    return (value >>> bits) | (value << (32 - bits));
  }

  function sha256Bytes(text) {
    var k = [
      0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
      0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
      0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
      0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
      0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
      0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
      0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
      0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
    ];
    var bytes = [];
    var i;
    for (i = 0; i < text.length; i += 1) bytes.push(text.charCodeAt(i) & 255);
    var bitLength = bytes.length * 8;
    bytes.push(0x80);
    while ((bytes.length % 64) !== 56) bytes.push(0);
    var high = Math.floor(bitLength / 0x100000000);
    var low = bitLength >>> 0;
    for (i = 3; i >= 0; i -= 1) bytes.push((high >>> (i * 8)) & 255);
    for (i = 3; i >= 0; i -= 1) bytes.push((low >>> (i * 8)) & 255);
    var hash = [
      0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
      0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19
    ];
    var offset;
    for (offset = 0; offset < bytes.length; offset += 64) {
      var words = [];
      for (i = 0; i < 16; i += 1) {
        var index = offset + i * 4;
        words[i] = ((bytes[index] << 24) | (bytes[index + 1] << 16) | (bytes[index + 2] << 8) | bytes[index + 3]) >>> 0;
      }
      for (i = 16; i < 64; i += 1) {
        var s0 = rightRotate(words[i - 15], 7) ^ rightRotate(words[i - 15], 18) ^ (words[i - 15] >>> 3);
        var s1 = rightRotate(words[i - 2], 17) ^ rightRotate(words[i - 2], 19) ^ (words[i - 2] >>> 10);
        words[i] = (words[i - 16] + s0 + words[i - 7] + s1) >>> 0;
      }
      var a = hash[0];
      var b = hash[1];
      var c = hash[2];
      var d = hash[3];
      var e = hash[4];
      var f = hash[5];
      var g = hash[6];
      var h = hash[7];
      for (i = 0; i < 64; i += 1) {
        s1 = rightRotate(e, 6) ^ rightRotate(e, 11) ^ rightRotate(e, 25);
        var ch = (e & f) ^ ((~e) & g);
        var temp1 = (h + s1 + ch + k[i] + words[i]) >>> 0;
        s0 = rightRotate(a, 2) ^ rightRotate(a, 13) ^ rightRotate(a, 22);
        var maj = (a & b) ^ (a & c) ^ (b & c);
        var temp2 = (s0 + maj) >>> 0;
        h = g;
        g = f;
        f = e;
        e = (d + temp1) >>> 0;
        d = c;
        c = b;
        b = a;
        a = (temp1 + temp2) >>> 0;
      }
      hash[0] = (hash[0] + a) >>> 0;
      hash[1] = (hash[1] + b) >>> 0;
      hash[2] = (hash[2] + c) >>> 0;
      hash[3] = (hash[3] + d) >>> 0;
      hash[4] = (hash[4] + e) >>> 0;
      hash[5] = (hash[5] + f) >>> 0;
      hash[6] = (hash[6] + g) >>> 0;
      hash[7] = (hash[7] + h) >>> 0;
    }
    var out = [];
    for (i = 0; i < hash.length; i += 1) {
      out.push((hash[i] >>> 24) & 255, (hash[i] >>> 16) & 255, (hash[i] >>> 8) & 255, hash[i] & 255);
    }
    return out;
  }

  function bytesToHex(bytes) {
    var hex = "0123456789abcdef";
    var out = "";
    var i;
    for (i = 0; i < bytes.length; i += 1) {
      out += hex.charAt((bytes[i] >> 4) & 15) + hex.charAt(bytes[i] & 15);
    }
    return out;
  }

  function bytesToBase64Url(bytes) {
    var chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    var out = "";
    var i;
    for (i = 0; i < bytes.length; i += 3) {
      var b0 = bytes[i];
      var b1 = i + 1 < bytes.length ? bytes[i + 1] : 0;
      var b2 = i + 2 < bytes.length ? bytes[i + 2] : 0;
      var triple = (b0 << 16) | (b1 << 8) | b2;
      out += chars.charAt((triple >> 18) & 63);
      out += chars.charAt((triple >> 12) & 63);
      out += i + 1 < bytes.length ? chars.charAt((triple >> 6) & 63) : "=";
      out += i + 2 < bytes.length ? chars.charAt(triple & 63) : "=";
    }
    return out.replace(/=+$/g, "").replace(/\+/g, "-").replace(/\//g, "_");
  }

  function sha256Hex(text) {
    return bytesToHex(sha256Bytes(String(text == null ? "" : text)));
  }

  function codeChallenge(verifier) {
    return bytesToBase64Url(sha256Bytes(String(verifier)));
  }

  function md5Hex(text) {
    var source = String(text == null ? "" : text);
    var s = [
      7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
      5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20,
      4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
      6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21
    ];
    var k = [
      0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
      0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
      0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
      0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
      0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
      0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
      0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
      0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391
    ];
    var bytes = [];
    var i;
    for (i = 0; i < source.length; i += 1) bytes.push(source.charCodeAt(i) & 255);
    var bitLength = bytes.length * 8;
    bytes.push(0x80);
    while ((bytes.length % 64) !== 56) bytes.push(0);
    var low = bitLength >>> 0;
    var high = Math.floor(bitLength / 0x100000000);
    bytes.push(low & 255, (low >>> 8) & 255, (low >>> 16) & 255, (low >>> 24) & 255);
    bytes.push(high & 255, (high >>> 8) & 255, (high >>> 16) & 255, (high >>> 24) & 255);
    var a0 = 0x67452301;
    var b0 = 0xefcdab89;
    var c0 = 0x98badcfe;
    var d0 = 0x10325476;
    var offset;
    for (offset = 0; offset < bytes.length; offset += 64) {
      var words = [];
      for (i = 0; i < 16; i += 1) {
        var index = offset + i * 4;
        words[i] = (bytes[index] | (bytes[index + 1] << 8) | (bytes[index + 2] << 16) | (bytes[index + 3] << 24)) >>> 0;
      }
      var a = a0;
      var b = b0;
      var c = c0;
      var d = d0;
      for (i = 0; i < 64; i += 1) {
        var f;
        var g;
        if (i < 16) {
          f = (b & c) | ((~b) & d);
          g = i;
        } else if (i < 32) {
          f = (d & b) | ((~d) & c);
          g = (5 * i + 1) % 16;
        } else if (i < 48) {
          f = b ^ c ^ d;
          g = (3 * i + 5) % 16;
        } else {
          f = c ^ (b | (~d));
          g = (7 * i) % 16;
        }
        f = (f + a + k[i] + words[g]) >>> 0;
        a = d;
        d = c;
        c = b;
        b = (b + ((f << s[i]) | (f >>> (32 - s[i])))) >>> 0;
      }
      a0 = (a0 + a) >>> 0;
      b0 = (b0 + b) >>> 0;
      c0 = (c0 + c) >>> 0;
      d0 = (d0 + d) >>> 0;
    }
    function word(value) {
      return bytesToHex([value & 255, (value >>> 8) & 255, (value >>> 16) & 255, (value >>> 24) & 255]);
    }
    return word(a0) + word(b0) + word(c0) + word(d0);
  }

  function buildMultipart(metadata, content) {
    var boundary = "allwhither_kv_" + String(Date.now()) + "_" + Math.floor(Math.random() * 1000000);
    while (content.indexOf(boundary) !== -1) {
      boundary += "_x";
    }
    var body =
      "--" + boundary + "\r\n" +
      "Content-Type: application/json; charset=UTF-8\r\n\r\n" +
      JSON.stringify(metadata) + "\r\n" +
      "--" + boundary + "\r\n" +
      "Content-Type: " + FILE_MIME + "\r\n\r\n" +
      content + "\r\n" +
      "--" + boundary + "--";
    return {
      contentType: "multipart/related; boundary=" + boundary,
      body: body
    };
  }

  function metadataFor(name, parents, content) {
    var metadata = {
      name: name,
      mimeType: FILE_MIME,
      appProperties: { sha256: sha256Hex(content) }
    };
    if (parents) metadata.parents = parents;
    return metadata;
  }

  var configChain = null;

  function saveConfig() {
    var payload = JSON.stringify({
      oauthClientId: state.oauthClientId || oauthClientId(),
      accessToken: state.accessToken || "",
      refreshToken: state.refreshToken || "",
      expiresAt: state.expiresAt || 0,
      folderName: state.folderName || FOLDER_NAME,
      fileName: state.fileName || FILE_NAME,
      folderId: state.folderId || "",
      fileId: state.fileId || "",
      backupFileId: state.backupFileId || "",
      revisionId: state.revisionId || "",
      contentMd5: state.contentMd5 || "",
      contentSha256: state.contentSha256 || "",
      vaultChosen: Boolean(state.vaultChosen)
    });
    function write() {
      if (!api.file || typeof api.file.write !== "function") return resolved(false);
      return wrapThenable(api.file.write(CONFIG_FILE, payload)).then(function () {
        return true;
      }, function () {
        return false;
      });
    }
    configChain = configChain ? configChain.then(write, write) : write();
    return configChain;
  }

  function applyRemembered(folderName, fileName, drive) {
    var folder = String(folderName || "").trim() || FOLDER_NAME;
    var file = String(fileName || "").trim() || FILE_NAME;
    state.folderName = folder;
    state.fileName = file;
    if (drive) {
      if (drive.folderName) state.folderName = drive.folderName;
      if (drive.folderId) state.folderId = drive.folderId;
      if (drive.fileId) state.fileId = drive.fileId;
      if (drive.backupFileId != null) state.backupFileId = drive.backupFileId || "";
      if (drive.revisionId != null) state.revisionId = drive.revisionId || "";
      if (drive.contentMd5 != null) state.contentMd5 = drive.contentMd5 || "";
      if (drive.contentSha256 != null) state.contentSha256 = drive.contentSha256 || "";
      if (fileName) state.fileName = file;
      if (drive.name) state.fileName = drive.name;
    }
    state.vaultChosen = Boolean(state.fileId || state.fileName);
    state.vaultChosenLegacy = false;
    state.oauthClientId = oauthClientId();
  }

  this.getState = function() {
    return state;
  };

  this.scope = function() {
    return DRIVE_SCOPE;
  };

  this.codeChallenge = codeChallenge;
  this.sha256Hex = sha256Hex;
  this.md5Hex = md5Hex;

  this.setSettings = function(settings) {
    if (!settings) return;
    if (settings.folderName != null) {
      var folder = String(settings.folderName).trim();
      state.folderName = folder || FOLDER_NAME;
    }
    if (settings.fileName != null) {
      var file = String(settings.fileName).trim();
      if (file) state.fileName = file;
    }
  };

  this.isSignedIn = function() {
    return Boolean(state.refreshToken || (state.accessToken && Date.now() < state.expiresAt - 30000));
  };

  this.hasChosenVault = function() {
    return Boolean(state.vaultChosen && (state.fileId || String(state.fileName || "").trim()));
  };

  this.rememberVault = function(folderName, fileName, drive) {
    var file = String(fileName || (drive && drive.name) || "").trim();
    if (!file && !(drive && drive.fileId)) return resolved(false);
    applyRemembered(folderName, file || FILE_NAME, drive);
    return saveConfig();
  };

  this.dismissLegacyVault = function() {
    if (!state.vaultChosenLegacy) return resolved(false);
    state.vaultChosenLegacy = false;
    state.vaultChosen = false;
    return saveConfig();
  };

  this.loadConfig = function() {
    if (!api.file || typeof api.file.exists !== "function") return resolved(state);
    return wrapThenable(api.file.exists(CONFIG_FILE)).then(function (exists) {
      if (!exists) return state;
      return wrapThenable(api.file.read(CONFIG_FILE)).then(function (raw) {
        var scrubSecret = false;
        try {
          var saved = JSON.parse(raw || "{}");
          if (saved && typeof saved === "object") {
            scrubSecret = typeof saved.clientSecret === "string" && saved.clientSecret !== "";
            if (typeof saved.accessToken === "string") state.accessToken = saved.accessToken;
            if (typeof saved.refreshToken === "string") state.refreshToken = saved.refreshToken;
            if (typeof saved.expiresAt === "number") state.expiresAt = saved.expiresAt;
            if (typeof saved.folderName === "string" && saved.folderName) state.folderName = saved.folderName;
            if (typeof saved.fileName === "string" && saved.fileName) state.fileName = saved.fileName;
            if (typeof saved.folderId === "string") state.folderId = saved.folderId;
            if (typeof saved.fileId === "string") state.fileId = saved.fileId;
            if (typeof saved.backupFileId === "string") state.backupFileId = saved.backupFileId;
            if (typeof saved.revisionId === "string") state.revisionId = saved.revisionId;
            if (typeof saved.contentMd5 === "string") state.contentMd5 = saved.contentMd5;
            if (typeof saved.contentSha256 === "string") state.contentSha256 = saved.contentSha256;
            if (typeof saved.oauthClientId === "string") state.oauthClientId = saved.oauthClientId;
            if (typeof saved.vaultChosen === "boolean") {
              state.vaultChosen = saved.vaultChosen;
              state.vaultChosenLegacy = false;
            } else {
              var hadSession = Boolean(saved.refreshToken || saved.manualAccessToken || saved.accessToken);
              state.vaultChosen = Boolean(saved.fileName && hadSession);
              state.vaultChosenLegacy = state.vaultChosen;
            }
            var savedClient = state.oauthClientId || (typeof saved.clientId === "string" ? saved.clientId : "");
            var appClient = oauthClientId();
            if (savedClient && appClient && savedClient !== appClient) {
              state.accessToken = "";
              state.refreshToken = "";
              state.expiresAt = 0;
              state.folderId = "";
              state.fileId = "";
              state.backupFileId = "";
              state.revisionId = "";
              state.contentMd5 = "";
              state.contentSha256 = "";
              state.vaultChosen = false;
              state.vaultChosenLegacy = false;
              state.oauthClientId = "";
              scrubSecret = true;
            }
          }
        } catch (ignored) {}
        if (!scrubSecret) return state;
        return saveConfig().then(function () {
          return state;
        });
      }, function () {
        return state;
      });
    }, function () {
      return state;
    });
  };

  this.persist = function() {
    return saveConfig();
  };

  this.signOut = function() {
    state.accessToken = "";
    state.refreshToken = "";
    state.expiresAt = 0;
    return saveConfig();
  };

  this.forgetSettings = function() {
    state.accessToken = "";
    state.refreshToken = "";
    state.expiresAt = 0;
    state.vaultChosen = false;
    state.vaultChosenLegacy = false;
    return saveConfig();
  };

  function storeTokens(data) {
    state.accessToken = data.access_token;
    if (data.refresh_token) state.refreshToken = data.refresh_token;
    state.expiresAt = Date.now() + ((Number(data.expires_in) || 3600) * 1000);
    state.oauthClientId = oauthClientId();
    return saveConfig().then(function () {
      return true;
    });
  }

  function exchangeCode(code, verifier, redirectUri) {
    var clientId = oauthClientId();
    return wrapThenable(api.http.post(TOKEN_URL, {
      headers: { "Content-Type": "application/x-www-form-urlencoded" },
      body: formEncode({
        client_id: clientId,
        code: code,
        code_verifier: verifier,
        grant_type: "authorization_code",
        redirect_uri: redirectUri
      })
    })).then(function (response) {
      var data = parseJson(response.body);
      if (!response.ok || !data.access_token) {
        throw new Error(extractError(response, "Google did not finish signing you in."));
      }
      return storeTokens(data);
    });
  }

  function authorizationUrl(redirectUri, verifier, stateToken, pickFile) {
    var fields = {
      client_id: oauthClientId(),
      redirect_uri: redirectUri,
      response_type: "code",
      scope: DRIVE_SCOPE,
      code_challenge: codeChallenge(verifier),
      code_challenge_method: "S256",
      state: stateToken,
      access_type: "offline",
      prompt: "consent",
      include_granted_scopes: "false"
    };
    if (pickFile) fields.trigger_onepick = "true";
    return AUTH_URL + "?" + formEncode(fields);
  }

  function firstPickedId(result) {
    if (!result) return "";
    var raw = result.pickedFileIds || result.picked_file_ids || "";
    var parts = String(raw).split(",");
    var i;
    for (i = 0; i < parts.length; i += 1) {
      var id = String(parts[i] || "").trim();
      if (id) return id;
    }
    return "";
  }

  function requestOauth(pickFile) {
    var clientId = oauthClientId();
    if (!clientId) {
      return rejected("This build has no Google sign-in client yet.");
    }
    if (!api.oauth || typeof api.oauth.begin !== "function" || typeof api.oauth.finish !== "function") {
      return rejected("This platform cannot open the Google sign-in page.");
    }
    var verifier;
    var stateToken;
    try {
      verifier = String(api.oauth.random(32) || "");
      stateToken = String(api.oauth.random(16) || "");
    } catch (error) {
      return rejected(error && error.message ? error.message : String(error));
    }
    if (verifier.length < 43 || stateToken.length < 22) {
      return rejected("This platform cannot open the Google sign-in page.");
    }
    var redirectHint = linuxRedirectUri();
    var started = redirectHint ? api.oauth.begin(redirectHint) : api.oauth.begin();
    return wrapThenable(started).then(function (redirectUri) {
      redirectUri = String(redirectUri || "");
      if (!redirectUri) throw new Error("This platform did not provide a Google sign-in return address.");
      var url = authorizationUrl(redirectUri, verifier, stateToken, pickFile);
      var pending = { verifier: verifier, state: stateToken, redirectUri: redirectUri };
      return wrapThenable(api.oauth.finish(url, pending)).then(function (result) {
        if (!result) return null;
        if (result.error) throw new Error(result.error === "access_denied" ? "Google sign-in was canceled." : String(result.error));
        if (!result.code) throw new Error("Google did not return a sign-in code.");
        if (result.state && result.state !== stateToken) {
          throw new Error("Google sign-in returned an unexpected response.");
        }
        return exchangeCode(result.code, verifier, redirectUri).then(function () {
          return result;
        });
      });
    });
  }

  function openExistingFile(fileId) {
    return getFile(fileId).then(function (meta) {
      if (!meta || meta.trashed) throw new Error("That Google Drive file is no longer available.");
      if (meta.mimeType === FOLDER_MIME) throw new Error("Choose a vault file, not a folder.");
      return gdrive.downloadFile(meta.id).then(function (content) {
        if (!content) throw new Error("That Google Drive file is empty.");
        var hashes = verifyContents(meta, content);
        var parentId = meta.parents && meta.parents.length ? meta.parents[0] : "";
        return getFile(parentId).then(function (folder) {
          var parent = folder && folder.id ? folder : { id: parentId, name: "" };
          var backupName = backupNameFor(meta.name || FILE_NAME);
          var backupLookup = parent.id
            ? gdrive.findFileInFolder(parent.id, backupName)
            : resolved(null);
          return backupLookup.then(function (backup) {
            return rememberOpened(parent, meta, backup, hashes, content);
          }, function () {
            return rememberOpened(parent, meta, null, hashes, content);
          });
        });
      });
    });
  }

  function rememberOpened(folder, meta, backup, hashes, content) {
    var ref = driveReference(
      folder && folder.id ? folder : null,
      meta,
      backup && !backup.trashed ? backup.id : "",
      hashes
    );
    if (folder && folder.id) ref.folderId = folder.id;
    if (folder && folder.name) ref.folderName = folder.name;
    return gdrive.rememberVault(ref.folderName, ref.name, ref).then(function () {
      return { name: ref.name, content: content, drive: ref };
    });
  }

  this.connect = function() {
    return withBusy("Waiting for Google sign-in...", function () {
      return requestOauth(false).then(function (result) {
        return Boolean(result);
      });
    });
  };

  this.pickVault = function() {
    return withBusy("Choose a vault file in Google Drive...", function () {
      return requestOauth(true).then(function (result) {
        if (!result) return null;
        var fileId = firstPickedId(result);
        if (!fileId) throw new Error("Choose a vault file in Google Drive.");
        return openExistingFile(fileId);
      });
    });
  };

  this.completeBrowserSignIn = function() {
    if (!api.oauth || typeof api.oauth.takeResult !== "function") return resolved(false);
    return wrapThenable(api.oauth.takeResult()).then(function (result) {
      if (!result || !result.code) return false;
      if (result.state && result.expectedState && result.state !== result.expectedState) {
        throw new Error("Google sign-in returned an unexpected response.");
      }
      return withBusy("Finishing Google sign-in...", function () {
        return exchangeCode(result.code, result.verifier, result.redirectUri).then(function () {
          var fileId = firstPickedId(result);
          if (!fileId) return true;
          return openExistingFile(fileId);
        });
      });
    });
  };

  function refreshAccessToken() {
    if (!oauthClientId() || !state.refreshToken) {
      return rejected("The Google connection expired. Connect Google Drive again.");
    }
    return wrapThenable(api.http.post(TOKEN_URL, {
      headers: { "Content-Type": "application/x-www-form-urlencoded" },
      body: formEncode({
        client_id: oauthClientId(),
        refresh_token: state.refreshToken,
        grant_type: "refresh_token"
      })
    })).then(function (response) {
      if (!response.ok) {
        throw new Error(extractError(response, "Could not renew the Google connection. Connect Google Drive again."));
      }
      var data = parseJson(response.body);
      if (!data.access_token) throw new Error("Google did not return an access token.");
      return storeTokens(data);
    });
  }

  function ensureAccessToken() {
    if (state.accessToken && Date.now() < state.expiresAt - 60000) return resolved(state.accessToken);
    if (state.refreshToken && oauthClientId()) {
      return refreshAccessToken().then(function () {
        return state.accessToken;
      });
    }
    return rejected("Not signed in to Google Drive.");
  }

  function driveRequest(method, url, headers, body, allowRefresh) {
    return ensureAccessToken().then(function (token) {
      var reqHeaders = {};
      if (headers) {
        for (var key in headers) {
          if (Object.prototype.hasOwnProperty.call(headers, key)) reqHeaders[key] = headers[key];
        }
      }
      reqHeaders.Authorization = "Bearer " + token;
      var opts = { headers: reqHeaders };
      if (body != null) opts.body = body;
      return wrapThenable(api.http.request(method, url, opts)).then(function (response) {
        if (response.status === 401 && allowRefresh !== false && state.refreshToken && oauthClientId()) {
          return refreshAccessToken().then(function () {
            return driveRequest(method, url, headers, body, false);
          });
        }
        return response;
      });
    });
  }

  function getFile(fileId) {
    if (!fileId) return resolved(null);
    var url = FILES_URL + "/" + encodeURIComponent(fileId) + "?fields=" + encodeURIComponent(FILE_FIELDS);
    return driveRequest("GET", url, null, null).then(function (response) {
      if (response.status === 404) return null;
      if (!response.ok) throw new Error(extractError(response, "Could not open the Google Drive file."));
      return parseJson(response.body);
    });
  }

  function listFiles(query) {
    function page(token, accumulated) {
      var url = FILES_URL + "?q=" + encodeURIComponent(query) +
        "&fields=" + encodeURIComponent("nextPageToken,files(" + FILE_FIELDS + ")") +
        "&pageSize=100&spaces=drive";
      if (token) url += "&pageToken=" + encodeURIComponent(token);
      return driveRequest("GET", url, null, null).then(function (response) {
        if (!response.ok) throw new Error(extractError(response, "Could not list Google Drive files."));
        var data = parseJson(response.body);
        var files = Array.isArray(data.files) ? data.files : [];
        var all = accumulated.concat(files);
        if (data.nextPageToken && all.length < 1000) return page(data.nextPageToken, all);
        return all;
      });
    }
    return page("", []);
  }

  function createFolder() {
    var url = FILES_URL + "?fields=" + encodeURIComponent("id,name,mimeType");
    return driveRequest(
      "POST",
      url,
      { "Content-Type": "application/json; charset=UTF-8" },
      JSON.stringify({ name: FOLDER_NAME, mimeType: FOLDER_MIME })
    ).then(function (response) {
      if (!response.ok) throw new Error(extractError(response, "Could not create the Password Manager folder."));
      var created = parseJson(response.body);
      state.folderId = created.id || "";
      state.folderName = created.name || FOLDER_NAME;
      return created;
    });
  }

  // drive.file can see only files this app created. A saved id still works
  // after a rename or move. A name search is only the fallback when the id is gone.
  function resolveFolder() {
    function searchOrCreate() {
      var query = "mimeType = '" + FOLDER_MIME + "' and name = '" + escapeQuery(FOLDER_NAME) + "' and trashed = false";
      return listFiles(query).then(function (folders) {
        if (!folders.length) return createFolder();
        return listFiles(
          "name = '" + escapeQuery(FILE_NAME) + "' and trashed = false and mimeType != '" + FOLDER_MIME + "'"
        ).then(function (vaults) {
          var i;
          var j;
          for (i = 0; i < vaults.length; i += 1) {
            var parents = vaults[i].parents || [];
            for (j = 0; j < folders.length; j += 1) {
              if (parents.indexOf(folders[j].id) >= 0) return folders[j];
            }
          }
          return folders[0];
        });
      });
    }
    if (!state.folderId) return searchOrCreate();
    return getFile(state.folderId).then(function (meta) {
      if (meta && !meta.trashed && meta.mimeType === FOLDER_MIME) {
        state.folderName = meta.name || state.folderName || FOLDER_NAME;
        return meta;
      }
      state.folderId = "";
      return searchOrCreate();
    });
  }

  function resolveFile(folder) {
    function search(lost) {
      var query = "name = '" + escapeQuery(FILE_NAME) + "' and trashed = false and mimeType != '" + FOLDER_MIME + "'";
      return listFiles(query).then(function (files) {
        var inFolder = [];
        var i;
        for (i = 0; i < files.length; i += 1) {
          var parents = files[i].parents || [];
          if (folder && parents.indexOf(folder.id) >= 0) inFolder.push(files[i]);
        }
        var chosen = inFolder.length ? inFolder[0] : (files.length ? files[0] : null);
        return { record: chosen, lost: chosen ? false : lost };
      });
    }
    if (!state.fileId) return search(false);
    return getFile(state.fileId).then(function (meta) {
      if (meta && !meta.trashed && meta.mimeType !== FOLDER_MIME) {
        state.fileName = meta.name || state.fileName || FILE_NAME;
        return { record: meta, lost: false };
      }
      state.fileId = "";
      state.revisionId = "";
      state.contentMd5 = "";
      state.contentSha256 = "";
      return search(true);
    });
  }

  function verifyContents(meta, content) {
    var actualMd5 = md5Hex(content);
    if (meta.md5Checksum && actualMd5 !== meta.md5Checksum) {
      throw new Error("The vault file on Google Drive failed its integrity check, so it was not opened.");
    }
    var expected = meta.appProperties && meta.appProperties.sha256;
    var actualSha = sha256Hex(content);
    if (expected && actualSha !== expected) {
      throw new Error("The vault file on Google Drive was changed outside Key Viper, so it was not opened.");
    }
    return { md5: actualMd5, sha256: actualSha };
  }

  function driveReference(folder, fileMeta, backupId, hashes) {
    return {
      folderName: (folder && folder.name) || state.folderName || FOLDER_NAME,
      folderId: (folder && folder.id) || state.folderId || "",
      fileId: fileMeta.id,
      backupFileId: backupId || "",
      revisionId: fileMeta.headRevisionId || "",
      contentMd5: (hashes && hashes.md5) || fileMeta.md5Checksum || "",
      contentSha256: (hashes && hashes.sha256) || "",
      etag: fileMeta.etag || "",
      name: fileMeta.name || state.fileName || FILE_NAME
    };
  }

  this.findFolder = function() {
    return resolveFolder();
  };

  this.ensureFolder = function() {
    return withBusy("Preparing the Password Manager folder...", function () {
      return resolveFolder();
    });
  };

  this.listFolderFiles = function() {
    return resolveFolder().then(function (folder) {
      if (!folder) return [];
      var query = "'" + escapeQuery(folder.id) + "' in parents and trashed = false and mimeType != '" + FOLDER_MIME + "'";
      return listFiles(query);
    });
  };

  this.findFileInFolder = function(folderId, fileName) {
    var query = "'" + escapeQuery(folderId) + "' in parents and name = '" + escapeQuery(fileName) + "' and trashed = false";
    return listFiles(query).then(function (files) {
      return files.length ? files[0] : null;
    });
  };

  this.downloadFile = function(fileId) {
    var url = FILES_URL + "/" + encodeURIComponent(fileId) + "?alt=media";
    return driveRequest("GET", url, null, null).then(function (response) {
      if (!response.ok) throw new Error(extractError(response, "Could not download the vault from Google Drive."));
      return response.body || "";
    });
  };

  function createFileInFolder(folderId, fileName, content) {
    var multi = buildMultipart(metadataFor(fileName, [folderId], content), content);
    var url = UPLOAD_URL + "?uploadType=multipart&fields=" + encodeURIComponent(FILE_FIELDS);
    return driveRequest("POST", url, { "Content-Type": multi.contentType }, multi.body).then(function (response) {
      if (!response.ok) throw new Error(extractError(response, "Could not upload '" + fileName + "' to Google Drive."));
      return parseJson(response.body);
    });
  }

  function updateFileContent(fileId, content, etag) {
    var multi = buildMultipart({
      mimeType: FILE_MIME,
      appProperties: { sha256: sha256Hex(content) }
    }, content);
    var url = UPLOAD_URL + "/" + encodeURIComponent(fileId) + "?uploadType=multipart&fields=" + encodeURIComponent(FILE_FIELDS);
    var headers = { "Content-Type": multi.contentType };
    if (etag) headers["If-Match"] = etag;
    return driveRequest("PATCH", url, headers, multi.body).then(function (response) {
      if (response.status === 412) throw new Error(CONFLICT);
      if (response.status === 404) return null;
      if (!response.ok) throw new Error(extractError(response, "Could not update the vault on Google Drive."));
      return parseJson(response.body);
    });
  }

  function updateOrCreate(fileId, folderId, fileName, content, etag) {
    if (!fileId) return createFileInFolder(folderId, fileName, content);
    return updateFileContent(fileId, content, etag).then(function (updated) {
      if (updated && updated.id) return updated;
      return createFileInFolder(folderId, fileName, content);
    });
  }

  function backupNameFor(fileName) {
    return String(fileName || FILE_NAME) + ".bak";
  }

  function writeBackupInFolder(folderId, vaultName, backupContent, knownBackupId) {
    var backupName = backupNameFor(vaultName);
    var lookup = knownBackupId
      ? getFile(knownBackupId).then(function (meta) {
          return meta && !meta.trashed ? meta : null;
        })
      : gdrive.findFileInFolder(folderId, backupName);
    return lookup.then(function (existing) {
      if (existing && existing.id) return updateOrCreate(existing.id, folderId, backupName, backupContent, null);
      return createFileInFolder(folderId, backupName, backupContent);
    });
  }

  function assertCurrent(driveRef) {
    if (!driveRef || !driveRef.fileId) return resolved(null);
    return getFile(driveRef.fileId).then(function (meta) {
      if (!meta || meta.trashed) {
        throw new Error("The vault file is no longer in Google Drive, so this copy was not uploaded.");
      }
      if (driveRef.revisionId && meta.headRevisionId && meta.headRevisionId !== driveRef.revisionId) {
        throw new Error(CONFLICT);
      }
      if (driveRef.contentMd5 && meta.md5Checksum && meta.md5Checksum !== driveRef.contentMd5) {
        throw new Error(CONFLICT);
      }
      return meta;
    });
  }

  function finishSaved(folder, savedFile, backupFileId, content) {
    var hashes = { md5: md5Hex(content), sha256: sha256Hex(content) };
    var ref = driveReference(folder, savedFile, backupFileId, hashes);
    ref.contentMd5 = savedFile.md5Checksum || hashes.md5;
    ref.contentSha256 = hashes.sha256;
    ref.revisionId = savedFile.headRevisionId || ref.revisionId;
    return gdrive.rememberVault(ref.folderName, ref.name, ref).then(function () {
      return { name: ref.name, drive: ref };
    });
  }

  this.prepareVault = function() {
    return withBusy("Syncing the vault from Google Drive...", function () {
      return resolveFolder().then(function (folder) {
      state.folderId = folder.id || state.folderId;
      state.folderName = folder.name || FOLDER_NAME;
      return resolveFile(folder).then(function (found) {
        if (!found.record) {
          state.fileId = "";
          return saveConfig().then(function () {
            return { folder: folder, file: null, lost: Boolean(found.lost) };
          });
        }
        var record = found.record;
        return gdrive.downloadFile(record.id).then(function (content) {
          var hashes = verifyContents(record, content);
          var backupLookup = state.backupFileId
            ? getFile(state.backupFileId)
            : gdrive.findFileInFolder(folder.id, backupNameFor(record.name || FILE_NAME));
          return backupLookup.then(function (backup) {
            var ref = driveReference(folder, record, backup && !backup.trashed ? backup.id : "", hashes);
            return gdrive.rememberVault(ref.folderName, ref.name, ref).then(function () {
              return {
                folder: folder,
                lost: false,
                file: { name: ref.name, content: content, drive: ref }
              };
            });
          });
        });
      });
    });
    });
  };

  this.openVault = function() {
    return gdrive.prepareVault().then(function (place) {
      if (!place.file) {
        throw new Error(place.lost
          ? "The vault file is no longer in Google Drive."
          : "There is no vault in the Password Manager folder yet.");
      }
      return place.file;
    });
  };

  this.createVault = function(folderName, fileName, encryptedContent) {
    var requested = String(fileName || "").trim() || FILE_NAME;
    return withBusy("Creating the vault on Google Drive...", function () {
      return resolveFolder().then(function (folder) {
      return resolveFile(folder).then(function (found) {
        if (found.record && found.record.id) {
          var existingName = found.record.name || requested;
          return gdrive.downloadFile(found.record.id).then(function (previousContent) {
            return writeBackupInFolder(folder.id, existingName, previousContent || encryptedContent, state.backupFileId).then(function (backupFile) {
              return updateOrCreate(found.record.id, folder.id, existingName, encryptedContent, found.record.etag).then(function (updated) {
                return finishSaved(folder, updated, backupFile.id || null, encryptedContent);
              });
            }, function (err) {
              throw new Error("Could not back up the existing vault '" + existingName + "'. It was left unchanged.\n\n" + err);
            });
          });
        }
        return createFileInFolder(folder.id, requested, encryptedContent).then(function (created) {
          return writeBackupInFolder(folder.id, requested, encryptedContent, null).then(function (backupFile) {
            return finishSaved(folder, created, backupFile.id || null, encryptedContent);
          }, function (err) {
            throw new Error(
              "Created '" + requested + "' on Google Drive, but could not write the backup copy '" +
              backupNameFor(requested) + "'.\n\n" + err
            );
          });
        });
      });
    });
    });
  };

  this.saveVaultWithBackup = function(driveRef, vaultName, newCiphertext, originalCiphertext) {
    if (!driveRef || !(driveRef.folderId || driveRef.folderName || state.folderId)) {
      return rejected("Missing Google Drive location for this vault.");
    }
    var name = vaultName || driveRef.name || state.fileName || FILE_NAME;
    return withBusy("Saving the vault to Google Drive...", function () {
      return assertCurrent(driveRef).then(function (current) {
      var folderPromise = driveRef.folderId || state.folderId
        ? getFile(driveRef.folderId || state.folderId).then(function (folder) {
            if (folder && !folder.trashed) return folder;
            return resolveFolder();
          })
        : resolveFolder();
      return folderPromise.then(function (folderRecord) {
        var folderId = folderRecord.id;
        var etag = current && current.etag;
        var fileId = (current && current.id) || driveRef.fileId;
        var originalPromise = originalCiphertext
          ? resolved(originalCiphertext)
          : (fileId ? gdrive.downloadFile(fileId) : resolved(""));
        return originalPromise.then(function (backupContent) {
          var backupStep = backupContent
            ? writeBackupInFolder(folderId, name, backupContent, driveRef.backupFileId).then(function (backupFile) {
                return backupFile && backupFile.id ? backupFile.id : driveRef.backupFileId;
              }, function (err) {
                throw new Error("Could not update backup in Google Drive; original vault was left untouched.\n\n" + err);
              })
            : resolved(driveRef.backupFileId || null);
          return backupStep.then(function (backupFileId) {
            return updateOrCreate(fileId, folderId, name, newCiphertext, etag).then(function (savedFile) {
              return finishSaved(folderRecord, savedFile, backupFileId, newCiphertext);
            });
          });
        });
      });
    });
    });
  };

  this.restoreBackup = function() {
    var name = state.fileName || FILE_NAME;
    var backupName = backupNameFor(name);
    return withBusy("Restoring the vault from its backup...", function () {
      return resolveFolder().then(function (folder) {
      var backupPromise = state.backupFileId
        ? getFile(state.backupFileId).then(function (meta) {
            if (meta && !meta.trashed) return meta;
            return gdrive.findFileInFolder(folder.id, backupName);
          })
        : gdrive.findFileInFolder(folder.id, backupName);
      return backupPromise.then(function (backupRecord) {
        if (!backupRecord) {
          throw new Error("There is no backup named '" + backupName + "' yet. A backup appears after the vault is saved again.");
        }
        return gdrive.downloadFile(backupRecord.id).then(function (backupContent) {
          if (!backupContent) throw new Error("The backup file '" + backupName + "' is empty, so there is nothing to restore.");
          verifyContents(backupRecord, backupContent);
          return resolveFile(folder).then(function (found) {
            var target = found.record;
            var previousPromise = target && target.id ? gdrive.downloadFile(target.id) : resolved("");
            return previousPromise.then(function (previousContent) {
              var writeVault = target && target.id
                ? updateOrCreate(target.id, folder.id, target.name || name, backupContent, null)
                : createFileInFolder(folder.id, name, backupContent);
              return writeVault.then(function (restored) {
                function finish() {
                  return finishSaved(folder, restored, backupRecord.id, backupContent).then(function () {
                    return { name: restored.name || name, backupName: backupName };
                  });
                }
                if (!previousContent || previousContent === backupContent) return finish();
                return updateOrCreate(backupRecord.id, folder.id, backupName, previousContent, null).then(finish, finish);
              });
            });
          });
        });
      });
    });
    });
  };
}();
