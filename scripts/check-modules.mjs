#!/usr/bin/env node
// Checks the module structure of src/ that RFC-0001 defines: every module is in the folder of a layer, imports only point
// to earlier layers, no imports form a cycle, main.avo reaches every module, and no module exceeds the size limit.
import { readFileSync, readdirSync } from "node:fs";
import path from "node:path";
import { collectAvoFiles, repoRoot } from "./lib.mjs";

const LAYERS = ["base", "syntax", "sema", "ir", "interpreter", "ownership", "codegen"];
const TOP = ["driver", "build", "main"]; // directly in src/
const MAX_LINES = 5000;

const src = path.join(repoRoot, "src");
const errors = [];
const modules = new Map(); // dotted path -> { layer, imports }

for (const entry of readdirSync(src, { withFileTypes: true, recursive: true })) {
  const file = path.relative(src, path.join(entry.parentPath, entry.name));
  if (entry.isDirectory() ? !LAYERS.includes(file) : !file.endsWith(".avo")) {
    errors.push(`src/${file}: only the layer folders and .avo files belong in src/`);
  }
}
for (const file of collectAvoFiles(src)) {
  const name = path.relative(src, file).replace(/\\/g, "/").slice(0, -4).replace(/\//g, ".");
  const text = readFileSync(file, "utf8");
  const [folder, module] = name.includes(".") ? name.split(".") : ["", name];
  const layer = folder ? LAYERS.indexOf(folder) : LAYERS.length;
  if (!folder && !TOP.includes(module)) errors.push(`src/${module}.avo: belongs in the folder of its layer`);
  const lines = text.split("\n").length - 1;
  if (lines > MAX_LINES) errors.push(`${name}: ${lines} lines, the limit is ${MAX_LINES}`);
  const imports = [...text.matchAll(/^use ([a-z_0-9.]+)/gm)].map((m) => m[1]).filter((m) => !m.startsWith("std."));
  modules.set(name, { layer, imports });
}
for (const [name, { layer, imports }] of modules) {
  for (const target of imports) {
    const to = modules.get(target);
    if (!to) errors.push(`${name}: imports '${target}', which does not exist`);
    else if (to.layer > layer) errors.push(`${name}: imports '${target}' from a later layer`);
  }
}
const state = new Map(); // 1 while on the path, 2 when done
function visit(name, trail) {
  if (state.get(name) === 2 || !modules.has(name)) return;
  if (state.get(name) === 1) { errors.push(`import cycle: ${[...trail.slice(trail.indexOf(name)), name].join(" -> ")}`); return; }
  state.set(name, 1);
  for (const target of modules.get(name).imports) visit(target, [...trail, name]);
  state.set(name, 2);
}
visit("main", []);
for (const name of modules.keys()) if (!state.has(name)) errors.push(`${name}: main.avo does not reach it, so its tests never run`);

for (const e of errors) console.log(`FAIL ${e}`);
console.log(`SUMMARY: ${errors.length ? "FAIL" : "PASS"} check-modules (modules=${modules.size}, layers=${LAYERS.length}, failures=${errors.length})`);
process.exit(errors.length ? 1 : 0);
