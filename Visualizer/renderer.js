const SVG_NS = "http://www.w3.org/2000/svg";

let traceData = null;
let activeProgram = null;
let activeKgIdx = 0;
let activeBackTab = "sample";
let isFlipped = false;
let rerenderTimer = null;
let currentIdx = 0;
let playing = false;
let playTimer = null;
let wheelAngle = 0;

// WebAudio playback & FFT analyzer state
let audioCtx = null;
let analyser = null;
let activeSourceNode = null;
let activeTrackKey = "best";
let playStartCtxTime = 0;
let playStartOffsetSec = 0;
let isAudioPlaying = false;
let rafId = null;

const decodedAudio = { source: null, best: null, target: null };
const avgSpectrumDb = { source: null, best: null, target: null };
const TRACK_COLORS = {
  source: "#38bdf8",
  best: "#36d3b2",
  target: "#f5b942",
};

// SVG dynamic handles populated after mounting docs/s950-front-panel.svg
const panel = {
  lcdLine1: null,
  lcdLine2: null,
  lcdBg: null,
  midiLed: null,
  modeLeds: [],
  chartHighlight: null,
  wheelDot: null,
  knobRec: null,
  knobMon: null,
  knobOut: null,
};

function clamp(v, lo, hi) {
  return Math.max(lo, Math.min(hi, v));
}

function normToDeg(t) {
  return -135 + clamp(t, 0, 1) * 270;
}

function pad40(str) {
  return str.slice(0, 40).padEnd(40, " ");
}

// ---------------------------------------------------------------------------
// Pure JS Radix-2 FFT for static averaged A/B/C spectrum overlay
// ---------------------------------------------------------------------------
function fftRadix2(re, im) {
  const n = re.length;
  for (let i = 1, j = 0; i < n; i++) {
    let bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) {
      let tr = re[i]; re[i] = re[j]; re[j] = tr;
      let ti = im[i]; im[i] = im[j]; im[j] = ti;
    }
  }
  for (let len = 2; len <= n; len <<= 1) {
    const ang = (-2 * Math.PI) / len;
    const wLenRe = Math.cos(ang);
    const wLenIm = Math.sin(ang);
    const half = len >> 1;
    for (let i = 0; i < n; i += len) {
      let wRe = 1, wIm = 0;
      for (let j = 0; j < half; j++) {
        const u = i + j;
        const v = u + half;
        const tRe = re[v] * wRe - im[v] * wIm;
        const tIm = re[v] * wIm + im[v] * wRe;
        re[v] = re[u] - tRe;
        im[v] = im[u] - tIm;
        re[u] += tRe;
        im[u] += tIm;
        const nextRe = wRe * wLenRe - wIm * wLenIm;
        wIm = wRe * wLenIm + wIm * wLenRe;
        wRe = nextRe;
      }
    }
  }
}

function computeAverageSpectrumDb(audioBuffer, fftSize = 2048) {
  const data = audioBuffer.getChannelData(0);
  const hop = fftSize / 2;
  const half = fftSize / 2;
  const win = new Float32Array(fftSize);
  for (let i = 0; i < fftSize; i++) {
    win[i] = 0.5 * (1 - Math.cos((2 * Math.PI * i) / (fftSize - 1)));
  }

  const acc = new Float64Array(half);
  const re = new Float64Array(fftSize);
  const im = new Float64Array(fftSize);
  let frames = 0;

  for (let pos = 0; pos + fftSize <= data.length; pos += hop) {
    for (let i = 0; i < fftSize; i++) {
      re[i] = data[pos + i] * win[i];
      im[i] = 0;
    }
    fftRadix2(re, im);
    for (let b = 0; b < half; b++) {
      const mag = Math.sqrt(re[b] * re[b] + im[b] * im[b]) / (fftSize * 0.25);
      acc[b] += mag * mag;
    }
    frames++;
  }

  const db = new Float32Array(half);
  const invFrames = frames > 0 ? 1 / frames : 1;
  for (let b = 0; b < half; b++) {
    const rms = Math.sqrt(acc[b] * invFrames);
    db[b] = clamp(20 * Math.log10(rms + 1e-6), -96, 0);
  }
  return db;
}

