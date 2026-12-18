import { expect, it } from 'vitest';

import scheduled from '../tests/fixtures/scheduled.json';
import { enabled, knownZone, localMinute } from './schedule';
import { offline, parseConfig } from './schema';

it('uses installation time across gaps, repeated hours, leap days and fractional offsets', () => {
  for (const [zone, utc, minute] of [
    ['America/New_York', '2026-03-08T06:59Z', 119],
    ['America/New_York', '2026-03-08T07:00Z', 180],
    ['America/New_York', '2026-11-01T05:30Z', 90],
    ['America/New_York', '2026-11-01T06:30Z', 90],
    ['Australia/Lord_Howe', '2026-10-03T15:30Z', 150],
    ['Asia/Kathmandu', '2028-02-29T18:15Z', 0],
    ['US/Eastern', '2500-07-01T00:00Z', 1200],
    ['Pacific/Apia', '2011-12-30T10:00Z', 0],
  ] as const) {
    expect(localMinute(zone, Date.parse(utc))).toBe(minute);
  }

  expect(knownZone('__proto__')).toBe(false);
});

it('round trips the firmware fixture and rejects invalid schedule imports', () => {
  expect(parseConfig(JSON.stringify(scheduled), offline)).toEqual(scheduled);
  const decode = (patch: object) => parseConfig(JSON.stringify({ ...scheduled, ...patch }), offline);
  expect(() => decode({ timeZone: '__proto__' })).toThrow();
  expect(() => decode({ globalSchedule: { mode: 'on', onMinute: 0 } })).toThrow();
  expect(() => decode({ globalSchedule: { mode: 'daily', onMinute: 1440, offMinute: 0 } })).toThrow();
  expect(() => decode({ outputs: [{ ...scheduled.outputs[0], schedule: { mode: 'device' } }] })).toThrow();
  expect(() => parseConfig(JSON.stringify(scheduled), { ...offline, scheduling: false })).toThrow();
});

it('applies global precedence and excludes the ending minute', () => {
  const night = { mode: 'daily', onMinute: 1200, offMinute: 0 } as const;
  expect(enabled(night, { mode: 'off' }, 1200)).toBe(true);
  expect(enabled(night, { mode: 'on' }, 0)).toBe(false);
  expect(enabled(undefined, night, undefined)).toBe(false);
});
