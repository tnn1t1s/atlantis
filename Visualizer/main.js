const { app, BrowserWindow, dialog, ipcMain } = require("electron");
const { execFile } = require("child_process");
const fs = require("fs");
const os = require("os");
const path = require("path");

let mainWindow = null;
let traceWatcher = null;

function createWindow() {
  mainWindow = new BrowserWindow({
    width: 1480,
    height: 960,
    minWidth: 1120,
    minHeight: 760,
    backgroundColor: "#121417",
    title: "Mz950 — Agentic S950 Front-Panel & FFT Analyzer",
    webPreferences: {
      preload: path.join(__dirname, "preload.js"),
      contextIsolation: true,
      nodeIntegration: false,
    },
  });

  mainWindow.loadFile(path.join(__dirname, "index.html"));

  const ssIdx = process.argv.indexOf("--screenshot");
  if (ssIdx !== -1 && process.argv[ssIdx + 1]) {
    const outPath = process.argv[ssIdx + 1];
    mainWindow.webContents.once("did-finish-load", () => {
      setTimeout(async () => {
        try {
          const img = await mainWindow.webContents.capturePage();
          fs.writeFileSync(outPath, img.toPNG());
        } finally {
          app.quit();
        }
      }, 1200);
    });
  }
}

function readTraceFile(filePath) {
  const raw = fs.readFileSync(filePath, "utf8");
  return { path: filePath, data: JSON.parse(raw) };
}

ipcMain.handle("s950:get-svg", () => {
  const svgPath = path.resolve(__dirname, "..", "docs", "s950-front-panel.svg");
  return fs.readFileSync(svgPath, "utf8");
});

ipcMain.handle("s950:load-default-trace", () => {
  const defaultPath = path.join(__dirname, "sample-trace.json");
  if (!fs.existsSync(defaultPath)) return null;
  return readTraceFile(defaultPath);
});

ipcMain.handle("s950:open-trace-dialog", async () => {
  const res = await dialog.showOpenDialog(mainWindow, {
    title: "Open S950 Hill-Climbing Trace JSON",
    filters: [{ name: "JSON Trace", extensions: ["json"] }],
    properties: ["openFile"],
  });
  if (res.canceled || res.filePaths.length === 0) return null;
  return readTraceFile(res.filePaths[0]);
});

ipcMain.handle("s950:watch-trace", (_evt, filePath) => {
  if (traceWatcher) {
    traceWatcher.close();
    traceWatcher = null;
  }
  if (!filePath || !fs.existsSync(filePath)) return false;
  traceWatcher = fs.watch(filePath, () => {
    try {
      const payload = readTraceFile(filePath);
      if (mainWindow && !mainWindow.isDestroyed()) {
        mainWindow.webContents.send("s950:trace-updated", payload);
      }
    } catch (_) {
      // Ignore partial writes while Python is flushing JSON
    }
  });
  return true;
});

ipcMain.handle("s950:read-audio-b64", (_evt, filePath) => {
  if (!filePath || !fs.existsSync(filePath)) return null;
  return fs.readFileSync(filePath).toString("base64");
});

ipcMain.handle("s950:load-program", (_evt, filePath) => {
  const target = filePath && fs.existsSync(filePath)
    ? filePath
    : path.join(__dirname, "goldie-timeless-168-program.json");
  if (!fs.existsSync(target)) return null;
  return { path: target, data: JSON.parse(fs.readFileSync(target, "utf8")) };
});

ipcMain.handle("s950:render-program", (_evt, { program, sourceWavPath, numFrames, sampleRate }) => {
  return new Promise((resolve, reject) => {
    const cli = path.resolve(__dirname, "..", "Headless", "s950_render");
    if (!fs.existsSync(cli)) {
      return reject(new Error("Headless/s950_render binary not found. Run make -C Headless all"));
    }

    // Clone program and resolve symbolic sample name "break" to actual WAV path for CLI
    const resolved = JSON.parse(JSON.stringify(program));
    if (Array.isArray(resolved.keygroups) && sourceWavPath) {
      for (const kg of resolved.keygroups) {
        if (!kg.sample || kg.sample === "break" || !fs.existsSync(kg.sample)) {
          kg.sample = sourceWavPath;
        }
      }
    }

    const tmpProg = path.join(os.tmpdir(), "mz950_live_prog.json");
    const tmpWav = path.join(os.tmpdir(), "mz950_live_out.wav");
    fs.writeFileSync(tmpProg, JSON.stringify(resolved), "utf8");

    const args = ["--program", tmpProg, "--out", tmpWav, "--mono", "--pcm16"];
    if (sampleRate) args.push("--sr", String(Math.round(sampleRate)));
    if (numFrames) args.push("--frames", String(Math.round(numFrames)));

    const t0 = Date.now();
    execFile(cli, args, (err, _stdout, stderr) => {
      if (err) {
        return reject(new Error(stderr || err.message));
      }
      const renderMs = Date.now() - t0;
      const b64 = fs.readFileSync(tmpWav).toString("base64");
      resolve({ audioB64: b64, renderMs, outPath: tmpWav });
    });
  });
});

app.whenReady().then(() => {
  createWindow();
  app.on("activate", () => {
    if (BrowserWindow.getAllWindows().length === 0) createWindow();
  });
});

app.on("window-all-closed", () => {
  if (traceWatcher) traceWatcher.close();
  if (process.platform !== "darwin") app.quit();
});
