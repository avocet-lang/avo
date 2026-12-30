// Shared execution, WSL/Linux mode, batching, and diagnostic helpers for scripts/*.mjs.

import { execFile, spawn } from "node:child_process";
import { createHash } from "node:crypto";
import { existsSync, mkdirSync, readdirSync, readFileSync, statSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
export const repoRoot = path.resolve(__dirname, "..");

export function toWslPath(p) {
  const abs = path.resolve(p).replace(/\\/g, "/");
  const m = /^([A-Za-z]):\/(.*)$/.exec(abs);
  if (m) {
    return `/mnt/${m[1].toLowerCase()}/${m[2]}`;
  }
  return abs;
}

export function parseCommonArgs(argv) {
  const opts = {
    linux: false,
    avo: process.env.AVO_BIN || "",
    avocet: process.env.AVOCET_BIN || "",
    testsRoot: "",
    noBuild: false,
    jobs: 0,
  };
  for (let i = 2; i < argv.length; i++) {
    const a = argv[i];
    if (a === "--linux") {
      opts.linux = true;
    } else if (a === "--no-build") {
      opts.noBuild = true;
    } else if (a === "--avo" && i + 1 < argv.length) {
      opts.avo = argv[++i];
    } else if (a === "--avocet" && i + 1 < argv.length) {
      opts.avocet = argv[++i];
    } else if (a === "--tests-root" && i + 1 < argv.length) {
      opts.testsRoot = argv[++i];
    } else if (a === "--jobs" && i + 1 < argv.length) {
      opts.jobs = Math.max(1, Number.parseInt(argv[++i], 10) || 4);
    }
  }
  const useWsl = opts.linux && process.platform === "win32";
  const targetLinux = opts.linux || process.platform === "linux";
  if (opts.jobs <= 0) {
    const cpuCount = os.cpus().length || 4;
    opts.jobs = useWsl ? Math.min(6, Math.max(2, cpuCount)) : Math.max(2, Math.min(8, cpuCount));
  } else {
    opts.jobs = Math.min(useWsl ? 6 : 8, opts.jobs);
  }
  return { ...opts, useWsl, targetLinux };
}

export function resolveFirstExisting(candidates) {
  for (const p of candidates) {
    if (p && existsSync(p)) {
      return p;
    }
  }
  return "";
}

export function collectAvoFiles(dir) {
  if (!existsSync(dir)) {
    return [];
  }
  const out = [];
  function walk(cur) {
    const entries = readdirSync(cur, { withFileTypes: true });
    entries.sort((a, b) => (a.name < b.name ? -1 : a.name > b.name ? 1 : 0));
    for (const ent of entries) {
      const full = path.join(cur, ent.name);
      if (ent.isDirectory()) {
        walk(full);
      } else if (ent.isFile() && ent.name.endsWith(".avo")) {
        out.push(full);
      }
    }
  }
  walk(dir);
  return out;
}

export function toTargetPath(ctx, hostPath) {
  if (ctx.useWsl) {
    return toWslPath(hostPath);
  }
  return hostPath;
}

function newestSourceMtimeMs() {
  let latest = 0;
  const manifest = path.join(repoRoot, "Avocet.toml");
  if (existsSync(manifest)) {
    latest = Math.max(latest, statSync(manifest).mtimeMs);
  }
  for (const f of collectAvoFiles(path.join(repoRoot, "src"))) {
    latest = Math.max(latest, statSync(f).mtimeMs);
  }
  return latest;
}

export function runNativeExec(bin, args, env, cwd, timeoutMs = 30000) {
  // The pinned compiler can diverge while instantiating recursive generics.
  const pinnedLinux = process.platform === "linux" && path.basename(bin) === "avocet";
  const actualBin = pinnedLinux ? "bash" : bin;
  const actualArgs = pinnedLinux
    ? ["-c", 'ulimit -v 8000000; exec timeout "$1" "${@:2}"', "_", `${Math.ceil(timeoutMs / 1000)}s`, bin, ...args]
    : args;
  return new Promise((resolve) => {
    const child = execFile(
      actualBin,
      actualArgs,
      { env, cwd, encoding: "utf8", maxBuffer: 32 * 1024 * 1024, timeout: timeoutMs + 1000 },
      (err, stdout, stderr) => {
        const code = err
          ? (err.killed ? 124 : typeof err.code === "number" ? err.code : err.signal ? 128 + (os.constants.signals[err.signal] || 0) : 1)
          : 0;
        resolve({ code, stdout: stdout || "", stderr: stderr || "", err });
      },
    );
    // A program that reads standard input finds its end at once. One that never starts, or ends first, is reported above.
    child.stdin?.on("error", () => {});
    child.stdin?.end();
  });
}

export function runWslSingle(cmdArgs, wslRtDir, wslCwd) {
  const script = [
    'export PATH="$HOME/.cargo/bin:$PATH"',
    'ulimit -v 8000000',
    'export AVOCET_RT_DIR="$1"',
    'cd "$2"',
    'shift 2',
    'timeout 120 "$@"',
  ].join("\n");
  return runNativeExec(
    "wsl.exe",
    ["-e", "bash", "-c", script, "_", wslRtDir, wslCwd, ...cmdArgs],
    process.env,
    repoRoot,
    121000,
  );
}

export async function runPool(items, concurrency, fn) {
  const results = new Array(items.length);
  let next = 0;
  async function worker() {
    while (true) {
      const idx = next++;
      if (idx >= items.length) {
        return;
      }
      results[idx] = await fn(items[idx], idx);
    }
  }
  const workers = [];
  for (let i = 0; i < Math.min(concurrency, items.length); i++) {
    workers.push(worker());
  }
  await Promise.all(workers);
  return results;
}

function runWslChunk(chunkSpecs, wslRtDir, wslCwd) {
  // Runs a batch of commands inside a single wsl.exe bash process.
  // Stdin lines: idx \t captureStdout(0|1) \t timeout \t bin \t arg1 ...
  const script = [
    'export PATH="$HOME/.cargo/bin:$PATH"',
    'ulimit -v 8000000',
    'export AVOCET_RT_DIR="$1"',
    'cd "$2"',
    'mkdir -p .avocet/tmp',
    'outf=$(mktemp .avocet/tmp/wsl-batch-out.XXXXXXXX)',
    'errf=$(mktemp .avocet/tmp/wsl-batch-err.XXXXXXXX)',
    'trap \'rm -f "$outf" "$errf"\' EXIT',
    'while IFS=$\'\\t\' read -r -a parts; do',
    '  [ "${#parts[@]}" -lt 4 ] && continue',
    '  idx="${parts[0]}"',
    '  cap="${parts[1]}"',
    '  limit="${parts[2]}"',
    '  cmd=("${parts[@]:3}")',
    '  if [ "$cap" = "1" ]; then',
    '    timeout "$limit" "${cmd[@]}" >"$outf" 2>"$errf"',
    '    rc=$?',
    '    out_b64=$(base64 < "$outf" | tr -d \'\\r\\n\')',
    '  else',
    '    timeout "$limit" "${cmd[@]}" >/dev/null 2>"$errf"',
    '    rc=$?',
    '    out_b64=""',
    '  fi',
    '  err_b64=$(base64 < "$errf" | tr -d \'\\r\\n\')',
    '  printf \'REC\\t%s\\t%s\\t%s\\t%s\\n\' "$idx" "$rc" "$out_b64" "$err_b64"',
    'done',
  ].join("\n");

  return new Promise((resolve, reject) => {
    const child = spawn("wsl.exe", ["-e", "bash", "-c", script, "_", wslRtDir, wslCwd], {
      cwd: repoRoot,
      env: process.env,
      stdio: ["pipe", "pipe", "pipe"],
    });
    const outChunks = [];
    const errChunks = [];
    child.stdout.on("data", (d) => outChunks.push(d));
    child.stderr.on("data", (d) => errChunks.push(d));
    child.on("error", reject);
    child.on("close", (code) => {
      const stdout = Buffer.concat(outChunks).toString("utf8");
      const stderr = Buffer.concat(errChunks).toString("utf8");
      const parsed = new Map();
      for (const line of stdout.split(/\r?\n/)) {
        if (!line.startsWith("REC\t")) {
          continue;
        }
        const fields = line.split("\t");
        if (fields.length < 5) {
          continue;
        }
        const idx = Number.parseInt(fields[1], 10);
        const rc = Number.parseInt(fields[2], 10);
        const outStr = fields[3] ? Buffer.from(fields[3], "base64").toString("utf8") : "";
        const errStr = fields[4] ? Buffer.from(fields[4], "base64").toString("utf8") : "";
        parsed.set(idx, { code: rc, stdout: outStr, stderr: errStr });
      }
      if (parsed.size !== chunkSpecs.length) {
        reject(
          new Error(
            `WSL batch failed (exit=${code}, got ${parsed.size}/${chunkSpecs.length} results): ${stderr.trim()}`,
          ),
        );
        return;
      }
      resolve(parsed);
    });

    const lines = chunkSpecs.map((spec) => {
      const cap = spec.captureStdout === false ? "0" : "1";
      const limit = `${Math.ceil((spec.timeoutMs || 30000) / 1000)}s`;
      return [String(spec.idx), cap, limit, spec.bin, ...spec.args].join("\t");
    });
    child.stdin.write(lines.join("\n") + "\n");
    child.stdin.end();
  });
}

// Runs many commands in parallel. Under `--linux` on Windows, batches commands into at most
// `min(6, ctx.jobs)` parallel `wsl.exe` invocations.
export async function runBatch(ctx, specs) {
  if (specs.length === 0) {
    return [];
  }
  if (!ctx.useWsl) {
    return runPool(specs, ctx.jobs, async (spec) => {
      const res = await runNativeExec(spec.bin, spec.args, ctx.env, repoRoot, spec.timeoutMs || 30000);
      if (spec.captureStdout === false) {
        return { code: res.code, stdout: "", stderr: res.stderr };
      }
      return { code: res.code, stdout: res.stdout, stderr: res.stderr };
    });
  }

  const workerCount = Math.min(6, Math.max(1, ctx.jobs), specs.length);
  const chunks = Array.from({ length: workerCount }, () => []);
  for (let i = 0; i < specs.length; i++) {
    chunks[i % workerCount].push({ ...specs[i], idx: i });
  }
  const maps = await Promise.all(
    chunks.map((chunk) => runWslChunk(chunk, ctx.targetRtDir, ctx.targetRepoRoot)),
  );
  const results = new Array(specs.length);
  for (const m of maps) {
    for (const [idx, val] of m.entries()) {
      results[idx] = val;
    }
  }
  return results;
}

export async function createContext(opts, { referenceOnly = false } = {}) {
  const isTargetLinux = opts.targetLinux;
  const exe = isTargetLinux ? "" : ".exe";

  const avocetHost =
    opts.avocet ||
    resolveFirstExisting([
      path.join(
        repoRoot,
        ".avocet",
        "week03-pinned-40cfdff",
        isTargetLinux ? "target-linux" : "target-windows",
        "debug",
        `avocet${exe}`,
      ),
    ]);
  if (!avocetHost || !existsSync(avocetHost)) {
    throw new Error(
      `could not find pinned avocet binary for ${isTargetLinux ? "linux" : "windows"}. Pass --avocet <path>.`,
    );
  }

  const rtDirHost = path.dirname(avocetHost);
  const targetRepoRoot = opts.useWsl ? toWslPath(repoRoot) : repoRoot;
  const targetAvocet = opts.useWsl ? toWslPath(avocetHost) : avocetHost;
  const targetRtDir = opts.useWsl ? toWslPath(rtDirHost) : rtDirHost;

  let avoHost = referenceOnly ? "" : opts.avo;
  if (!referenceOnly && !avoHost) {
    // Keep Linux build outputs separate from Windows ones.
    const defaultAvoHost = isTargetLinux
      ? path.join(repoRoot, "target-linux", "debug", "avo")
      : path.join(repoRoot, "target", "debug", "avo.exe");
    const needBuild =
      !opts.noBuild &&
      (!existsSync(defaultAvoHost) || statSync(defaultAvoHost).mtimeMs < newestSourceMtimeMs());

    if (needBuild) {
      mkdirSync(path.dirname(defaultAvoHost), { recursive: true });
      const tmpOutHost = `${defaultAvoHost}.${process.pid}.tmp`;
      const targetTmpOut = opts.useWsl ? toWslPath(tmpOutHost) : tmpOutHost;
      const targetOut = opts.useWsl ? toWslPath(defaultAvoHost) : defaultAvoHost;
      const buildRes = opts.useWsl
        ? await runWslSingle(
            ["bash", "-c", '"$1" build -o "$2" && mv -f "$2" "$3"', "_", targetAvocet, targetTmpOut, targetOut],
            targetRtDir,
            targetRepoRoot,
          )
        : await runNativeExec(
            avocetHost,
            ["build", "-o", defaultAvoHost],
            { ...process.env, AVOCET_RT_DIR: rtDirHost },
            repoRoot,
            120000,
          );
      if (buildRes.code !== 0) {
        throw new Error(
          `failed to build avo binary (${defaultAvoHost}):\n${buildRes.stderr || buildRes.stdout}`,
        );
      }
    }
    avoHost = resolveFirstExisting([
      defaultAvoHost,
      path.join(repoRoot, "target", "debug", `avo${exe}`),
      path.join(repoRoot, "target", "release", `avo${exe}`),
    ]);
  }
  if (!referenceOnly && (!avoHost || !existsSync(avoHost))) {
    throw new Error("could not find built `avo` binary. Run `avocet build` first or pass --avo.");
  }

  const targetAvo = opts.useWsl && avoHost ? toWslPath(avoHost) : avoHost;
  const testsRoot =
    opts.testsRoot ||
    path.join(repoRoot, ".avocet", "week03-pinned-40cfdff", "source", "tests", "ui");

  const env = {
    ...process.env,
    AVOCET_RT_DIR: process.env.AVOCET_RT_DIR || rtDirHost,
  };
  if (isTargetLinux && !opts.useWsl && process.env.HOME) {
    const cargoBin = path.join(process.env.HOME, ".cargo", "bin");
    if (!(env.PATH || "").split(":").includes(cargoBin)) {
      env.PATH = `${cargoBin}:${env.PATH || ""}`;
    }
  }

  return {
    ...opts,
    repoRoot,
    testsRoot,
    avoHost,
    avocetHost,
    rtDirHost,
    targetRepoRoot,
    targetAvo,
    targetAvocet,
    targetRtDir,
    env,
  };
}

// --- Diagnostic parsing and comparison helpers ---

export function parseAvoDiagnostics(stderr) {
  const diags = [];
  const re =
    /^(error|warning)\[(E\d+|W\d+)\]:[^\r\n]*\r?\n\s*-->\s*(.*?):(\d+):(\d+)-(\d+)/gm;
  let m;
  while ((m = re.exec(stderr)) !== null) {
    diags.push({
      severity: m[1],
      code: m[2],
      file: m[3].replace(/\\/g, "/"),
      line: Number.parseInt(m[4], 10),
      col_start: Number.parseInt(m[5], 10),
      col_end: Number.parseInt(m[6], 10),
    });
  }
  return diags;
}

export function isPinnedLexerDiagnostic(d) {
  if (
    d.code === "E1001" ||
    d.code === "E1002" ||
    d.code === "E1003" ||
    d.code === "E1004" ||
    d.code === "E1005" ||
    d.code === "E1010" ||
    d.code === "E1011" ||
    d.code === "E1016"
  ) {
    return true;
  }
  if (d.code === "E1012") {
    return !String(d.message || "").includes("'||'");
  }
  return false;
}

export function isPinnedSyntaxDiagnostic(d) {
  return String(d.code || "").startsWith("E10") || d.code === "E4022";
}

export function parsePinnedDiagnostics(raw) {
  const trimmed = raw.trim();
  if (!trimmed) {
    return [];
  }
  const json = JSON.parse(trimmed);
  return (json.diagnostics || []).map((d) => {
    const sp = (d.spans && d.spans[0]) || { file: "", line: 0, col_start: 0, col_end: 0 };
    return {
      severity: d.severity,
      code: d.code,
      category: d.category,
      message: d.message,
      file: String(sp.file || "").replace(/\\/g, "/"),
      line: sp.line,
      col_start: sp.col_start,
      col_end: sp.col_end,
    };
  });
}

export function fmtDiag(d) {
  const base = d.file ? `${path.posix.basename(d.file)}:` : "";
  return `${base}${d.code}@${d.line}:${d.col_start}-${d.col_end}`;
}

export function diagKey(d) {
  return `${d.code}@${d.line}:${d.col_start}-${d.col_end}`;
}

export function diagLineColKey(d) {
  return `${d.code}@${d.line}:${d.col_start}`;
}

export function diagFileLineColKey(d) {
  const base = d.file ? path.posix.basename(d.file) : "";
  return `${base}:${d.code}@${d.line}:${d.col_start}`;
}

// --- Results of programs and tests ---

export function normLf(s) {
  return String(s || "").replace(/\r\n/g, "\n");
}

export function isPureE4017(res) {
  if (res.code !== 1 || res.stdout) return false;
  if (/^internal compiler error:/m.test(res.stderr)) return false;
  const diags = parseAvoDiagnostics(res.stderr);
  const headers = [...res.stderr.matchAll(/^(?:error|warning)\[[EW]\d+\]:/gm)].length;
  return diags.length > 0 && headers === diags.length && diags.every((d) => d.severity === "error" && d.code === "E4017");
}

export function parseTestOutput(stdout) {
  const text = normLf(stdout);
  const tests = [];
  const lineRe = /^test "([^"]+)" \.\.\. (ok|FAILED)\b/gm;
  let m;
  while ((m = lineRe.exec(text)) !== null) {
    let name = m[1];
    const sep = name.lastIndexOf("::");
    if (sep >= 0) name = name.slice(sep + 2);
    tests.push({ name, status: m[2] });
  }
  const sumRe = /^test result:\s*(ok|FAILED)\.\s*(\d+)\s+passed;\s*(\d+)\s+failed\b/m;
  const sm = sumRe.exec(text);
  const summary = sm
    ? {
        ok: sm[1] === "ok",
        passed: Number.parseInt(sm[2], 10),
        failed: Number.parseInt(sm[3], 10),
      }
    : null;
  return { tests, summary };
}

