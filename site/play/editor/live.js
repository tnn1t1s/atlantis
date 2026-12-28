/* Runs the Atlantis engine as a stream. The same class serves the audio thread and, where that is blocked, the page. */
class AtlantisHost {
  constructor(module, sr, note, amen) {
    const x = new WebAssembly.Instance(module, { env: { emscripten_notify_memory_growth() {} }, wasi_snapshot_preview1: { proc_exit() {} } }).exports;
    this.x = x; x._initialize(); x.init(sr);
    this.Q = 60 / 164.84 * sr; this.len = Math.round(16 * this.Q);
    this.note(note); this.load(1, amen, 12 * Math.log2(76853 / (4 * this.Q)));
    const L = [[65, 0, 2], [55, 2, 3], [60, 5, 3]]; this.ev = [];
    for (const o of [0, 8]) for (const [k, b, l] of L) for (const e of [0, 1]) { const t = Math.round((b + o) * this.Q); this.ev.push([t, 1, e, k], [t + Math.round((l * this.Q) - .004 * sr), 0, e, k]); }
    for (let b = 0; b < 4; b++) this.ev.push([Math.round(b * 4 * this.Q), 1, 2, 36]);
    this.ev.sort((a, b) => a[0] - b[0] || a[1] - b[1]); this.pos = -1; this.held = new Set();
  }
  load(w, a, up) { const p = this.x.buf(a.length); new Float32Array(this.x.memory.buffer, p, a.length).set(a); this.x.sample(w, p, a.length, up || 0); }
  note(a) { this.load(0, a); }
  set(m) { m.p.forEach((v, i) => this.x.setp(i, v)); this.x.deep(m.deep ? 1 : 0); this.x.commit(); this.last = m.p; }
  handle(m) {
    const x = this.x;
    if (m.note) this.note(m.note);
    if (m.p) { const moved = this.last && (m.p[16] !== this.last[16] || m.p[17] !== this.last[17]) && (this.held.size || this.pos >= 0); if (moved && !m.quiet) this.pend = m; else { this.pend = null; this.set(m); } }
    if (m.quiet) { x.quiet(); this.pos = -1; this.held.clear(); }
    if (m.on != null) { x.on(0, m.on, 0); this.held.add(m.on); }
    if (m.off != null) { x.off(0, m.off, 0); this.held.delete(m.off); }
    if (m.again) for (const k of this.held) { x.off(0, k, 0); x.on(0, k, 0); }
    if (m.line) this.pos = 0;
  }
  ramp(outs, n, a, b) { for (let i = 0; i < 2; i++) if (outs[i]) for (let j = 0; j < n; j++) outs[i][j] *= a + (b - a) * j / n; }
  render(outs, n) {
    const x = this.x;
    if (this.pos >= 0) { for (const [t, on, e, k] of this.ev) { let at = t - this.pos; if (at < 0) at += this.len; if (at < n) on ? x.on(e, k, at) : x.off(e, k, at); } this.pos = (this.pos + n) % this.len; }
    x.render(n);
    for (let i = 0; i < 3; i++) if (outs[i]) outs[i].set(new Float32Array(x.memory.buffer, x.outp(i), n));
    /* A moved loop can leave the playhead outside it, so dip for a few milliseconds around the change. */
    if (this.rise) { this.ramp(outs, n, 0, 1); this.rise = false; } else if (this.pend) { this.ramp(outs, n, 1, 0); this.set(this.pend); this.pend = null; this.rise = true; }
  }
}
if (typeof AudioWorkletProcessor !== 'undefined') registerProcessor('atlantis', class extends AudioWorkletProcessor {
  constructor(o) { super(); const d = o.processorOptions; this.h = new AtlantisHost(d.module, sampleRate, d.note, d.amen); this.port.onmessage = e => { this.h.handle(e.data); if (e.data.mark) this.port.postMessage({ mark: e.data.mark, t: currentTime }); }; }
  process(_, o) { this.h.render([o[0][0], o[1][0], o[2][0]], o[0][0].length); return true; }
});
if (typeof window !== 'undefined') window.AtlantisHost = AtlantisHost;
if (typeof module !== 'undefined') module.exports = AtlantisHost;
