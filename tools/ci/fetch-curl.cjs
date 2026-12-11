'use strict';

const assert = require('node:assert/strict');
const crypto = require('node:crypto');
const fs = require('node:fs');
const path = require('node:path');

function parseCurlSpec(source) {
  const text = fs.readFileSync(path.join(source, 'cmake', 'curl.cmake'), 'utf8');
  const version = /^set\(curl_version\s+([0-9]+(?:\.[0-9]+)*)\)\s*$/m.exec(text);
  const hash = /^set\(curl_hash\s+([0-9a-f]{64})\)\s*$/m.exec(text);
  assert(version, 'Failed to parse curl_version from cmake/curl.cmake');
  assert(hash, 'Failed to parse curl_hash from cmake/curl.cmake');
  return {
    version: version[1],
    hash: hash[1],
    url: `https://curl.se/download/curl-${version[1]}.tar.xz`,
  };
}

function sha256File(file) {
  const hash = crypto.createHash('sha256');
  hash.update(fs.readFileSync(file));
  return hash.digest('hex');
}

async function ensureCurlArchive(source, destination) {
  const spec = parseCurlSpec(source);
  if (fs.existsSync(destination)) {
    if (sha256File(destination) === spec.hash) return spec;
    fs.rmSync(destination, { force: true });
  }
  fs.mkdirSync(path.dirname(destination), { recursive: true });
  const response = await fetch(spec.url);
  assert(response.ok, `Failed to fetch ${spec.url}: HTTP ${response.status}`);
  const data = Buffer.from(await response.arrayBuffer());
  const actual = crypto.createHash('sha256').update(data).digest('hex');
  assert.equal(actual, spec.hash, `SHA256 mismatch for ${spec.url}`);
  const temp = `${destination}.${process.pid}.${crypto.randomBytes(6).toString('hex')}.tmp`;
  try {
    fs.writeFileSync(temp, data);
    fs.renameSync(temp, destination);
  } catch (error) {
    fs.rmSync(temp, { force: true });
    throw error;
  }
  return spec;
}

module.exports = { parseCurlSpec, ensureCurlArchive };

if (require.main === module) {
  const [source, destination] = process.argv.slice(2);
  assert(source && destination, 'usage: node tools/ci/fetch-curl.cjs <source-dir> <dest-file>');
  ensureCurlArchive(source, destination).catch(error => {
    console.error(error.stack || String(error));
    process.exit(1);
  });
}