// ---------------------------------------------------------------------------
// S950 Front-Panel SVG Mounting & State Updates
// ---------------------------------------------------------------------------
function mountSvg(svgMarkup) {
  const mount = document.getElementById("svg-mount");
  mount.innerHTML = svgMarkup;
  const svg = mount.querySelector("svg");

  const lcdGroup = svg.querySelector("#lcd");
  const lcdRects = lcdGroup.querySelectorAll("rect");
  panel.lcdBg = lcdRects[1];
  panel.lcdBg.setAttribute("fill", "#10352d");
  panel.midiLed = lcdRects[3];

  const makeLcdText = (y) => {
    const t = document.createElementNS(SVG_NS, "text");
    t.setAttribute("x", "466");
    t.setAttribute("y", String(y));
    t.setAttribute("fill", "#74ffd8");
    t.setAttribute("font-family", "SF Mono, Menlo, Consolas, monospace");
    t.setAttribute("font-size", "11.5");
    t.setAttribute("font-weight", "600");
    t.setAttribute("letter-spacing", "0.35");
    lcdGroup.appendChild(t);
    return t;
  };
  panel.lcdLine1 = makeLcdText(123);
  panel.lcdLine2 = makeLcdText(137);

  const modeGroups = svg.querySelectorAll("#mode-buttons > g");
  panel.modeLeds = [];
  for (let i = 0; i < 7 && i < modeGroups.length; i++) {
    panel.modeLeds.push(modeGroups[i].querySelectorAll("rect")[0]);
  }

  // Make front-panel EDIT SAMPLE (idx 2) and EDIT PROGRAM (idx 3) clickable to flip to Back LCD!
  if (modeGroups[2]) {
    modeGroups[2].classList.add("svg-clickable");
    modeGroups[2].addEventListener("click", () => flipToBack("sample"));
  }
  if (modeGroups[3]) {
    modeGroups[3].classList.add("svg-clickable");
    modeGroups[3].addEventListener("click", () => flipToBack("program"));
  }
  if (modeGroups[1]) {
    modeGroups[1].classList.add("svg-clickable");
    modeGroups[1].addEventListener("click", () => flipToBack("hardware"));
  }

  const chartGroup = svg.querySelector("#quick-ref-chart");
  const hl = document.createElementNS(SVG_NS, "rect");
  hl.setAttribute("x", "436");
  hl.setAttribute("y", "269");
  hl.setAttribute("width", "102");
  hl.setAttribute("height", "12.5");
  hl.setAttribute("fill", "rgba(41, 160, 137, 0.28)");
  hl.setAttribute("rx", "2");
  hl.setAttribute("visibility", "hidden");
  chartGroup.insertBefore(hl, chartGroup.querySelector("g"));
  panel.chartHighlight = hl;

  const wheelGroup = svg.querySelector("#control-wheel");
  const dotGroup = document.createElementNS(SVG_NS, "g");
  dotGroup.setAttribute("transform", "rotate(0 1138 144)");
  const dot = document.createElementNS(SVG_NS, "circle");
  dot.setAttribute("cx", "1138");
  dot.setAttribute("cy", "114");
  dot.setAttribute("r", "6");
  dot.setAttribute("fill", "#29a089");
  dot.setAttribute("stroke", "#111111");
  dot.setAttribute("stroke-width", "1.6");
  dotGroup.appendChild(dot);
  wheelGroup.appendChild(dotGroup);
  panel.wheelDot = dotGroup;

  panel.knobRec = svg.querySelector("#audio-rec-level line");
  panel.knobMon = svg.querySelector("#audio-monitor line");
  panel.knobOut = svg.querySelector("#audio-output line");
}

function mapParamToS950State(step, initLoss) {
  const p = step.params || {};
  const sc = step.score || {};
  const changed = step.changed_param || "init";
  const red = initLoss > 0 ? 100 * (1 - sc.total_loss / initLoss) : 0;

  let modeIdx = 0;
  let line1 = `PLAY 01  LOSS:${sc.total_loss.toFixed(3)} (-${red.toFixed(1)}%)`;
  let line2 = `EVAL:${String(step.eval).padEnd(4)} FILT:${Math.round(p.zone_filter ?? 99)} TRN:${(p.zone_transpose ?? 0).toFixed(1)}`;
  let chartBox = null;

  if (changed === "sample_rate" || changed === "input_gain_db") {
    modeIdx = 1;
    line1 = `REC  01  SR:${Math.round(p.sample_rate ?? 44100)}Hz  12-BIT ADC`;
    line2 = `IN GAIN:${(p.input_gain_db ?? 0) >= 0 ? "+" : ""}${(p.input_gain_db ?? 0).toFixed(1)}dB  LOSS:${sc.total_loss.toFixed(3)}`;
  } else if (changed === "timestretch" || changed === "stretch_ratio") {
    modeIdx = 2;
    line1 = `ED SAMP 14  TIME STRETCH  CYCLIC`;
    line2 = `LOSS:${sc.total_loss.toFixed(3)} (-${red.toFixed(1)}%)  EVAL:${step.eval}`;
    chartBox = { x: 436, y: 336 };
  } else if (changed === "zone_filter" || changed === "filter_saturation") {
    modeIdx = 3;
    line1 = `ED PROG 09  FILT:${String(Math.round(p.zone_filter ?? 99)).padStart(2, "0")}  MF6 SAT:${Math.round((p.filter_saturation ?? 0) * 100)}%`;
    line2 = `ZOH 2X  LOSS:${sc.total_loss.toFixed(3)} (-${red.toFixed(1)}%)`;
    chartBox = { x: 542, y: 336 };
  } else if (changed === "zone_transpose") {
    modeIdx = 3;
    line1 = `ED PROG 05  TRANSPOSE:${(p.zone_transpose ?? 0) >= 0 ? "+" : ""}${(p.zone_transpose ?? 0).toFixed(2)} ST`;
    line2 = `ZOH DAC  LOSS:${sc.total_loss.toFixed(3)} (-${red.toFixed(1)}%)`;
    chartBox = { x: 542, y: 309 };
  } else if (changed === "gain" || changed === "output_drive") {
    modeIdx = 0;
    line1 = `PLAY 01  GAIN:${(p.gain ?? 0.7).toFixed(2)}  DRV:${Math.round((p.output_drive ?? 0) * 100)}%`;
    line2 = `LOSS:${sc.total_loss.toFixed(3)} (-${red.toFixed(1)}%)  EVAL:${step.eval}`;
  }

  return { modeIdx, line1: pad40(line1), line2: pad40(line2), chartBox };
}

