// CI: checks ride records with Pulse Hub's own normalizeRecord, the code that stores them on the hub.
// Usage: node check-records.mjs <pulse-hub checkout> <record.json>...
import { readFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';
import { join } from 'node:path';
const [hub, ...files] = process.argv.slice(2);
const { normalizeRecord } = await import(pathToFileURL(join(hub, 'server', 'records.js')).href);
let bad = 0;
for (const f of files) {
  try {
    const n = normalizeRecord(JSON.parse(readFileSync(f, 'utf8')));
    const w = n.workout;
    console.log(f, 'OK', w.id, w.kind, w.person_id, w.duration_s, w.distance_m, w.hr_avg, n.samples.length, 'samples');
  } catch (e) { bad++; console.log(f, 'REFUSED', e.message, JSON.stringify(e.details ?? '')); }
}
process.exit(bad ? 1 : 0);
