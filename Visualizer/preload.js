const { contextBridge, ipcRenderer } = require("electron");

contextBridge.exposeInMainWorld("s950Api", {
  getSvg: () => ipcRenderer.invoke("s950:get-svg"),
  loadDefaultTrace: () => ipcRenderer.invoke("s950:load-default-trace"),
  openTraceDialog: () => ipcRenderer.invoke("s950:open-trace-dialog"),
  watchTrace: (filePath) => ipcRenderer.invoke("s950:watch-trace", filePath),
  readAudioBase64: (filePath) => ipcRenderer.invoke("s950:read-audio-b64", filePath),
  loadProgram: (filePath) => ipcRenderer.invoke("s950:load-program", filePath),
  renderProgram: (req) => ipcRenderer.invoke("s950:render-program", req),
  onTraceUpdated: (cb) => ipcRenderer.on("s950:trace-updated", (_e, payload) => cb(payload)),
});