function renderLossChart(trace, activeIdx) {
  const svg = document.getElementById("loss-chart");
  if (!trace || trace.length === 0) return;

  const w = 520, h = 120, padL = 12, padR = 12, padT = 12, padB = 14;
  const maxLoss = Math.max(...trace.map((t) => t.score.total_loss), 0.1);
  const maxEval = Math.max(trace[trace.length - 1].eval, 1);

  const pts = trace.map((t) => [
    padL + (t.eval / maxEval) * (w - padL - padR),
    padT + (1 - t.score.total_loss / maxLoss) * (h - padT - padB),
  ]);

  const pathD = pts.map((p, i) => `${i === 0 ? "M" : "L"}${p[0].toFixed(1)},${p[1].toFixed(1)}`).join(" ");
  const areaD = `${pathD} L${pts[pts.length - 1][0].toFixed(1)},${h - padB} L${pts[0][0].toFixed(1)},${h - padB} Z`;
  const [ax, ay] = pts[activeIdx] || pts[0];

  svg.innerHTML = `
    <line x1="${padL}" y1="${h - padB}" x2="${w - padR}" y2="${h - padB}" stroke="#2b313d" stroke-width="1"/>
    <path d="${areaD}" fill="rgba(41, 160, 137, 0.18)"/>
    <path d="${pathD}" fill="none" stroke="#36d3b2" stroke-width="2" stroke-linejoin="round"/>
    <line x1="${ax.toFixed(1)}" y1="${padT}" x2="${ax.toFixed(1)}" y2="${h - padB}" stroke="#f5b942" stroke-width="1.2" stroke-dasharray="3,3"/>
    <circle cx="${ax.toFixed(1)}" cy="${ay.toFixed(1)}" r="4.5" fill="#f5b942" stroke="#111317" stroke-width="1.5"/>
  `;
}

function renderBands(score) {
  const el = document.getElementById("band-list");
  const rows = [
    { label: "STFT Spectral Conv", val: score.stft_sc, max: 2.0, color: "#36d3b2" },
    { label: "Low Band (<250 Hz)", val: score.low_band, max: 2.0, color: "#38bdf8" },
    { label: "Mid Band (250-4k Hz)", val: score.mid_band, max: 2.0, color: "#9b72f2" },
    { label: "High Band (>4k Hz)", val: score.high_band, max: 2.5, color: "#f5b942" },
    { label: "Onset / Transient L1", val: score.onset_l1, max: 0.05, color: "#f26b6b" },
  ];

  el.innerHTML = rows
    .map((r) => {
      const pct = clamp((r.val / r.max) * 100, 1, 100).toFixed(1);
      return `
        <div class="band-row">
          <div class="band-meta"><span>${r.label}</span><span>${r.val.toFixed(4)}</span></div>
          <div class="band-track"><div class="band-fill" style="width:${pct}%;background:${r.color};"></div></div>
        </div>
      `;
    })
    .join("");
}

function renderParams(step) {
  const grid = document.getElementById("param-grid");
  const p = step.params || {};
  const changed = step.changed_param;
  const fmt = {
    sample_rate: (v) => `${Math.round(v)} Hz`,
    input_gain_db: (v) => `${v >= 0 ? "+" : ""}${v.toFixed(1)} dB`,
    zone_filter: (v) => `${Math.round(v)} / 99`,
    filter_saturation: (v) => `${Math.round(v * 100)}%`,
    zone_transpose: (v) => `${v >= 0 ? "+" : ""}${v.toFixed(2)} st`,
    gain: (v) => `${v.toFixed(2)}`,
    output_drive: (v) => `${Math.round(v * 100)}%`,
  };

  grid.innerHTML = Object.entries(p)
    .map(([k, v]) => {
      const active = k === changed ? " active" : "";
      const txt = fmt[k] ? fmt[k](v) : Number(v).toFixed(3);
      return `<div class="param-chip${active}"><div class="k">${k.replace(/_/g, " ")}</div><div class="v">${txt}</div></div>`;
    })
    .join("");
}

function updateView(idx) {
  if (!traceData || !traceData.trace || traceData.trace.length === 0) return;
  currentIdx = clamp(idx, 0, traceData.trace.length - 1);

  const step = traceData.trace[currentIdx];
  const initLoss = traceData.trace[0].score.total_loss;
  const st = mapParamToS950State(step, initLoss);

  panel.lcdLine1.textContent = st.line1;
  panel.lcdLine2.textContent = st.line2;
  panel.modeLeds.forEach((led, i) => {
    led.setAttribute("fill", i === st.modeIdx ? "#ff4a4a" : "#ffffff");
  });

  panel.midiLed.setAttribute("fill", "#36d3b2");
  setTimeout(() => panel.midiLed && panel.midiLed.setAttribute("fill", "#ffffff"), 110);

  if (st.chartBox) {
    panel.chartHighlight.setAttribute("x", String(st.chartBox.x));
    panel.chartHighlight.setAttribute("y", String(st.chartBox.y));
    panel.chartHighlight.setAttribute("visibility", "visible");
  } else {
    panel.chartHighlight.setAttribute("visibility", "hidden");
  }

  wheelAngle += (step.delta_sign || 1) * 28;
  panel.wheelDot.setAttribute("transform", `rotate(${wheelAngle} 1138 144)`);

  const p = step.params || {};
  panel.knobRec.setAttribute("transform", `rotate(${normToDeg(((p.input_gain_db ?? 0) + 6) / 30).toFixed(1)})`);
  panel.knobMon.setAttribute("transform", `rotate(${normToDeg(p.filter_saturation ?? 0).toFixed(1)})`);
  panel.knobOut.setAttribute("transform", `rotate(${normToDeg(((p.gain ?? 0.7) - 0.2) / 1.0).toFixed(1)})`);

  document.getElementById("scrubber").value = String(currentIdx);
  document.getElementById("step-label").textContent =
    `Step ${currentIdx + 1} / ${traceData.trace.length} (eval ${step.eval})`;
  document.getElementById("loss-badge").textContent = `Loss: ${step.score.total_loss.toFixed(4)}`;
  document.getElementById("phase-badge").textContent = `${step.phase} · ${step.changed_param}`;

  renderLossChart(traceData.trace, currentIdx);
  renderBands(step.score);
  renderParams(step);
}

