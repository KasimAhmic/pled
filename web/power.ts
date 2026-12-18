import { type Config, type Output, check, digital, roles, uint } from './schema';

export interface Load {
  rail: 'vbus' | '3v3' | 'external';
  mv: number;
  unitMa: number;
  unitsMilli: number;
  channels: number;
  bare: boolean;
  direct: boolean;
  supply?: number;
}

export interface Power {
  mode: 'usb' | 'shared' | 'dedicated';
  inputMv: number;
  inputMa: number;
  pathMa: number;
  externalMv: number;
  externalMa: number;
  externalPathMa: number;
  regulatorMa: number;
  reserveMa: number;
  efficiency: number;
  margin: number;
  loads: Load[];
  additional?: Array<{ mv: number; ma: number; pathMa: number }>;
}

function channelCount(output: Output) {
  if (output.protocol === 'sk6812' || output.protocol === 'rgbw') {
    return 4;
  }

  if (output.protocol === 'single' || output.protocol === 'strip') {
    return 1;
  }

  return 3;
}

export const defaultLoad = (output: Output): Load => ({
  rail: 'external',
  mv: 5000,
  unitMa: 20,
  unitsMilli: 1000 * output.count,
  channels: channelCount(output),
  bare: false,
  direct: false,
});

export const defaultPower = (outputs: Output[]): Power => ({
  mode: 'dedicated',
  inputMv: 5000,
  inputMa: 500,
  pathMa: 500,
  externalMv: 5000,
  externalMa: 2000,
  externalPathMa: 1500,
  regulatorMa: 250,
  reserveMa: 150,
  efficiency: 85,
  margin: 20,
  loads: outputs.map(defaultLoad),
});

export function checkPowerShape(value: unknown, config: Config): asserts value is Power {
  check(typeof value === 'object' && value !== null, 'Invalid power settings.');
  const keys = Object.keys(defaultPower([]));
  check(
    Object.keys(value).every((key) => key === 'additional' || keys.includes(key)) &&
      keys.every((key) => Object.hasOwn(value, key)),
    'Missing or unknown power field.',
  );
  const powerPlan = value as Record<string, unknown>;
  check(
    ['usb', 'shared', 'dedicated'].some((mode) => mode === powerPlan.mode),
    'Unknown power topology.',
  );

  for (const [key, max, min] of [
    ['inputMv', 5500, powerPlan.mode === 'shared' ? 1800 : 4500],
    ['inputMa', 50000, 1],
    ['pathMa', 50000, 1],
    ['externalMv', 48000, 1],
    ['externalMa', 50000, 1],
    ['externalPathMa', 50000, 1],
    ['regulatorMa', 299, 1],
    ['reserveMa', 1000, 100],
    ['efficiency', 100, 50],
    ['margin', 90, 10],
  ] as const) {
    check(uint(powerPlan[key], min, max), 'Out of range: ' + key);
  }

  if (powerPlan.additional !== undefined) {
    check(
      Array.isArray(powerPlan.additional) &&
        powerPlan.additional.length <= 3 &&
        (powerPlan.additional.length === 0 || powerPlan.mode === 'dedicated'),
      'Extra supplies require dedicated mode.',
    );

    for (const rail of powerPlan.additional as unknown[]) {
      check(
        typeof rail === 'object' &&
          rail !== null &&
          Object.keys(rail).length === 3 &&
          'mv' in rail &&
          uint(rail.mv, 1, 48000) &&
          'ma' in rail &&
          uint(rail.ma, 1, 50000) &&
          'pathMa' in rail &&
          uint(rail.pathMa, 1, 50000),
        'Invalid additional supply.',
      );
    }
  }

  check(
    Array.isArray(powerPlan.loads) && powerPlan.loads.length === config.outputs.length,
    'Each output needs one load.',
  );

  for (const candidateLoad of powerPlan.loads as unknown[]) {
    check(
      typeof candidateLoad === 'object' &&
        candidateLoad !== null &&
        Object.keys(candidateLoad).every((key) =>
          ['rail', 'mv', 'unitMa', 'unitsMilli', 'channels', 'bare', 'direct', 'supply'].includes(key),
        ),
      'Invalid power load.',
    );
    const load = candidateLoad as Record<string, unknown>;
    check(
      load.supply === undefined ||
        (uint(load.supply, 0, Array.isArray(powerPlan.additional) ? powerPlan.additional.length : 0) &&
          (!load.supply || load.rail === 'external')),
      'Unavailable supply.',
    );
    check(
      ['3v3', 'vbus', 'external'].some((rail) => load.rail === rail) &&
        typeof load.bare === 'boolean' &&
        typeof load.direct === 'boolean' &&
        uint(load.mv, 1, 48000) &&
        uint(load.unitMa, 1, 50000) &&
        uint(load.unitsMilli, 1, 1000000) &&
        uint(load.channels, 1, 4),
      'Invalid load rating.',
    );
  }
}

