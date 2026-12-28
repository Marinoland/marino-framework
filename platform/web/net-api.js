const NET_LIMIT = 64 * 1024;

export class NetApi {
  constructor(socket) {
    this.socket = socket || null;
    this.url = "";
    this.messageHandler = null;
    this.closeHandler = null;
  }

  host(port) {
    this.url = `ws://127.0.0.1:${port}`;
  }

  join(url) {
    this.url = url;
    if (this.socket && typeof this.socket.join === "function") this.socket.join(url);
  }

  send(text) {
    if (typeof text !== "string") throw new Error("Net message must be a string.");
    if (new TextEncoder().encode(text).length > NET_LIMIT) {
      throw new Error("Net message exceeds 64 KB.");
    }
    if (this.socket && typeof this.socket.send === "function") this.socket.send(text);
  }

  onMessage(handler) {
    this.messageHandler = handler;
  }

  onClose(handler) {
    this.closeHandler = handler;
  }
}
