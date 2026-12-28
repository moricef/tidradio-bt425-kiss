// SPDX-License-Identifier: Apache-2.0
// The page in headless Chromium with the simulated adapter. SHOTS=folder saves screenshots.
import test from "node:test";
import assert from "node:assert/strict";
import { spawn } from "node:child_process";
import { createServer } from "node:http";
import { mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { extname, join } from "node:path";
import { tmpdir } from "node:os";

const root = new URL("../web/", import.meta.url).pathname, types = { ".html": "text/html", ".js": "text/javascript", ".css": "text/css", ".txt": "text/plain" };
const sleep = ms => new Promise(r => setTimeout(r, ms));
let server, chrome, dir, base, ws, id = 0, errors = [];
const waiting = new Map();
const cdp = (method, params = {}) => new Promise((ok, no) => { waiting.set(++id, { ok, no }); ws.send(JSON.stringify({ id, method, params })); });
const js = async code => { const r = await cdp("Runtime.evaluate", { expression: code, awaitPromise: true, returnByValue: true, userGesture: true }); if (r.exceptionDetails) throw new Error(r.exceptionDetails.exception?.description); return r.result.value; };
const until = async (code, ms = 15000) => { for (const t = Date.now(); Date.now() - t < ms; await sleep(50)) if (await js(code)) return; throw new Error(`timeout: ${code}\n${await js("document.querySelector('main').innerText")}`); };
const seen = s => `!!document.querySelector('${s}')?.checkVisibility()`, click = s => js(`document.querySelector('${s}').click()`);
const result = () => js("document.querySelector('#result').textContent");
const shot = async n => { if (process.env.SHOTS) writeFileSync(join(process.env.SHOTS, n + ".png"), Buffer.from((await cdp("Page.captureScreenshot", { captureBeyondViewport: true })).data, "base64")); };
const open = async query => { errors = []; await cdp("Page.navigate", { url: base + query }); await sleep(100); await until("document.body?.dataset.ready === '1'"); };
const file = code => js(`{ const t = new DataTransfer(); t.items.add(new File([${code}], "test.bin")); const f = document.querySelector("#file"); f.files = t.files; f.dispatchEvent(new Event("change")); }`);

test.before(async () => {
  server = createServer((q, r) => {
    try { const p = new URL(q.url, "http://x").pathname; if (p.includes("..")) throw 0; const d = readFileSync(join(root, p === "/" ? "index.html" : p)); r.writeHead(200, { "content-type": types[extname(p) || ".html"] || "application/octet-stream" }); r.end(d); }
    catch { r.writeHead(404); r.end(); }
  }).listen(0, "127.0.0.1");
  await new Promise(r => server.on("listening", r)); base = `http://127.0.0.1:${server.address().port}/`;
  dir = mkdtempSync(join(tmpdir(), "bt425-page-"));
  chrome = spawn(process.env.CHROMIUM || "chromium", ["--headless=new", "--remote-debugging-port=0", `--user-data-dir=${dir}`, "--no-first-run", "--window-size=820,1000", "about:blank"], { stdio: ["ignore", "ignore", "pipe"] });
  const port = await new Promise((ok, no) => { let s = ""; chrome.stderr.on("data", d => { s += d; const m = /127\.0\.0\.1:(\d+)\/devtools/.exec(s); if (m) ok(m[1]); }); chrome.on("exit", () => no(new Error(s))); });
  const page = (await (await fetch(`http://127.0.0.1:${port}/json`)).json()).find(t => t.type === "page");
  ws = new WebSocket(page.webSocketDebuggerUrl); await new Promise(r => { ws.onopen = r; });
  ws.onmessage = e => {
    const m = JSON.parse(e.data);
    if (m.id) { const w = waiting.get(m.id); waiting.delete(m.id); m.error ? w.no(new Error(m.error.message)) : w.ok(m.result); }
    else if (m.method === "Runtime.exceptionThrown") errors.push(m.params.exceptionDetails.exception?.description ?? m.params.exceptionDetails.text);
  };
  await cdp("Runtime.enable"); await cdp("Page.enable");
  await cdp("Browser.setDownloadBehavior", { behavior: "allow", downloadPath: dir });
});
test.after(async () => { if (chrome) { const gone = new Promise(r => chrome.on("exit", r)); await cdp("Browser.close").catch(() => {}); await gone; await sleep(500); } server?.close(); if (dir) rmSync(dir, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 }); });