export function compareTestCase(avoRes, refRes) {
  if (/^internal compiler error:/m.test(avoRes.stderr)) {
    return `avo internal compiler error: ${avoRes.stderr.trim().slice(0, 200)}`;
  }
  if (refRes.code === 124 || refRes.code >= 128) {
    return `pinned did not finish normally (exit=${refRes.code})`;
  }
  if (avoRes.code !== refRes.code) {
    return `exit mismatch: avo=${avoRes.code} pinned=${refRes.code} (${avoRes.stderr.trim().slice(0, 160).replace(/\s+/g, " ")})`;
  }
  const avoParsed = parseTestOutput(avoRes.stdout);
  const refParsed = parseTestOutput(refRes.stdout);
  if (!avoParsed.summary || !refParsed.summary) {
    return `missing test summary: avo=${JSON.stringify(avoParsed.summary)} pinned=${JSON.stringify(refParsed.summary)}`;
  }
  if (avoParsed.summary.passed !== refParsed.summary.passed || avoParsed.summary.failed !== refParsed.summary.failed) {
    return `count mismatch: avo=${avoParsed.summary.passed}p/${avoParsed.summary.failed}f pinned=${refParsed.summary.passed}p/${refParsed.summary.failed}f`;
  }
  const avoMap = new Map(avoParsed.tests.map((t) => [t.name, t.status]));
  const refMap = new Map(refParsed.tests.map((t) => [t.name, t.status]));
  if (avoMap.size !== refMap.size) {
    return `test count mismatch: avo=${avoMap.size} pinned=${refMap.size}`;
  }
  for (const [name, status] of refMap.entries()) {
    if (avoMap.get(name) !== status) {
      return `test "${name}" mismatch: avo=${avoMap.get(name) || "missing"} pinned=${status}`;
    }
  }
  return "";
}

