var vault = new function() {
  this.blank = function() {
    return {
      storage: "gdrive",
      name: "",
      path: null,
      handle: null,
      drive: null,
      ciphertext: "",
      password: "",
      entries: [],
      index: -1,
      dirty: false
    };
  };

  this.pendingDrive = null;
  this.file = this.blank();

  this.passwordProblems = function(password) {
    var problems = [];
    var value = password == null ? "" : String(password);
    if (value.length < 14) {
      problems.push("Password must be at least 14 characters.");
    }
    var letter = false;
    var digit = false;
    var special = false;
    var index;
    for (index = 0; index < value.length; index += 1) {
      var code = value.charCodeAt(index);
      if ((code >= 65 && code <= 90) || (code >= 97 && code <= 122)) {
        letter = true;
      } else if (code >= 48 && code <= 57) {
        digit = true;
      } else {
        special = true;
      }
    }
    if (!letter || !digit) {
      problems.push("Password must include letters and numbers.");
    }
    if (!special) {
      problems.push("Password must include a special character.");
    }
    return problems;
  };

  this.plaintext = function(record) {
    return JSON.stringify({
      format: "keyviper",
      version: 1,
      entries: record.entries
    });
  };

  this.parse = function(plaintext) {
    var data;
    try {
      data = JSON.parse(plaintext);
    } catch (error) {
      throw new Error("This file is not a Key Viper vault.");
    }
    if (!data || data.format !== "keyviper" || data.version !== 1 ||
        !Array.isArray(data.entries)) {
      throw new Error("This file is not a Key Viper vault.");
    }
    return data.entries.map(function (entry) {
      if (!entry || typeof entry !== "object" || Array.isArray(entry)) {
        throw new Error("This file is not a Key Viper vault.");
      }
      return {
        title: entry.title == null ? "" : String(entry.title),
        username: entry.username == null ? "" : String(entry.username),
        password: entry.password == null ? "" : String(entry.password),
        notes: entry.notes == null ? "" : String(entry.notes)
      };
    });
  };

  this.saveEncrypted = function(file, encrypted, onSuccess, onError) {
    if (file.storage === "gdrive" && file.drive) {
      gdrive.saveVaultWithBackup(file.drive, file.name, encrypted, file.ciphertext).then(function (saved) {
        onSuccess({
          ok: true,
          canceled: false,
          name: saved.name,
          drive: saved.drive
        });
      }, function (error) {
        onError(error);
      });
      return;
    }
    onError("The vault is not connected to Google Drive.");
  };

  this.write = function(onSaved) {
    var file = vault.file;
    if (!file.password) {
      api.messageBox("Vault", "The vault is locked.");
      return;
    }
    api.crypto.encrypt(vault.plaintext(file), file.password).then(function (encrypted) {
      vault.saveEncrypted(file, encrypted, function (result) {
        if (!result || result.canceled || result.ok === false) {
          api.messageBox("Vault", "Save canceled. Changes are still in memory.");
          return;
        }
        file.ciphertext = encrypted;
        if (result.drive) file.drive = result.drive;
        if (result.path) file.path = result.path;
        if (result.handle) file.handle = result.handle;
        if (result.name) file.name = result.name;
        file.dirty = false;
        if (mainWindow.panel() === entriesPanel) {
          dom.setText("entries-panel-title", "Vault: " + file.name);
        }
        if (typeof onSaved === "function") {
          onSaved(file);
        }
      }, function (error) {
        api.messageBox("Vault", "Could not save the vault.\n\n" + error);
      });
    }, function (error) {
      api.messageBox("Vault", "Could not save the vault.\n\n" + error);
    });
  };
}();