test("first installation, backup saved, then back to the original", async () => {
  await open("?demo&ms=0"); await shot("1-start"); await click("#connect"); await until(seen("#install"));
  assert.match(await js("document.querySelector('#info').textContent"), /LT807.*TIDRADIO KIT/); assert.ok(!await js(seen("#settings"))); assert.ok(!await js(seen("#restore"))); await shot("2-original");
  await click("#install"); await until(seen("#save")); assert.ok(await js("document.querySelector('#go').disabled")); await shot("3-save");
  await click("#have"); await click("#go"); await until(seen("#result.ok")); assert.match(await result(), /KISS 1\.6 is running/); await shot("4-done");
  const saved = readdirSync(dir).filter(n => /^bt425-original-.*\.bin$/.test(n)); assert.equal(saved.length, 1); assert.equal(readFileSync(join(dir, saved[0])).length, 61140);
  assert.ok(await js("window.fakeKit.other === null"));
  await click("#restore"); await file("window.fakeOriginal"); await until(seen("#press")); await shot("5-button");
  await until(seen("#result.ok")); assert.match(await result(), /restored/); assert.deepEqual(errors, []);
});
test("backup postponed: updates blocked, then done", async () => {
  await open("?demo&ms=0"); await click("#connect"); await until(seen("#install")); await click("#install"); await until(seen("#save")); await click("#later"); await until(seen("#result.ok"));
  assert.ok(await js(seen("#backup"))); for (const b of ["install", "restore"]) assert.ok(!await js(seen("#" + b)), b);
  await click("#backup"); await until(seen("#save")); await click("#have"); await click("#go"); await until(seen("#result.ok")); assert.ok(await js(seen("#restore"))); assert.deepEqual(errors, []);
});
test("update from 1.3, wrong files, settings", async () => {
  await open("?demo=1.3&ms=0"); await click("#connect"); await until(seen("#install"));
  await click("#restore"); await file("new Uint8Array(5000)"); await until(seen("#result.error")); assert.match(await result(), /isn't a firmware file/); await until("!document.querySelector('#restore').disabled");
  await js("import('./js/fake.js').then(F => { window.kissFile = F.fakeImage('kiss', '1.3'); })");                     // only the original can be put back
  await click("#restore"); await file("window.kissFile"); await until("document.querySelector('#result').textContent.includes(\"doesn't hold the original\")"); await until("!document.querySelector('#install').disabled");
  await click("#install"); await until(seen("#blinks")); await sleep(1600); await click("#blinks"); await until(seen("#result.ok")); assert.match(await result(), /KISS 1\.6/);
  await js("document.querySelector('#name').value='TEST'"); await js("document.querySelector('#baud').value='9600'"); await js("document.querySelector('#autooff').value='30'"); await click("#settings button"); await until("document.querySelector('#saved').textContent === 'Saved.'");
  assert.equal(await js("window.fakeKit.set.name + window.fakeKit.set.baud + window.fakeKit.set.off"), "TEST960030"); assert.deepEqual(errors, []);
});
test("lost connection, and a page without firmware", async () => {
  await open("?demo&ms=0"); await js("window.fakeKit.drop = 300"); await click("#connect"); await until(seen("#install")); await click("#install"); await until(seen("#result.error")); assert.match(await result(), /keeps its previous firmware/); await until("!document.querySelector('#install').disabled");
  await open(""); assert.ok(!await js(seen("#demo"))); assert.ok(await js(seen("#nofirmware"))); assert.deepEqual(errors, []);
});