// ---------------------------------------------------------------------------
// Waveform & Real-Time + Overlay FFT Canvas Renderers
// ---------------------------------------------------------------------------
function drawWaveform() {
  const canvas = document.getElementById("waveform-canvas");
  const ctx = canvas.getContext("2d");
  const W = canvas.width;
  const H = canvas.height;
  ctx.clearRect(0, 0, W, H);
  ctx.fillStyle = "#0e1116";
  ctx.fillRect(0, 0, W, H);

  // Centerline + 8th-note grid
  ctx.strokeStyle = "#1e242e";
  ctx.lineWidth = 1;
  ctx.beginPath();
  ctx.moveTo(0, H / 2);
  ctx.lineTo(W, H / 2);
  for (let i = 1; i < 16; i++) {
    const x = (i / 16) * W;
    ctx.moveTo(x, 0);
    ctx.lineTo(x, H);
  }
  ctx.stroke();

  const buf = decodedAudio[activeTrackKey] || decodedAudio.best || decodedAudio.source;
  if (!buf) return;

  const data = buf.getChannelData(0);
  const step = Math.max(1, Math.floor(data.length / W));
  ctx.strokeStyle = TRACK_COLORS[activeTrackKey] || "#36d3b2";
  ctx.lineWidth = 1.4;
  ctx.beginPath();
  for (let x = 0; x < W; x++) {
    let mn = 1, mx = -1;
    const base = x * step;
    for (let j = 0; j < step && base + j < data.length; j++) {
      const v = data[base + j];
      if (v < mn) mn = v;
      if (v > mx) mx = v;
    }
    const y1 = (1 - mx) * 0.5 * H;
    const y2 = (1 - mn) * 0.5 * H;
    ctx.moveTo(x, y1);
    ctx.lineTo(x, y2);
  }
  ctx.stroke();

  // Live playhead
  if (isAudioPlaying && audioCtx && buf.duration > 0) {
    const elapsed = (audioCtx.currentTime - playStartCtxTime + playStartOffsetSec) % buf.duration;
    const px = (elapsed / buf.duration) * W;
    ctx.strokeStyle = "#ffffff";
    ctx.lineWidth = 2;
    ctx.beginPath();
    ctx.moveTo(px, 0);
    ctx.lineTo(px, H);
    ctx.stroke();
  }
}

function drawFft() {
  const canvas = document.getElementById("fft-canvas");
  const ctx = canvas.getContext("2d");
  const W = canvas.width;
  const H = canvas.height;
  const padL = 42, padR = 14, padT = 14, padB = 26;
  const plotW = W - padL - padR;
  const plotH = H - padT - padB;

  ctx.clearRect(0, 0, W, H);
  ctx.fillStyle = "#0e1116";
  ctx.fillRect(0, 0, W, H);

  const minHz = 40;
  const maxHz = 22050;
  const minDb = -90;
  const maxDb = 0;
  const logMin = Math.log10(minHz);
  const logSpan = Math.log10(maxHz) - logMin;

  const hzToX = (hz) => padL + ((Math.log10(clamp(hz, minHz, maxHz)) - logMin) / logSpan) * plotW;
  const dbToY = (db) => padT + (1 - (clamp(db, minDb, maxDb) - minDb) / (maxDb - minDb)) * plotH;

  // Grid lines (Hz and dB)
  ctx.strokeStyle = "#1c222b";
  ctx.fillStyle = "#778091";
  ctx.font = "11px SF Mono, Menlo, monospace";
  ctx.lineWidth = 1;

  for (const db of [0, -18, -36, -54, -72, -90]) {
    const y = dbToY(db);
    ctx.beginPath();
    ctx.moveTo(padL, y);
    ctx.lineTo(W - padR, y);
    ctx.stroke();
    ctx.fillText(`${db}dB`, 4, y + 4);
  }

  for (const hz of [50, 100, 250, 500, 1000, 2000, 4000, 8000, 16000]) {
    const x = hzToX(hz);
    ctx.beginPath();
    ctx.moveTo(x, padT);
    ctx.lineTo(x, H - padB);
    ctx.stroke();
    const lbl = hz >= 1000 ? `${hz / 1000}k` : String(hz);
    ctx.fillText(lbl, x - 10, H - 8);
  }

  // Mark S950 fixed 16.3 kHz Butterworth ceiling
  const xTop = hzToX(16311);
  ctx.save();
  ctx.strokeStyle = "rgba(242, 107, 107, 0.45)";
  ctx.setLineDash([4, 4]);
  ctx.beginPath();
  ctx.moveTo(xTop, padT);
  ctx.lineTo(xTop, H - padB);
  ctx.stroke();
  ctx.fillStyle = "#f26b6b";
  ctx.fillText("16.3k S950", xTop - 58, padT + 12);
  ctx.restore();

  const sr = (decodedAudio.best && decodedAudio.best.sampleRate) || 44100;

  // Draw static averaged A/B/C spectrum overlays
  const drawCurve = (dbArr, color, lineWidth, alpha) => {
    if (!dbArr) return;
    ctx.save();
    ctx.strokeStyle = color;
    ctx.globalAlpha = alpha;
    ctx.lineWidth = lineWidth;
    ctx.beginPath();
    const binHz = sr / (dbArr.length * 2);
    let started = false;
    for (let b = 1; b < dbArr.length; b++) {
      const hz = b * binHz;
      if (hz < minHz || hz > maxHz) continue;
      const x = hzToX(hz);
      const y = dbToY(dbArr[b]);
      if (!started) { ctx.moveTo(x, y); started = true; }
      else ctx.lineTo(x, y);
    }
    ctx.stroke();
    ctx.restore();
  };

  if (document.getElementById("chk-source").checked) drawCurve(avgSpectrumDb.source, TRACK_COLORS.source, 2.0, 0.78);
  if (document.getElementById("chk-best").checked)   drawCurve(avgSpectrumDb.best,   TRACK_COLORS.best,   2.2, 0.88);
  if (document.getElementById("chk-target").checked) drawCurve(avgSpectrumDb.target, TRACK_COLORS.target, 2.0, 0.78);

  // Draw real-time AnalyserNode FFT curve when playing
  if (isAudioPlaying && analyser) {
    const liveDb = new Float32Array(analyser.frequencyBinCount);
    analyser.getFloatFrequencyData(liveDb);
    drawCurve(liveDb, "#ffffff", 1.8, 0.92);
  }
}

