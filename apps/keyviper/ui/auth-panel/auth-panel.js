var authPanel = new function() {
  abstractPanel.apply(this, ["auth-panel"]);
  var mode = "open";

  this.prepare = function(nextMode) {
    mode = nextMode;
    dom.setValue("master-password", "");
    var selectedName = "passwords.keyviper";
    if (mode === "create" && vault.pendingDrive && vault.pendingDrive.fileName) {
      selectedName = vault.pendingDrive.fileName;
    } else if (vault.file && vault.file.name) {
      selectedName = vault.file.name;
    }
    dom.setText("password-file", selectedName);
    dom.setText(
      "password-hint",
      mode === "create"
        ? "Create a password for the new vault. Use at least 14 characters, with letters, numbers, and a special character."
        : "Enter the vault password."
    );
  };

  var parent_show = this.show;
  this.show = function(mode) {
    parent_show.call(this);
    this.prepare(mode)
  };

  this.interruptBack = function() {
    dom.setValue("master-password", "");
    vault.pendingDrive = null;
    return true;
  };

  this.continueVault = function() {
    var password = dom.getValue("master-password") || "";
    if (mode === "create") {
      var problems = vault.passwordProblems(password);
      if (problems.length) {
        api.messageBox(
          "Password",
          "This password cannot be used.\n\n" + problems.join("\n")
        );
        return;
      }
      authPanel.create(password);
      return;
    }
    if (!password) {
      api.messageBox("Password", "Enter the vault password.");
      return;
    }
    authPanel.open(password);
  };

  this.open = function(password) {
    var file = vault.file;
    if (!file.ciphertext) {
      api.messageBox("Vault", "Choose a vault in Google Drive first.");
      return;
    }
    api.crypto.decrypt(file.ciphertext, password).then(function (plain) {
      var entries;
      try {
        entries = vault.parse(plain);
      } catch (error) {
        api.messageBox(
          "Vault",
          error && error.message ? error.message : String(error)
        );
        return;
      }
      file.password = password;
      file.entries = entries;
      file.index = entries.length ? 0 : -1;
      file.dirty = false;
      entriesPanel.show();
    }).catch(function () {
      api.messageBox(
        "Password",
        "Could not open the vault. The password is incorrect or the file is damaged."
      );
    });
  };

  this.create = function(password) {
    var pendingDrive = vault.pendingDrive;
    if (!pendingDrive) {
      api.messageBox("Vault", "Choose a Google Drive folder and file name first.");
      return;
    }
    var created = vault.blank();
    created.password = password;
    api.crypto.encrypt(vault.plaintext(created), password).then(function (encrypted) {
      gdrive.createVault(pendingDrive.folderName, pendingDrive.fileName, encrypted).then(function (saved) {
        created.storage = "gdrive";
        created.name = saved.name;
        created.drive = saved.drive;
        created.ciphertext = encrypted;
        vault.file = created;
        vault.pendingDrive = null;
        gdrive.rememberVault(pendingDrive.folderName, saved.name || pendingDrive.fileName, saved.drive);
        entriesPanel.show();
      }, function (error) {
        api.messageBox("Vault", "Could not create the vault on Google Drive.\n\n" + error);
      });
    }, function (error) {
      api.messageBox("Vault", "Could not create the vault.\n\n" + error);
    });
  };
}();
