import database from '../external/tzdb/zones.json';

export type Schedule =
  { mode: 'device' | 'on' | 'off' } | { mode: 'daily'; onMinute: number; offMinute: number };

// The generated indices and rows are shared with the firmware.
const zones: Record<string, number[]> = database.zones;
export const timeZones = Object.keys(zones);
export const knownZone = (name: string) => Object.hasOwn(zones, name);

export function localMinute(name: string, timestamp: number) {
  if (!knownZone(name) || !Number.isFinite(timestamp) || timestamp < 0) {
    return undefined;
  }

  const [first, count, tail] = zones[name]!;
  let low = first!;
  let high = low + count!;
  const seconds = Math.floor(timestamp / 1000);
  let offset: number;

  if (seconds <= database.starts[high - 1]!) {
    while (low < high) {
      const middle = Math.floor((low + high) / 2);

      if (database.starts[middle]! <= seconds) {
        low = middle + 1;
      } else {
        high = middle;
      }
    }

    offset = database.offsets[low - 1]!;
  } else {
    const rule = database.tails[tail!]!;
    offset = rule[0]!;

    if (offset !== rule[1]) {
      const year = new Date(timestamp).getUTCFullYear();
      const january = Date.UTC(year, 0, 1);
      const leap = new Date(Date.UTC(year, 1, 29)).getUTCDate() === 29;
      const shape = new Date(january).getUTCDay() + (leap ? 7 : 0);
      const begin = rule[2 + shape * 2]!;
      const end = rule[3 + shape * 2]!;
      const elapsed = seconds - january / 1000;

      if (begin < end ? begin <= elapsed && elapsed < end : elapsed >= begin || elapsed < end) {
        offset = rule[1]!;
      }
    }
  }

  return Math.floor(((((seconds + offset) % 86400) + 86400) % 86400) / 60);
}

export function enabled(
  global: Schedule | undefined,
  output: Schedule | undefined,
  minute: number | undefined,
) {
  const policy = !global || global.mode === 'device' ? output : global;

  if (!policy || policy.mode !== 'daily') {
    return !policy || policy.mode === 'on';
  }

  return (
    minute !== undefined &&
    (policy.onMinute < policy.offMinute
      ? policy.onMinute <= minute && minute < policy.offMinute
      : minute >= policy.onMinute || minute < policy.offMinute)
  );
}