function startAnimLoop() {
  if (rafId) cancelAnimationFrame(rafId);
  const tick = () => {
    drawWaveform();
    drawFft();
    if (isAudioPlaying) {
      rafId = requestAnimationFrame(tick);
    } else {
      rafId = null;
    }
  };
  rafId = requestAnimationFrame(tick);
}

// ---------------------------------------------------------------------------
// Audio Loading & Glitch-Free A/B/C Loop Playback
// ---------------------------------------------------------------------------
async function preloadAuditionAudio(audioPaths) {
  if (!audioPaths) return;
  if (!audioCtx) {
    audioCtx = new AudioContext();
    analyser = audioCtx.createAnalyser();
    analyser.fftSize = 2048;
    analyser.smoothingTimeConstant = 0.72;
    analyser.connect(audioCtx.destination);
  }
  for (const key of ["source", "best", "target"]) {
    decodedAudio[key] = null;
    avgSpectrumDb[key] = null;
    const p = audioPaths[key];
    if (!p) continue;
    const b64 = await window.s950Api.readAudioBase64(p);
    if (!b64) continue;
    const bin = Uint8Array.from(atob(b64), (c) => c.charCodeAt(0));
    const buf = await audioCtx.decodeAudioData(bin.buffer);
    decodedAudio[key] = buf;
    avgSpectrumDb[key] = computeAverageSpectrumDb(buf, 2048);
  }
  drawWaveform();
  drawFft();
}

function stopAudition() {
  if (activeSourceNode) {
    try { activeSourceNode.onended = null; activeSourceNode.stop(); } catch (_) {}
    activeSourceNode = null;
  }
  isAudioPlaying = false;
  document.querySelectorAll("button.audition").forEach((b) => b.classList.remove("active"));
  drawWaveform();
  drawFft();
}

function playAudition(key, btnId, seekOffsetSec = null) {
  const buf = decodedAudio[key];
  if (!buf || !audioCtx) return;
  if (audioCtx.state === "suspended") audioCtx.resume();

  // Preserve current timeline position when switching A/B/C mid-bar!
  let offset = 0;
  if (seekOffsetSec !== null) {
    offset = clamp(seekOffsetSec, 0, Math.max(0, buf.duration - 0.01));
  } else if (isAudioPlaying && decodedAudio[activeTrackKey]) {
    const prevDur = decodedAudio[activeTrackKey].duration || buf.duration;
    const elapsed = (audioCtx.currentTime - playStartCtxTime + playStartOffsetSec) % prevDur;
    offset = elapsed % buf.duration;
  }

  stopAudition();
  activeTrackKey = key;
  document.getElementById(btnId).classList.add("active");

  const src = audioCtx.createBufferSource();
  src.buffer = buf;
  src.loop = document.getElementById("chk-loop").checked;
  src.connect(analyser);
  src.onended = () => {
    if (!src.loop) stopAudition();
  };

  playStartCtxTime = audioCtx.currentTime;
  playStartOffsetSec = offset;
  isAudioPlaying = true;
  src.start(0, offset);
  activeSourceNode = src;

  panel.midiLed.setAttribute("fill", "#36d3b2");
  setTimeout(() => panel.midiLed && panel.midiLed.setAttribute("fill", "#ffffff"), 220);
  startAnimLoop();
}

function applyLoadedTrace(payload) {
  if (!payload || !payload.data) return;
  traceData = payload.data;
  document.getElementById("trace-title").textContent = traceData.title || payload.path;

  // Apply custom A/B/C track labels if provided by the trace
  const labels = traceData.audio_labels || {};
  if (labels.source) document.getElementById("btn-aud-source").textContent = `A: ${labels.source}`;
  if (labels.best)   document.getElementById("btn-aud-best").textContent   = `B: ${labels.best}`;
  if (labels.target) document.getElementById("btn-aud-target").textContent = `C: ${labels.target}`;

  const scrub = document.getElementById("scrubber");
  scrub.max = String(Math.max(0, traceData.trace.length - 1));
  updateView(traceData.trace.length - 1);
  preloadAuditionAudio(traceData.audio);
  window.s950Api.watchTrace(payload.path);
}