export function budget(config: Config, powerPlan: Power) {
  checkPowerShape(powerPlan, config);
  const issues: string[] = [];
  let regulated = 0,
    external = 0,
    vbus = 0,
    gpio = 0,
    estimatedMw = 0,
    maximumMw = 0;
  const branches = (powerPlan.additional ?? []).map(() => 0);

  config.outputs.forEach((output, outputIndex) => {
    const load = powerPlan.loads[outputIndex];

    if (!load) {
      return;
    }

    const current = ((load.unitMa * load.unitsMilli) / 1000) * load.channels * output.copies;
    const branch = load.supply ? powerPlan.additional?.[load.supply - 1] : undefined;
    const mv = branch
      ? branch.mv
      : load.rail === '3v3'
        ? 3300
        : load.rail === 'vbus' || powerPlan.mode === 'shared'
          ? powerPlan.inputMv
          : powerPlan.externalMv;

    if (load.rail === 'vbus') {
      vbus += current;
    }

    if (load.rail === '3v3') {
      regulated += current;
    }

    if (load.rail === 'external') {
      if (load.supply) {
        branches[load.supply - 1] = (branches[load.supply - 1] ?? 0) + current;
      } else {
        external += current;
      }
    }

    const label = (output.name || 'Output ' + (outputIndex + 1)) + ': ';

    if (
      (powerPlan.mode === 'usb' && load.rail === 'external') ||
      (powerPlan.mode === 'shared' && load.rail === 'vbus')
    ) {
      issues.push(label + 'rail unavailable in this topology.');
    }

    if (load.bare ? load.mv >= mv : load.mv !== mv) {
      issues.push(label + 'supply voltage is incompatible with the load.');
    }

    if (digital(output.protocol) && load.unitsMilli !== 1000 * output.count) {
      issues.push(label + 'pixel quantity differs from electrical quantity.');
    }

    if (load.direct) {
      gpio += current;

      if (
        digital(output.protocol) ||
        !load.bare ||
        load.rail !== '3v3' ||
        load.channels !== roles(output.protocol).length ||
        current / load.channels > 4
      ) {
        issues.push(label + 'direct GPIO requires a resistor-limited discrete load at ≤4 mA per pin.');
      }
    }

    maximumMw += (mv * current) / 1000;
    let ratio = 0;

    for (let pixelIndex = 0; pixelIndex < output.count; ++pixelIndex) {
      const region =
        config.regions.find(
          (region) => region.output === outputIndex && region.individual && region.first === pixelIndex,
        ) ??
        config.regions.find(
          (region) =>
            region.output === outputIndex &&
            pixelIndex >= region.first &&
            pixelIndex < region.first + region.count,
        );
      const effect = region?.effect ?? output.effect;
      // Static colors use their configured channel levels. Animated loads use peak intensity.
      const levels = effect.color.slice(0, channelCount(output));
      let fraction = 1;

      if (effect.kind === 'static') {
        // A combined rating gives no per-channel split. Use the brightest active channel.
        fraction =
          load.channels === levels.length
            ? levels.reduce((sum, level) => sum + level, 0) / (255 * levels.length)
            : Math.max(...levels) / 255;
      }

      ratio +=
        output.drive === 'digital' && !digital(output.protocol)
          ? fraction > 0 && (effect.brightness ?? 255) > 0 && config.brightness > 0
            ? 1
            : 0
          : (((fraction * (effect.brightness ?? 255)) / 255) * config.brightness) / 255;
    }

    estimatedMw += (((mv * current) / 1000) * ratio) / output.count;
  });

  const upstream =
    powerPlan.reserveMa + vbus + (regulated * 3300) / ((powerPlan.inputMv * powerPlan.efficiency) / 100);
  const source = upstream + (powerPlan.mode === 'shared' ? external : 0);
  const margin = (100 - powerPlan.margin) / 100;

  powerPlan.additional?.forEach((supply, supplyIndex) => {
    if ((branches[supplyIndex] ?? 0) > Math.min(supply.ma, supply.pathMa) * margin) {
      issues.push('Additional supply ' + (supplyIndex + 1) + ' exceeds its budget.');
    }
  });

  if (gpio > 32) {
    issues.push('Aggregate direct GPIO exceeds the 32 mA planning limit.');
  }

  if (regulated > powerPlan.regulatorMa * margin) {
    issues.push('3V3 regulator budget exceeded.');
  }

  if (
    upstream > powerPlan.pathMa * margin ||
    source > powerPlan.inputMa * margin ||
    (powerPlan.mode !== 'shared' && upstream > 500 * margin)
  ) {
    issues.push('Pico input or upstream supply budget exceeded.');
  }

  if (
    external > powerPlan.externalPathMa * margin ||
    (powerPlan.mode === 'dedicated' && external > powerPlan.externalMa * margin)
  ) {
    issues.push('External wiring or supply budget exceeded.');
  }

  return { issues, estimatedMw, maximumMw, branches, regulated, external, vbus, gpio, upstream, source };
}