// The interpreter shows the source line below a trap; a translated program knows only the position.
export function trapOf(stderr) {
  const lines = normLf(stderr).split("\n");
  const at = lines.findIndex((l) => l.startsWith("error"));
  if (at < 0) return "";
  return `${lines[at]}\n${(lines[at + 1] || "").trim().replace(/^(--> .*:\d+:\d+)-[\d:]+$/, "$1")}`;
}

export function differenceFromInterpreter(native, interp) {
  if (native.code !== interp.code) return `exit ${native.code}, interpreter ${interp.code}: ${native.stderr.slice(0, 300)}`;
  const a = normLf(native.stdout);
  const b = normLf(interp.stdout);
  if (a !== b) return `stdout ${JSON.stringify(a.slice(0, 200))}, interpreter ${JSON.stringify(b.slice(0, 200))}`;
  if (trapOf(native.stderr) !== trapOf(interp.stderr)) return `trap ${JSON.stringify(trapOf(native.stderr))}, interpreter ${JSON.stringify(trapOf(interp.stderr))}`;
  return "";
}

export function differenceFromPinned(native, pinned, isTest) {
  if (isTest) return compareTestCase(native, pinned);
  if (native.code !== pinned.code) return `exit ${native.code}, pinned ${pinned.code}: ${native.stderr.slice(0, 300)}`;
  return normLf(native.stdout) === normLf(pinned.stdout) ? "" : "stdout differs from pinned";
}