function toggleReplay() {
  const btn = document.getElementById("btn-play");
  if (playing) {
    playing = false;
    clearInterval(playTimer);
    btn.textContent = "Play Replay";
    return;
  }
  if (!traceData || traceData.trace.length === 0) return;
  playing = true;
  btn.textContent = "Pause";
  if (currentIdx >= traceData.trace.length - 1) currentIdx = 0;
  updateView(currentIdx);
  playTimer = setInterval(() => {
    if (currentIdx >= traceData.trace.length - 1) {
      toggleReplay();
      return;
    }
    updateView(currentIdx + 1);
  }, 240);
}

async function init() {
  const svgMarkup = await window.s950Api.getSvg();
  mountSvg(svgMarkup);

  document.getElementById("scrubber").addEventListener("input", (e) => {
    if (playing) toggleReplay();
    updateView(Number(e.target.value));
  });
  document.getElementById("btn-play").addEventListener("click", toggleReplay);
  document.getElementById("btn-open").addEventListener("click", async () => {
    const res = await window.s950Api.openTraceDialog();
    if (res) applyLoadedTrace(res);
  });

  document.getElementById("btn-aud-source").addEventListener("click", () => playAudition("source", "btn-aud-source"));
  document.getElementById("btn-aud-best").addEventListener("click", () => playAudition("best", "btn-aud-best"));
  document.getElementById("btn-aud-target").addEventListener("click", () => playAudition("target", "btn-aud-target"));
  document.getElementById("btn-aud-stop").addEventListener("click", stopAudition);

  for (const id of ["chk-source", "chk-best", "chk-target"]) {
    document.getElementById(id).addEventListener("change", () => drawFft());
  }
  document.getElementById("chk-loop").addEventListener("change", () => {
    if (activeSourceNode) activeSourceNode.loop = document.getElementById("chk-loop").checked;
  });

  // Click-to-seek on waveform canvas
  document.getElementById("waveform-canvas").addEventListener("click", (e) => {
    const buf = decodedAudio[activeTrackKey] || decodedAudio.best;
    if (!buf) return;
    const rect = e.target.getBoundingClientRect();
    const frac = clamp((e.clientX - rect.left) / rect.width, 0, 1);
    const btnMap = { source: "btn-aud-source", best: "btn-aud-best", target: "btn-aud-target" };
    playAudition(activeTrackKey, btnMap[activeTrackKey] || "btn-aud-best", frac * buf.duration);
  });

  window.s950Api.onTraceUpdated((payload) => applyLoadedTrace(payload));

  const def = await window.s950Api.loadDefaultTrace();
  if (def) applyLoadedTrace(def);

  const progRes = await window.s950Api.loadProgram(def && def.data ? def.data.program_path : null);
  if (progRes && progRes.data) {
    activeProgram = progRes.data;
    renderBackPanel();
  }

  // Back-panel flip & tab controls
  document.getElementById("btn-flip-top").addEventListener("click", () => {
    if (isFlipped) flipToFront();
    else flipToBack(activeBackTab);
  });
  document.getElementById("btn-flip-back").addEventListener("click", flipToFront);
  document.querySelectorAll(".back-tab").forEach((btn) => {
    btn.addEventListener("click", () => {
      activeBackTab = btn.dataset.tab;
      document.querySelectorAll(".back-tab").forEach((b) => b.classList.toggle("active", b === btn));
      renderBackPanel();
    });
  });
  document.getElementById("btn-kg-prev").addEventListener("click", () => {
    if (!activeProgram || !activeProgram.keygroups.length) return;
    activeKgIdx = (activeKgIdx - 1 + activeProgram.keygroups.length) % activeProgram.keygroups.length;
    renderBackPanel();
  });
  document.getElementById("btn-kg-next").addEventListener("click", () => {
    if (!activeProgram || !activeProgram.keygroups.length) return;
    activeKgIdx = (activeKgIdx + 1) % activeProgram.keygroups.length;
    renderBackPanel();
  });
  document.getElementById("btn-rerender").addEventListener("click", triggerLiveRerender);

  window.addEventListener("keydown", (e) => {
    if (e.target.tagName === "INPUT" || e.target.tagName === "SELECT") return;
    if (e.key === "Escape" && isFlipped) flipToFront();
    if (e.key === "f" || e.key === "F") {
      if (isFlipped) flipToFront();
      else flipToBack(activeBackTab);
    }
  });
}

function flipToBack(tab) {
  activeBackTab = tab || activeBackTab;
  isFlipped = true;
  document.getElementById("rack-flipper").classList.add("flipped");
  document.getElementById("btn-flip-top").textContent = "Flip to Front Panel (F)";
  document.querySelectorAll(".back-tab").forEach((b) => b.classList.toggle("active", b.dataset.tab === activeBackTab));
  renderBackPanel();
}

function flipToFront() {
  isFlipped = false;
  document.getElementById("rack-flipper").classList.remove("flipped");
  document.getElementById("btn-flip-top").textContent = "Flip to Back LCD (F)";
}

function scheduleRerender() {
  if (!document.getElementById("chk-auto-render").checked) return;
  if (rerenderTimer) clearTimeout(rerenderTimer);
  rerenderTimer = setTimeout(() => triggerLiveRerender(), 45);
}

