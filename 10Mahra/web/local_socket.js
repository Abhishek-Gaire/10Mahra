// local_socket.js — WebSocket-shaped shim over the wasm host.
// Loaded only by the Instant Games bundle (web/index.html).
let hostPromise = null;

// Start (or reuse) the wasm module early, while Facebook's loading screen is up.
window.prewarmHost = () => hostPromise ||
  (hostPromise = createHost().catch((e) => { hostPromise = null; throw e; }));

class LocalSocket {
  constructor() {
    this.readyState = 0;                 // 0 connecting, 1 open, 3 closed
    this.onopen = this.onmessage = this.onclose = this.onerror = null;
    this._api = null;
    this._host = null;
    this._timer = null;
    this._boot();
  }

  async _boot() {
    try {
      this._host = await window.prewarmHost();           // from game.js
      const api = {
        start: this._host.cwrap('host_start', null, ['number', 'number']),
        send:  this._host.cwrap('host_send',  null, ['string']),
        pump:  this._host.cwrap('host_pump',  null, []),
        next:  this._host.cwrap('host_next',  'string', []),
        stop:  this._host.cwrap('host_stop',  null, []),
      };
      this._api = api;
      try {
        await window.fbRestoreFiles(this._host.FS);      // saved settings/stats/game
      } catch (e) {
        console.warn('restore failed; starting empty', e);
      }
      // ?fast=1 removes AI pacing so automated browser tests run quickly.
      const fast = /[?&]fast=1\b/.test(location.search);
      api.start(fast ? 0 : 250, fast ? 0 : 2000);
      this.readyState = 1;
      this.onopen && this.onopen({});
      this._drain();
      this._timer = setInterval(() => {
        api.pump(); this._drain(); this._maybeSave();
      }, 50);
    } catch (e) {
      console.error('host failed to start', e);
      this.onerror && this.onerror(e);
    }
  }

  _drain() {
    for (let m = this._api.next(); m; m = this._api.next())
      this.onmessage && this.onmessage({ data: m });
  }

  _maybeSave() { window.fbScheduleSave && window.fbScheduleSave(this._host.FS); }

  send(text) {
    if (this.readyState !== 1) return;
    this._api.send(text);
    this._drain();
  }

  close() {
    clearInterval(this._timer);
    this._api && this._api.stop();
    this.readyState = 3;
    this.onclose && this.onclose({});
  }
}

window.makeSocket = () => new LocalSocket();