// The programs of tests/ffi that call C. `output` stands for programs that pinned avocet treats differently:
// - pins.avo: Avo hands a pinned buffer to a `mut` parameter, pinned avocet a copy that nothing pins
// - names.avo: only the wrappers of Avo can call `static inline` functions, which have no symbol
export function collectFfiPrograms() {
  const output = {
    "pins.avo": "11 5\n11 6 5\n1\n",
    "names.avo": "2 3 6\n5 -1 78 77 77\n42 -3 6 9 4\n42 6 6 30\n0 0 1 65 200 true | 4 9 2 65 200 true\n2 3 2\n409 9\n4 10 0 4\n",
  };
  return collectAvoFiles(path.join(repoRoot, "tests", "ffi")).flatMap((file) => {
    const text = readFileSync(file, "utf8");
    const isTest = /^test\s+"/m.test(text);
    if (file.includes(`${path.sep}errors${path.sep}`) || (!isTest && !/^fn\s+main\b/m.test(text))) return [];
    return [{ file, isTest, output: output[path.basename(file)] }];
  });
}

// --- Records of the environment ---

export const sha256 = (data) => createHash("sha256").update(data).digest("hex");

// One hash for the files of a folder that `chosen` accepts: of their names and contents, ordered by name. CRLF counts as
// LF by default, so a copy that git converted for Windows has the same hash.
export function hashOfFolder(dir, chosen, { normalizeLineEndings = true } = {}) {
  const files = readdirSync(dir, { recursive: true, withFileTypes: true })
    .filter((f) => f.isFile())
    .map((f) => path.relative(dir, path.join(f.parentPath, f.name)).replace(/\\/g, "/"))
    .filter(chosen)
    .sort();
  const rows = files.map((file) => {
    const bytes = readFileSync(path.join(dir, file));
    const data = normalizeLineEndings ? Buffer.from(bytes.toString("latin1").replace(/\r\n/g, "\n"), "latin1") : bytes;
    return `${file} ${sha256(data)}\n`;
  });
  return { hash: sha256(rows.join("")), count: files.length };
}

// The first line that a command printed, or "없음" if it did not run.
export const firstLine = (r) => (r.code === 0 && r.stdout.trim() ? r.stdout.trim().split("\n")[0].trim() : "없음");