async function triggerLiveRerender() {
  if (!activeProgram || !traceData) return;
  const statusEl = document.getElementById("render-status");
  statusEl.innerHTML = "Rendering via Headless C++...";
  try {
    const res = await window.s950Api.renderProgram({
      program: activeProgram,
      sourceWavPath: traceData.audio ? traceData.audio.source : null,
      numFrames: traceData.num_frames || 126000,
      sampleRate: traceData.sample_rate || 44100,
    });
    if (!audioCtx) {
      audioCtx = new AudioContext();
      analyser = audioCtx.createAnalyser();
      analyser.fftSize = 2048;
      analyser.smoothingTimeConstant = 0.72;
      analyser.connect(audioCtx.destination);
    }
    const bin = Uint8Array.from(atob(res.audioB64), (c) => c.charCodeAt(0));
    const buf = await audioCtx.decodeAudioData(bin.buffer);
    decodedAudio.best = buf;
    avgSpectrumDb.best = computeAverageSpectrumDb(buf, 2048);
    drawWaveform();
    drawFft();
    if (isAudioPlaying && activeTrackKey === "best") {
      playAudition("best", "btn-aud-best");
    }
    statusEl.innerHTML = `Rendered in <b>${res.renderMs} ms</b><br/>Updated B: Candidate + FFT`;
  } catch (err) {
    statusEl.innerHTML = `Render error:<br/>${err.message}`;
  }
}

