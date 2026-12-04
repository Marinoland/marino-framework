
var entriesPanel = new function() {
  abstractPanel.apply(this, ["entries-panel"]);

  function entryFromForm() {
    return {
      title: dom.getValue("entry-title") || "",
      username: dom.getValue("entry-username") || "",
      password: dom.getValue("entry-password") || "",
      notes: dom.getValue("entry-notes") || ""
    };
  }

  var parent_show = this.show;
  this.show = function() {
    parent_show.call(this);
    dom.setText("entries-panel-title", "Vault: " + vault.file.name);
    entriesPanel.refresh();
  };

  this.interruptBack = function() {
    if (typeof api.confirm !== "function") {
      this.lockVault();
      return true;
    }
    var _result = false;
    var message = vault.file.dirty
      ? "Are you sure you want to lock the vault? Unsaved changes will be discarded."
      : "Are you sure you want to lock the vault?";
    api.confirm("Lock Vault", message, "Lock", "Cancel").then(function (confirmed) {
      if (confirmed && mainWindow.panel() === entriesPanel) {
        entriesPanel.lockVault();
        _result = true;
      }
    });
    return _result;
  }

  this.refresh = function() {
    var file = vault.file;
    var selectors = ["entry-list-compact", "entry-list-wide"];
    var titles = file.entries.map(function (entry) {
      return entry.title || "Untitled";
    });
    if (file.index >= titles.length) {
      file.index = titles.length - 1;
    }
    if (file.index < -1) {
      file.index = -1;
    }
    var options = ["Add New"].concat(titles);
    selectors.forEach(function (controlId) {
      dom.setOptions(controlId, options, file.index + 1);
    });
    if (file.index < 0) {
      entriesPanel.clear();
    } else {
      entriesPanel.showSelected();
    }
    entriesPanel.updateActions();
  };

  this.showSelected = function() {
    var entry = vault.file.entries[vault.file.index];
    if (!entry) {
      entriesPanel.clear();
      return;
    }
    dom.setValue("entry-title", entry.title);
    dom.setValue("entry-username", entry.username);
    dom.setValue("entry-password", entry.password);
    dom.setValue("entry-notes", entry.notes);
  };

  this.clear = function() {
    dom.setValue("entry-title", "");
    dom.setValue("entry-username", "");
    dom.setValue("entry-password", "");
    dom.setValue("entry-notes", "");
  };

  this.commit = function() {
    var file = vault.file;
    var entry = file.entries[file.index];
    if (!entry) {
      return false;
    }
    var next = entryFromForm();
    if (entry.title === next.title &&
        entry.username === next.username &&
        entry.password === next.password &&
        entry.notes === next.notes) {
      return false;
    }
    file.entries[file.index] = next;
    file.dirty = true;
    return true;
  };

  this.updateActions = function() {
    dom.setVisible("delete-entry", vault.file.index >= 0);
  };

  this.onEntrySelected = function(controlId) {
    var file = vault.file;
    var next = Math.max(-1, dom.getSelectedIndex(controlId) - 1);
    if (next === file.index) {
      return;
    }
    var changed = entriesPanel.commit();
    file.index = next;
    entriesPanel.refresh();
    if (changed) {
      vault.write();
    }
  };

  this.onEntrySelectedCompact = function() {
    entriesPanel.onEntrySelected("entry-list-compact");
  };

  this.onEntrySelectedWide = function() {
    entriesPanel.onEntrySelected("entry-list-wide");
  };

  this.saveEntry = function() {
    var file = vault.file;
    var changed;
    if (file.index < 0) {
      file.entries.push(entryFromForm());
      file.index = file.entries.length - 1;
      file.dirty = true;
      changed = true;
    } else if (file.index >= file.entries.length) {
      api.messageBox("Entry", "Select an entry before saving.");
      return;
    } else {
      changed = entriesPanel.commit();
    }
    entriesPanel.refresh();
    if (changed || file.dirty) {
      vault.write(function () {
        api.messageBox("Entry", "Password entry saved.");
      });
    } else {
      api.messageBox("Entry", "No changes to save.");
    }
  };

  this.deleteEntry = function() {
    var file = vault.file;
    if (file.index < 0 || file.index >= file.entries.length) {
      api.messageBox("Entry", "There is no entry to delete.");
      return;
    }
    var index = file.index;
    var entry = file.entries[index];
    var label = entry && entry.title ? String(entry.title) : "Untitled";
    function remove() {
      if (file.index !== index || index < 0 || index >= file.entries.length) return;
      file.entries.splice(index, 1);
      if (file.index >= file.entries.length) {
        file.index = file.entries.length - 1;
      }
      file.dirty = true;
      entriesPanel.refresh();
      vault.write();
    }
    if (typeof api.confirm !== "function") {
      remove();
      return;
    }
    api.confirm("Delete", "Delete the record '" + label + "'?", "Delete", "Cancel").then(function (confirmed) {
      if (confirmed) remove();
    });
  };

  this.lockVault = function() {
    var file = vault.file;
    var discarded = file.dirty;
    file.password = "";
    file.entries = [];
    file.index = -1;
    file.dirty = false;
    authPanel.show("open");
    if (discarded) {
      api.messageBox("Vault", "Vault locked. Unsaved changes were discarded.");
    }
  };
}();