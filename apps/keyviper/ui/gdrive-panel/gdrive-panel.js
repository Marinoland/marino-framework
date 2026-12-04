var gdrivePanel = new function() {
  abstractPanel.apply(this, ["gdrive-panel"]);
  var formReady = false;

  function showMode() {
    var signedIn = gdrive.isSignedIn();
    dom.setVisible("gdrive-connect", !signedIn);
    dom.setVisible("gdrive-signed-in", signedIn);
    dom.setText(
      "gdrive-status",
      signedIn
        ? "Connected. The encrypted vault is in the Password Manager folder."
        : "Connect Google Drive to sync the encrypted vault."
    );
  }

  this.openPanel = function() {
    this.show();
    dom.setVisible("gdrive-connect", false);
    dom.setVisible("gdrive-signed-in", false);
    dom.setText("gdrive-status", "Loading your Google Drive connection...");
    gdrivePanel.prepare(false);
  };

  function showOpenedVault(result) {
    var file = vault.blank();
    file.storage = "gdrive";
    file.name = result.name;
    file.drive = result.drive;
    file.ciphertext = result.content || "";
    vault.file = file;
    vault.pendingDrive = null;
    authPanel.show("open");
  }

  function startCreate(place) {
    vault.pendingDrive = {
      folderName: (place.folder && place.folder.name) || "Password Manager",
      fileName: "passwords.keyviper",
      folderId: place.folder ? place.folder.id : ""
    };
    authPanel.show("create");
  }

  this.syncVault = function() {
    if (!gdrive.isSignedIn()) {
      showMode();
      return;
    }
    dom.setText("gdrive-status", "Syncing the vault from Google Drive...");
    gdrive.prepareVault().then(function (place) {
      if (mainWindow.panel() !== gdrivePanel) return;
      if (!place.file) {
        showMode();
        dom.setText(
          "gdrive-status",
          place.lost
            ? "The saved vault file is no longer in Google Drive. Choose another file or create a new one."
            : "Choose an existing vault file, or create a new one."
        );
        if (place.lost) {
          api.messageBox(
            "Google Drive",
            "The vault file is no longer in Google Drive. Choose another vault file, or create a new encrypted passwords.keyviper in the Password Manager folder."
          );
        }
        return;
      }
      showOpenedVault(place.file);
    }, function (error) {
      if (mainWindow.panel() !== gdrivePanel) return;
      showMode();
      api.messageBox("Google Drive", String(error));
    });
  };

  var parent_show = this.show;
  this.show = function() {
    parent_show.call(this, arguments);
    this.prepare(false);
  };

  this.prepare = function(resume) {
    formReady = false;
    dom.setVisible("gdrive-connect", false);
    dom.setVisible("gdrive-signed-in", false);
    dom.setText("gdrive-status", "Loading your Google Drive connection...");
    gdrive.loadConfig().then(function () {
      if (mainWindow.panel() !== gdrivePanel) return false;
      return gdrive.completeBrowserSignIn();
    }).then(function (fromBrowser) {
      if (mainWindow.panel() !== gdrivePanel) return;
      formReady = true;
      showMode();
      if (fromBrowser && fromBrowser.content) {
        showOpenedVault(fromBrowser);
        return;
      }
      if (fromBrowser || (resume && gdrive.isSignedIn())) gdrivePanel.syncVault();
    }, function (error) {
      api.messageBox("Google Drive", String(error));
      if (mainWindow.panel() !== gdrivePanel) return;
      formReady = true;
      showMode();
    });
  };

  this.connect = function() {
    if (!formReady) {
      api.messageBox("Google Drive", "Google Drive is still loading. Wait a moment and try again.");
      return;
    }
    dom.setText("gdrive-status", "Waiting for Google sign-in...");
    gdrive.connect().then(function (done) {
      if (done === false) return;
      if (mainWindow.panel() !== gdrivePanel) return;
      gdrivePanel.syncVault();
    }, function (error) {
      if (mainWindow.panel() !== gdrivePanel) return;
      showMode();
      api.messageBox("Google Drive", String(error));
    });
  };

  this.chooseExisting = function() {
    if (!formReady) {
      api.messageBox("Google Drive", "Google Drive is still loading. Wait a moment and try again.");
      return;
    }
    if (!gdrive.isSignedIn()) {
      api.messageBox("Google Drive", "Connect Google Drive first.");
      return;
    }
    dom.setText("gdrive-status", "Choose a vault file in Google Drive...");
    gdrive.pickVault().then(function (opened) {
      if (!opened || mainWindow.panel() !== gdrivePanel) return;
      showOpenedVault(opened);
    }, function (error) {
      if (mainWindow.panel() !== gdrivePanel) return;
      showMode();
      api.messageBox("Google Drive", String(error));
    });
  };

  this.createNewVault = function() {
    if (!formReady) {
      api.messageBox("Google Drive", "Google Drive is still loading. Wait a moment and try again.");
      return;
    }
    if (!gdrive.isSignedIn()) {
      api.messageBox("Google Drive", "Connect Google Drive first.");
      return;
    }
    dom.setText("gdrive-status", "Preparing the Password Manager folder...");
    gdrive.ensureFolder().then(function (folder) {
      if (mainWindow.panel() !== gdrivePanel) return;
      startCreate({ folder: folder });
    }, function (error) {
      if (mainWindow.panel() !== gdrivePanel) return;
      showMode();
      api.messageBox("Google Drive", String(error));
    });
  };

  this.openVault = function() {
    if (!gdrive.isSignedIn()) {
      api.messageBox("Google Drive", "Connect Google Drive first.");
      return;
    }
    gdrivePanel.syncVault();
  };

  this.signOut = function() {
    gdrive.signOut().then(function () {
      showMode();
      dom.setText("gdrive-status", "Disconnected. The vault file is still in Google Drive.");
    });
  };

  this.restoreBackup = function() {
    function runRestore() {
      dom.setText("gdrive-status", "Restoring the vault from its backup...");
      gdrive.restoreBackup().then(function (res) {
        showMode();
        api.messageBox(
          "Google Drive",
          "Restored '" + res.name + "' from '" + res.backupName + "'. The previous vault is now the backup, so you can restore again to undo this."
        );
      }, function (error) {
        showMode();
        api.messageBox("Google Drive", String(error));
      });
    }
    if (typeof api.confirm === "function") {
      api.confirm(
        "Restore backup",
        "Replace the vault file with the backup copy? The current file is kept as the new backup, so you can undo this.",
        "Restore",
        "Cancel"
      ).then(function (confirmed) {
        if (confirmed) runRestore();
      });
    } else {
      runRestore();
    }
  };
}();