function renderBackPanel() {
  const body = document.getElementById("back-lcd-body");
  if (!activeProgram || !activeProgram.keygroups || activeProgram.keygroups.length === 0) {
    body.innerHTML = "<div>No S950 program loaded.</div>";
    return;
  }

  const kg = activeProgram.keygroups[activeKgIdx];
  document.getElementById("kg-label").textContent =
    `KG ${String(activeKgIdx + 1).padStart(2, "0")}/${String(activeProgram.keygroups.length).padStart(2, "0")} · ${kg.name || "SLICE"} [MIDI ${kg.low_key}]`;

  const makeSlider = (id, label, val, min, max, step, unit, onChange) => {
    const wrap = document.createElement("div");
    wrap.className = "lcd-row";
    const lbl = document.createElement("span");
    lbl.textContent = label;
    const right = document.createElement("span");
    right.style.display = "inline-flex";
    right.style.alignItems = "center";
    right.style.gap = "5px";
    const inp = document.createElement("input");
    inp.type = "range";
    inp.min = String(min);
    inp.max = String(max);
    inp.step = String(step);
    inp.value = String(val);
    const valSpan = document.createElement("span");
    valSpan.style.minWidth = "44px";
    valSpan.style.textAlign = "right";
    valSpan.textContent = `${Number(val).toFixed(step < 1 ? 2 : 0)}${unit}`;
    inp.addEventListener("input", () => {
      const nv = Number(inp.value);
      valSpan.textContent = `${nv.toFixed(step < 1 ? 2 : 0)}${unit}`;
      onChange(nv);
      scheduleRerender();
    });
    right.appendChild(inp);
    right.appendChild(valSpan);
    wrap.appendChild(lbl);
    wrap.appendChild(right);
    return wrap;
  };

  const makeCell = (pageNum, title, rows) => {
    const cell = document.createElement("div");
    cell.className = "lcd-cell";
    const hdr = document.createElement("div");
    hdr.className = "lcd-cell-hdr";
    hdr.innerHTML = `<span>${title}</span><span>P.${pageNum}</span>`;
    cell.appendChild(hdr);
    rows.forEach((r) => cell.appendChild(r));
    return cell;
  };

  const grid = document.createElement("div");
  grid.className = "lcd-grid";

  if (activeBackTab === "sample") {
    const maxF = 110421;
    kg.timestretch = kg.timestretch || { enabled: false, mode: "cyclic", ratio: 1.0, cycle_samples: 800, width: 1 };
    const ts = kg.timestretch;

    const tsToggle = document.createElement("div");
    tsToggle.className = "lcd-row";
    tsToggle.innerHTML = `<span>STRETCH</span><label><input type="checkbox" ${ts.enabled ? "checked" : ""}/> ON</label>`;
    tsToggle.querySelector("input").addEventListener("change", (e) => {
      ts.enabled = e.target.checked;
      scheduleRerender();
    });

    const tsMode = document.createElement("div");
    tsMode.className = "lcd-row";
    tsMode.innerHTML = `<span>MODE</span><select><option value="cyclic" ${ts.mode === "cyclic" ? "selected" : ""}>CYCLIC</option><option value="intell" ${ts.mode === "intell" ? "selected" : ""}>INTELL</option></select>`;
    tsMode.querySelector("select").addEventListener("change", (e) => {
      ts.mode = e.target.value;
      scheduleRerender();
    });

    grid.appendChild(makeCell("06", "START / END POINT", [
      makeSlider("sf", "START", kg.start_frame || 0, 0, maxF - 1000, 250, "", (v) => { kg.start_frame = Math.round(v); }),
      makeSlider("ef", "END", kg.end_frame || maxF, 1000, maxF, 250, "", (v) => { kg.end_frame = Math.round(v); }),
    ]));
    grid.appendChild(makeCell("08", "REPLAY / LOOP", [
      makeSlider("tr", "TUNE", kg.zone_transpose || 0, -12, 18, 0.1, "st", (v) => { kg.zone_transpose = v; }),
      makeSlider("ld", "LOUD", kg.zone_loudness || 0, -24, 12, 1, "dB", (v) => { kg.zone_loudness = Math.round(v); }),
    ]));
    grid.appendChild(makeCell("14", "AKAI TIME STRETCH", [
      tsToggle,
      tsMode,
      makeSlider("tsr", "RATIO", ts.ratio || 1.0, 0.5, 2.5, 0.05, "x", (v) => { ts.ratio = v; }),
      makeSlider("tsc", "CYCLE", ts.cycle_samples || 800, 120, 2000, 20, "", (v) => { ts.cycle_samples = Math.round(v); }),
    ]));
  } else if (activeBackTab === "program") {
    activeProgram.trims = activeProgram.trims || {};
    const tr = activeProgram.trims;
    grid.appendChild(makeCell("ALL", "PROGRAM GLOBAL TRIMS", [
      makeSlider("gc", "CUTOFF", tr.cutoff ?? 0, -99, 99, 1, "", (v) => { tr.cutoff = v; }),
      makeSlider("ga", "VCF AMT", tr.amount ?? 0, -50, 50, 1, "", (v) => { tr.amount = v; }),
      makeSlider("gd", "VCA DEC", tr.vca_decay ?? 0, -99, 99, 1, "", (v) => { tr.vca_decay = v; }),
      makeSlider("gr", "VCA REL", tr.vca_release ?? 0, -99, 99, 1, "", (v) => { tr.vca_release = v; }),
    ]));
    grid.appendChild(makeCell("06", "KG FILTER (36dB/OCT)", [
      makeSlider("zf", "CUTOFF", kg.zone_filter ?? 99, 0, 99, 1, "", (v) => { kg.zone_filter = Math.round(v); }),
      makeSlider("va", "ENV AMT", kg.vcf_amount ?? 0, -50, 50, 1, "", (v) => { kg.vcf_amount = Math.round(v); }),
      makeSlider("vd", "VCF DEC", kg.vcf_decay ?? 24, 0, 99, 1, "", (v) => { kg.vcf_decay = Math.round(v); }),
      makeSlider("cg", "CHOKE", kg.choke_group ?? 1, 0, 8, 1, "", (v) => { kg.choke_group = Math.round(v); }),
    ]));
    grid.appendChild(makeCell("06", "KG AMP ENVELOPE (VCA)", [
      makeSlider("aa", "ATTACK", kg.vca_attack ?? 0, 0, 99, 1, "", (v) => { kg.vca_attack = Math.round(v); }),
      makeSlider("ad", "DECAY", kg.vca_decay ?? 0, 0, 99, 1, "", (v) => { kg.vca_decay = Math.round(v); }),
      makeSlider("as", "SUSTAIN", kg.vca_sustain ?? 99, 0, 99, 1, "", (v) => { kg.vca_sustain = Math.round(v); }),
      makeSlider("ar", "RELEASE", kg.vca_release ?? 20, 0, 99, 1, "", (v) => { kg.vca_release = Math.round(v); }),
    ]));
  } else {
    activeProgram.input_stage = activeProgram.input_stage || { enabled: true, sample_rate: 24000, input_gain_db: 7.5, clip_knee: 0.35, bit_depth: 12, anti_alias: true };
    activeProgram.trims = activeProgram.trims || { resonance: 0 };
    const ins = activeProgram.input_stage;

    const dacSel = document.createElement("div");
    dacSel.className = "lcd-row";
    dacSel.innerHTML = `<span>DAC MODE</span><select><option value="zoh" ${activeProgram.dac_mode === "zoh" ? "selected" : ""}>ZOH (HW)</option><option value="linear" ${activeProgram.dac_mode !== "zoh" ? "selected" : ""}>LINEAR</option></select>`;
    dacSel.querySelector("select").addEventListener("change", (e) => {
      activeProgram.dac_mode = e.target.value;
      scheduleRerender();
    });

    grid.appendChild(makeCell("ADC", "12-BIT INPUT STAGE", [
      makeSlider("sr", "RATE", ins.sample_rate || 24000, 7500, 48000, 500, "Hz", (v) => { ins.sample_rate = v; }),
      makeSlider("ig", "DRIVE", ins.input_gain_db || 0, -12, 24, 0.5, "dB", (v) => { ins.input_gain_db = v; }),
      makeSlider("bd", "BITS", ins.bit_depth || 12, 6, 16, 1, "b", (v) => { ins.bit_depth = Math.round(v); }),
    ]));
    grid.appendChild(makeCell("DAC", "ZOH & MF6 FILTER", [
      dacSel,
      makeSlider("fs", "MF6 SAT", activeProgram.filter_saturation || 0, 0, 1, 0.05, "", (v) => { activeProgram.filter_saturation = v; }),
      makeSlider("rs", "RESON", activeProgram.trims.resonance || 0, 0, 95, 1, "%", (v) => { activeProgram.trims.resonance = v; }),
    ]));
    grid.appendChild(makeCell("OUT", "ANALOG OUTPUT BUS", [
      makeSlider("od", "OUT DRV", activeProgram.output_drive || 0, 0, 1, 0.05, "", (v) => { activeProgram.output_drive = v; }),
      makeSlider("gn", "MASTER", activeProgram.gain || 0.9, 0.2, 1.5, 0.05, "", (v) => { activeProgram.gain = v; }),
    ]));
  }

  body.innerHTML = "";
  body.appendChild(grid);
}

init();
