import { describe, expect, it, vi } from 'vitest';

import legacy from '../tests/fixtures/legacy.json';
import { budget, defaultPower } from './power';
import { preview } from './preview';
import { profiles } from './profiles';
import { offline, parseConfig, pinConflict } from './schema';
import { DeviceSession } from './session';

const fixture = () => parseConfig(JSON.stringify(legacy), offline);

describe('configuration', () => {
  it('round trips the firmware fixture and rejects invalid JSON', () => {
    expect(fixture().outputs[0]!.effect).toMatchObject({ kind: 'chase', color: [16, 0, 0, 0] });

    expect(parseConfig(JSON.stringify(fixture()), offline)).toEqual(fixture());
    expect(() =>
      parseConfig(JSON.stringify(legacy).replace('"version":1', '"version":1,"version":1'), offline),
    ).toThrow();
    expect(() => parseConfig(JSON.stringify(legacy).replace('"count":6', '"count":6.0'), offline)).toThrow();
    expect(() => parseConfig(JSON.stringify(legacy).replace('"GRBW"', '"GGBW"'), offline)).toThrow();
  });

  it('checks pins, regions and pixel precedence', () => {
    const config = fixture();
    expect(pinConflict(config, offline, 6, 'digital', true, -1, -1)).toMatch(/assigned/);

    config.regions.push({
      output: 0,
      first: 1,
      count: 2,
      individual: false,
      effect: { kind: 'static', color: [255, 0, 0, 0] },
    });

    config.regions.push({
      output: 0,
      first: 1,
      count: 1,
      individual: true,
      effect: { kind: 'static', color: [0, 255, 0, 0] },
    });

    expect(parseConfig(JSON.stringify(config), offline)).toEqual(config);
    expect(preview(config.regions[1]!.effect, 0, 0, 1, 128)).toEqual([0, 128, 0, 0]);
    config.regions[1]!.individual = false;
    expect(() => parseConfig(JSON.stringify(config), offline)).toThrow(/overlap/i);
  });
});

describe('power planning', () => {
  it('budgets blue-only pixels with a combined current rating on an independent supply', () => {
    const config = fixture();

    config.outputs[0]!.effect = { kind: 'static', color: [0, 0, 255, 0] };

    const powerPlan = defaultPower(config.outputs);
    powerPlan.additional = [{ mv: 5000, ma: 1000, pathMa: 100 }];

    Object.assign(powerPlan.loads[0]!, { channels: 1, unitMa: 60, supply: 1 });

    const estimate = budget(config, powerPlan);
    expect(estimate.branches).toEqual([360]);
    expect(estimate.estimatedMw).toBe(1800);
    expect(estimate.external).toBe(0);
    expect(estimate.issues.join()).toMatch(/Additional supply/);
  });

  it('counts shared loads once and rejects voltage and drive conflicts', () => {
    const config = fixture(),
      powerPlan = defaultPower(config.outputs);
    powerPlan.mode = 'shared';
    powerPlan.inputMa = 1000;
    const load = powerPlan.loads[0]!;
    load.unitMa = 20;
    load.channels = 4;
    const estimate = budget(config, powerPlan);
    expect(estimate.source).toBe(630);
    expect(estimate.maximumMw).toBe(2400);
    expect(estimate.issues).toEqual([]);
    powerPlan.pathMa = 100;
    expect(budget(config, powerPlan).issues.join()).toMatch(/budget/);
    load.direct = true;
    load.mv = 12000;
    expect(budget(config, powerPlan).issues.join()).toMatch(/voltage/);
    expect(budget(config, powerPlan).issues.join()).toMatch(/direct GPIO/);
    expect(profiles.length).toBeGreaterThanOrEqual(24);
  });
});

describe('Apply and Save', () => {
  it('preserves dirty edits and reports failed requests', async () => {
    const mock = vi.fn<typeof fetch>();
    const session = new DeviceSession(mock);
    mock.mockResolvedValueOnce(Response.json(offline)).mockResolvedValueOnce(Response.json(legacy));
    await session.connect();
    expect(session.dirty).toBe(false);
    session.draft.brightness = 32;
    await expect(session.save()).rejects.toThrow(/Apply/);

    mock.mockResolvedValueOnce(new Response('invalid', { status: 422 }));

    await expect(session.apply()).rejects.toThrow(/422/);
    expect(session.dirty).toBe(true);

    mock.mockResolvedValueOnce(Response.json({ status: 'applied' }));

    await session.apply();
    expect(session.dirty).toBe(false);
    expect(session.saved).toBe(false);

    mock.mockResolvedValueOnce(new Response('storage failed', { status: 503 }));

    await expect(session.save()).rejects.toThrow(/503/);
    expect(session.saved).toBe(false);

    mock.mockResolvedValueOnce(Response.json({ status: 'saved' }));

    await session.save();
    expect(session.saved).toBe(true);
    mock.mockRejectedValueOnce(new TypeError('disconnected'));
    await expect(session.connect()).rejects.toThrow();
    expect(session.connected).toBe(false);
  });
});
