// What check-site.mjs measures in a PNG, with no dependencies.
//
// luma: mean luminance, 0 (black) to 1 (white). Catches a capture whose pixels
// belong to the other theme: a *-dark.png that is mostly light, or a *-light.png
// that is mostly dark (Canary's theme not having switched before the shot).
//
// detail: how much is lost when the picture is made half as large and enlarged
// again: the largest difference that is not a rare speck, as a part of the
// picture's own contrast (0 to about 1). A capture has one-pixel edges, which do not survive that. A picture that was enlarged
// before it was saved has none, so nothing is lost: it is blurred, whatever its
// size in pixels says.
//
// Handles what the site ships: 8-bit RGB, RGBA, greyscale and greyscale+alpha,
// not interlaced. Anything else returns null and is left unjudged.
import { readFileSync } from "node:fs";
import { inflateSync } from "node:zlib";

const CHANNELS = { 0: 1, 2: 3, 4: 2, 6: 4 };

function read(file) {
  const buf = readFileSync(file);
  let width = 0, height = 0, depth = 0, type = 0, interlace = 0;
  const idat = [];
  for (let at = 8; at < buf.length; ) {
    const len = buf.readUInt32BE(at);
    const kind = buf.toString("latin1", at + 4, at + 8);
    const data = buf.subarray(at + 8, at + 8 + len);
    if (kind === "IHDR") {
      width = data.readUInt32BE(0); height = data.readUInt32BE(4);
      depth = data[8]; type = data[9]; interlace = data[12];
    } else if (kind === "IDAT") idat.push(data);
    else if (kind === "IEND") break;
    at += 12 + len;
  }
  const ch = CHANNELS[type];
  if (depth !== 8 || !ch || interlace) return null;

  const raw = inflateSync(Buffer.concat(idat));
  const stride = width * ch;
  const luma = new Float32Array(width * height), alpha = new Float32Array(width * height);
  let prev = Buffer.alloc(stride);
  for (let y = 0; y < height; y++) {
    const filter = raw[y * (stride + 1)];
    const line = Buffer.from(raw.subarray(y * (stride + 1) + 1, (y + 1) * (stride + 1)));
    for (let i = 0; i < stride; i++) {
      const a = i >= ch ? line[i - ch] : 0, b = prev[i], c = i >= ch ? prev[i - ch] : 0;
      let add = 0;
      if (filter === 1) add = a;
      else if (filter === 2) add = b;
      else if (filter === 3) add = (a + b) >> 1;
      else if (filter === 4) {
        const p = a + b - c, pa = Math.abs(p - a), pb = Math.abs(p - b), pc = Math.abs(p - c);
        add = pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
      }
      line[i] = (line[i] + add) & 255;
    }
    for (let x = 0; x < width; x++) {
      const p = x * ch;
      luma[y * width + x] = ch >= 3 ? 0.2126 * line[p] + 0.7152 * line[p + 1] + 0.0722 * line[p + 2] : line[p];
      alpha[y * width + x] = ch === 4 ? line[p + 3] / 255 : ch === 2 ? line[p + 1] / 255 : 1;
    }
    prev = line;
  }
  return { width, height, luma, alpha };
}

function mean({ luma, alpha }) {
  let sum = 0, weight = 0;
  // Every fourth pixel is plenty for a mean.
  for (let i = 0; i < luma.length; i += 4) { sum += (luma[i] / 255) * alpha[i]; weight += alpha[i]; }
  return weight ? sum / weight : null;
}

function detail({ width, height, luma, alpha }) {
  const w = width >> 1, h = height >> 1;
  const small = new Float32Array(w * h);
  for (let y = 0; y < h; y++)
    for (let x = 0; x < w; x++) {
      const i = 2 * y * width + 2 * x;
      small[y * w + x] = (luma[i] + luma[i + 1] + luma[i + width] + luma[i + width + 1]) / 4;
    }
  const lost = new Uint32Array(256);
  let darkest = 255, lightest = 0;
  let n = 0;
  for (let y = 1; y < 2 * h - 1; y++)
    for (let x = 1; x < 2 * w - 1; x++) {
      const i = y * width + x;
      if (alpha[i] < 1) continue;
      // The four small pixels around this one; the near one counts three times each way.
      const nx = x >> 1, ny = y >> 1;
      const fx = Math.min(w - 1, Math.max(0, nx + (x & 1 ? 1 : -1))), fy = Math.min(h - 1, Math.max(0, ny + (y & 1 ? 1 : -1)));
      const up = (9 * small[ny * w + nx] + 3 * small[ny * w + fx] + 3 * small[fy * w + nx] + small[fy * w + fx]) / 16;
      if (luma[i] < darkest) darkest = luma[i];
      if (luma[i] > lightest) lightest = luma[i];
      lost[Math.min(255, Math.round(Math.abs(luma[i] - up)))]++;
      n++;
    }
  // The 40th largest: a handful of odd pixels does not make a picture sharp.
  let left = Math.min(40, n);
  for (let v = 255; v > 0; v--) { left -= lost[v]; if (left <= 0) return v / Math.max(1, lightest - darkest); }
  return lightest - darkest < 2 ? null : 0;
}

export function measure(file) {
  const png = read(file);
  return png && { width: png.width, height: png.height, luma: mean(png), detail: detail(png) };
}
