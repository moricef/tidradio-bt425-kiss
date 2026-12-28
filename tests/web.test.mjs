// SPDX-License-Identifier: Apache-2.0
// node --test tests/web.test.mjs     IMAGE=... ORIGINAL=... also checks real files, if given
import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { crc16, inspect, packets } from "../web/js/image.js";
import { FakeKit, fakeImage } from "../web/js/fake.js";
import { Kit } from "../web/js/kit.js";

const pause = () => new Promise(r => setTimeout(r, 1)), no = () => {};
const kit = async (dev, log) => { const k = new Kit(dev, log, pause); await k.identify(); return k; };
const original = fakeImage("original"), v15 = inspect(fakeImage("kiss", "1.5")), v16 = inspect(fakeImage("kiss", "1.6"));

test("images: accepted and refused", () => {
  assert.equal(crc16(new TextEncoder().encode("123456789")), 0x4b37);
  assert.equal(inspect(original).kind, "original");
  const whole = new Uint8Array(0x20000).fill(255); whole.set(original); assert.equal(inspect(whole).data.length, 61140);
  const bad = original.slice(); bad[5000] ^= 1; assert.throws(() => inspect(bad), /checksum/);
  assert.throws(() => inspect(original.slice(0, 40000)), /cut short/);
  assert.throws(() => inspect(new Uint8Array(100)), /isn't a firmware/);
  assert.equal(packets(v15.data).length, Math.ceil(v15.data.length / 16) + 2);
});

test("original -> KISS, backup with lost blocks, free, back to the original", async () => {
  const dev = new FakeKit(original, { gaps: 1 }), k = await kit(dev);
  assert.ok(k.info.original && k.info.known && !k.info.kiss);
  await k.waitButton(assert.fail); await k.send(v15, no);
  assert.equal(k.info.kiss, "1.5"); assert.ok(k.info.kept);
  assert.deepEqual(await k.backup(no), original);
  await k.free(); assert.ok(!k.info.kept);
  await assert.rejects(k.waitButton(), /button/);
  dev.seconds = 120; await k.waitButton(); await k.send(inspect(original), no); assert.ok(k.info.original);
});

test("update refused while the original is kept", async () => {
  const dev = new FakeKit(original), k = await kit(dev); await k.send(v15, no);
  dev.seconds = 120; await assert.rejects(k.send(v16, no), /keeps its previous/); assert.ok(k.info.kept);
});

test("interrupted transfer keeps the previous firmware", async () => {
  const dev = new FakeKit(original, { drop: 500 }), k = await kit(dev);
  await assert.rejects(k.send(v15, no), /interrupted/); await k.identify(); assert.ok(k.info.original);
  await k.send(v15, no); assert.equal(k.info.kiss, "1.5");
});

test("packets still queued by the browser are not cut off", async () => {
  const dev = new FakeKit(original, { queued: true }), k = await kit(dev); await k.send(v15, no); assert.equal(k.info.kiss, "1.5");
});

test("1.3 has no timer: the page asks", async () => {
  const dev = new FakeKit(fakeImage("kiss", "1.3")), k = await kit(dev); let asked = 0;
  assert.ok(!k.info.timed); await k.waitButton(async () => { asked++; dev.seconds = 120; }); assert.equal(asked, 1);
  await k.send(v15, no); assert.equal(k.info.kiss, "1.5"); assert.ok(!k.info.kept);
});

test("settings", async () => {
  const dev = new FakeKit(fakeImage("kiss")), k = await kit(dev);
  assert.equal(await k.settings({ name: "K1 KISS", baud: 38400 }), false);
  assert.equal(await k.settings({ name: "F0 TEST", baud: 9600 }), true); assert.equal(k.info.name, "F0 TEST"); assert.equal(k.info.baud, 9600);
  assert.equal(k.info.autoOff, null);                                  // 1.5 has no auto-off
  const n = await kit(new FakeKit(fakeImage("kiss", "1.6"))); assert.equal(n.info.autoOff, 60);
  assert.equal(await n.settings({ name: "K1 KISS", baud: 38400, autoOff: 10 }), true); await n.identify(); assert.equal(n.info.autoOff, 10);
  await assert.rejects(k.settings({ name: "é", baud: 9600 }), /plain/);
});

test("real files", { skip: !process.env.IMAGE }, () => {
  assert.equal(inspect(new Uint8Array(readFileSync(process.env.IMAGE))).kind, "kiss");
  if (process.env.ORIGINAL) assert.equal(inspect(new Uint8Array(readFileSync(process.env.ORIGINAL))).kind, "original");
});
