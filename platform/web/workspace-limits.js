/* Workspace text stays at 8 MB. Binary reads and writes go to 64 MB. */

export const TEXT_MAX_BYTES = 8 * 1024 * 1024;
export const BINARY_MAX_BYTES = 64 * 1024 * 1024;

export function assertWorkspaceSize(size, binary) {
  const cap = binary ? BINARY_MAX_BYTES : TEXT_MAX_BYTES;
  if (size > cap) {
    const error = new Error(binary ? "File is larger than 64 MB." : "File is larger than 8 MB.");
    error.expose = true;
    throw error;
  }
}
