/* Picker methods live on api.file. file-picker.js replaces these when that unit is built. */

function missing() {
  return Promise.reject(new Error("File pickers are not in this build."));
}

export const filePicker = {
  open: missing,
  save: missing,
  saveAs: missing,
};
