var changePanel = new function() {
  abstractPanel.apply(this, ["change-panel"]);

  this.beginChangePassword = function() {
    var file = vault.file;
    if (!file.password) {
      api.messageBox("Vault", "Open a vault before changing its password.");
      return;
    }
    if (file.index >= 0) {
      entriesPanel.commit();
    }
    changePanel.show();
    dom.setValue("change-new-password", "");
    dom.setValue("change-confirm-password", "");
    dom.setText(
      "change-password-help",
      "Choose a new password for " + (file.name || "this file") +
        ". Use at least 14 characters, with letters, numbers, and a special character."
    );
  };

  this.interruptBack = function() {
    var dirty = vault.file.dirty;
    if (dirty) {
      vault.write();
    }
    return true;
  };

  this.applyChangePassword = function() {
    var file = vault.file;
    if (!file.password) {
      api.messageBox("Vault", "Open a vault before changing its password.");
      return;
    }
    var next = dom.getValue("change-new-password") || "";
    var confirm = dom.getValue("change-confirm-password") || "";
    if (next !== confirm) {
      api.messageBox(
        "Password",
        "The new password and the confirmation do not match."
      );
      return;
    }
    var problems = vault.passwordProblems(next);
    if (problems.length) {
      api.messageBox(
        "Password",
        "This password cannot be used.\n\n" + problems.join("\n")
      );
      return;
    }
    if (next === file.password) {
      api.messageBox("Password", "That is already the password for this file.");
      return;
    }
    api.crypto.encrypt(vault.plaintext(file), next).then(function (encrypted) {
      vault.saveEncrypted(file, encrypted, function (result) {
        if (!result || result.canceled || result.ok === false) {
          return;
        }
        file.password = next;
        file.ciphertext = encrypted;
        if (result.drive) file.drive = result.drive;
        if (result.path) file.path = result.path;
        if (result.handle) file.handle = result.handle;
        if (result.name) file.name = result.name;
        file.dirty = false;
        entriesPanel.show();
      }, function (error) {
        api.messageBox(
          "Password",
          "Could not change the password.\n\n" + error
        );
      });
    }, function (error) {
      api.messageBox(
        "Password",
        "Could not change the password.\n\n" + error
      );
    });
  };
}();
