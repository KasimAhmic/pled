import headerPins from '../src/core/header_pins.json';
import { type Power, budget, checkPowerShape } from './power';
import { type Schedule, knownZone } from './schedule';

export const protocols = ['single', 'strip', 'rgb', 'rgbw', 'ws2812', 'sk6812', 'apa102'] as const;

export type Protocol = (typeof protocols)[number];

export const kinds = ['static', 'blink', 'fade', 'rainbow', 'chase', 'sequence'] as const;

export type Kind = (typeof kinds)[number];

export type Color = [number, number, number, number];

export interface Effect {
  kind: Kind;
  color: Color;
  target?: Color;
  period?: number;
  brightness?: number;
  trail?: number;
  steps?: Color[];
}

export interface Output {
  schedule?: Schedule;
  name?: string;
  protocol: Protocol;
  drive: 'digital' | 'pwm';
  pins: number[];
  order: string;
  count: number;
  copies: number;
  activeLow: boolean;
  effect: Effect;
}

export interface Region {
  output: number;
  first: number;
  count: number;
  individual: boolean;
  effect: Effect;
}

export interface Config {
  timeZone?: string;
  globalSchedule?: Schedule;
  version: 1;
  brightness: number;
  outputs: Output[];
  regions: Region[];
  power?: Power;
}

export interface Caps {
  scheduling?: boolean;
  version: number;
  maxOutputs: number;
  maxPixels: number;
  maxRegions: number;
  maxKeyframes: number;
  maxBytes: number;
  buses: number;
  reservedGpio: number;
  reservedPwm: number;
  headerPins: number[];
  saved: boolean;
}

export const offline: Caps = {
  scheduling: true,
  version: 1,
  maxOutputs: 8,
  maxPixels: 128,
  maxRegions: 32,
  maxKeyframes: 8,
  maxBytes: 16384,
  buses: 4,
  reservedGpio: 0,
  reservedPwm: 0,
  headerPins,
  saved: false,
};

export const empty = (): Config => ({ version: 1, brightness: 255, outputs: [], regions: [] });

export const digital = (protocol: Protocol) => ['ws2812', 'sk6812', 'apa102'].includes(protocol);

export function roles(protocol: Protocol): string[] {
  if (protocol === 'apa102') {
    return ['Data', 'Clock'];
  }

  if (digital(protocol)) {
    return ['Data'];
  }

  if (protocol === 'rgbw') {
    return ['Red', 'Green', 'Blue', 'White'];
  }

  if (protocol === 'rgb') {
    return ['Red', 'Green', 'Blue'];
  }

  return ['Intensity'];
}

export function check(ok: unknown, message: string): asserts ok {
  if (!ok) {
    throw new Error(message);
  }
}

function object(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

function fields(value: unknown, keys: string[]): asserts value is Record<string, unknown> {
  check(
    object(value) && Object.keys(value).every((key) => keys.includes(key)),
    'Unknown field or invalid object.',
  );
}

export function uint(value: unknown, min: number, max: number): value is number {
  return typeof value === 'number' && Number.isSafeInteger(value) && value >= min && value <= max;
}

function oneOf<Choice extends string>(values: readonly Choice[], value: unknown): value is Choice {
  return values.some((candidate) => candidate === value);
}

function color(value: unknown): value is Color {
  return Array.isArray(value) && value.length === 4 && value.every((channel) => uint(channel, 0, 255));
}

function effect(value: unknown, caps: Caps): asserts value is Effect {
  fields(value, ['kind', 'color', 'target', 'period', 'duration', 'repeats', 'brightness', 'trail', 'steps']);
  check(
    (oneOf(kinds, value.kind) || value.kind === 'legacy') && color(value.color),
    'Select an effect and four RGBW byte values.',
  );
  check(value.target === undefined || color(value.target), 'Invalid fade target.');
  check(value.period === undefined || uint(value.period, 1, 60000), 'Period must be 1–60000 ms.');
  check(value.duration === undefined || uint(value.duration, 0, 4294967295), 'Invalid duration.');
  check(value.repeats === undefined || uint(value.repeats, 0, 65535), 'Invalid repeat count.');

  for (const intensity of [value.trail, value.brightness]) {
    check(intensity === undefined || uint(intensity, 0, 255), 'Invalid intensity.');
  }

  check(
    value.kind === 'sequence'
      ? Array.isArray(value.steps) &&
          value.steps.length >= 1 &&
          value.steps.length <= caps.maxKeyframes &&
          value.steps.every(color)
      : value.steps === undefined,
    'Use 1-8 RGBW keyframes only for a sequence.',
  );
  delete value.repeats;
  delete value.duration;

  if (value.kind === 'static') {
    delete value.period;
  }

  if (value.kind === 'legacy') {
    Object.assign(value, { kind: 'chase', color: [16, 0, 0, 0], period: 300, trail: 128 });
  }
}

export function pinConflict(
  config: Config,
  caps: Caps,
  pin: number,
  drive: string,
  addressable: boolean,
  skipOutput: number,
  skipPin: number,
): string {
  if (!caps.headerPins[pin] || caps.reservedGpio & (1 << pin)) {
    return 'Reserved GPIO';
  }

  const pwm = !addressable && drive === 'pwm';

  if (pwm && caps.reservedPwm & (1 << (pin % 16))) {
    return 'Reserved PWM channel';
  }

  for (const [outputIndex, output] of config.outputs.entries()) {
    for (const [pinIndex, gpio] of output.pins.entries()) {
      if (outputIndex === skipOutput && pinIndex === skipPin) {
        continue;
      }

      if (gpio === pin) {
        return 'GPIO already assigned';
      }

      if (pwm && !digital(output.protocol) && output.drive === 'pwm' && gpio % 16 === pin % 16) {
        return 'PWM channel alias';
      }
    }
  }

  return '';
}

function checkSchedule(value: unknown, global: boolean, caps: Caps) {
  if (value === undefined) {
    return;
  }

  check(caps.scheduling, 'This firmware does not support power schedules.');
  fields(value, ['mode', 'onMinute', 'offMinute']);

  if (value.mode === 'daily') {
    check(
      uint(value.onMinute, 0, 1439) && uint(value.offMinute, 0, 1439) && value.onMinute !== value.offMinute,
      'Choose distinct start and end times.',
    );
  } else {
    check(
      (value.mode === 'on' || value.mode === 'off' || (global && value.mode === 'device')) &&
        Object.keys(value).length === 1,
      'Invalid power schedule.',
    );
  }
}

export function validate(value: unknown, caps: Caps): asserts value is Config {
  fields(value, ['version', 'brightness', 'outputs', 'regions', 'power', 'timeZone', 'globalSchedule']);
  check(
    value.timeZone === undefined ||
      (caps.scheduling && typeof value.timeZone === 'string' && knownZone(value.timeZone)),
    'Unknown installation timezone.',
  );
  checkSchedule(value.globalSchedule, true, caps);
  check(value.version === 1 && uint(value.brightness, 0, 255), 'Unsupported version or global brightness.');
  check(Array.isArray(value.outputs) && value.outputs.length <= caps.maxOutputs, 'Output limit exceeded.');
  check(Array.isArray(value.regions) && value.regions.length <= caps.maxRegions, 'Region limit exceeded.');
  let pixels = 0,
    buses = 0;
  const pins = new Set<number>(),
    pwm = new Set<number>();

  for (const output of value.outputs as unknown[]) {
    fields(output, [
      'name',
      'protocol',
      'drive',
      'pins',
      'order',
      'count',
      'copies',
      'activeLow',
      'effect',
      'schedule',
    ]);
    checkSchedule(output.schedule, false, caps);
    check(
      output.name === undefined ||
        (typeof output.name === 'string' && new TextEncoder().encode(output.name).length <= 48),
      'Name exceeds 48 bytes.',
    );
    check(oneOf(protocols, output.protocol), 'Unknown LED protocol.');
    const addressable = digital(output.protocol);
    check(
      (output.drive === 'digital' || output.drive === 'pwm') && typeof output.activeLow === 'boolean',
      'Invalid drive mode or polarity.',
    );
    check(
      !addressable || (output.drive === 'digital' && !output.activeLow),
      'Use normal digital signaling for addressable LEDs.',
    );
    check(
      uint(output.count, 1, addressable ? caps.maxPixels : 1) && uint(output.copies, 1, 255),
      'Invalid quantity.',
    );
    pixels += output.count;

    if (addressable) {
      ++buses;
    }

    check(pixels <= caps.maxPixels && buses <= caps.buses, 'Pixel or bus budget exceeded.');
    const letters = output.protocol === 'sk6812' ? 'BGRW' : addressable ? 'BGR' : '';
    check(
      typeof output.order === 'string' && [...output.order].sort().join('') === letters,
      'Invalid channel order.',
    );
    check(
      Array.isArray(output.pins) && output.pins.length === roles(output.protocol).length,
      'Assign every signal.',
    );

    for (const pin of output.pins) {
      check(
        uint(pin, 0, 28) && caps.headerPins[pin] && !(caps.reservedGpio & (1 << pin)) && !pins.has(pin),
        'GPIO unavailable or already used.',
      );
      pins.add(pin);

      if (!addressable && output.drive === 'pwm') {
        check(
          !pwm.has(pin % 16) && !(caps.reservedPwm & (1 << (pin % 16))),
          'PWM channel alias or reservation.',
        );
        pwm.add(pin % 16);
      }
    }

    effect(output.effect, caps);
  }

  const occupied = new Set<string>();

  for (const region of value.regions as unknown[]) {
    fields(region, ['output', 'first', 'count', 'individual', 'effect']);
    check(uint(region.output, 0, value.outputs.length - 1), 'Invalid region output.');
    const output: unknown = value.outputs[region.output];
    check(
      object(output) &&
        oneOf(protocols, output.protocol) &&
        digital(output.protocol) &&
        typeof output.count === 'number',
      'Regions require an addressable output.',
    );
    check(
      uint(region.first, 0, output.count - 1) &&
        uint(region.count, 1, output.count - region.first) &&
        typeof region.individual === 'boolean' &&
        (!region.individual || region.count === 1),
      'Invalid pixel range.',
    );

    for (let pixelIndex = region.first; pixelIndex < region.first + region.count; ++pixelIndex) {
      const key = [region.output, region.individual, pixelIndex].join('/');
      check(!occupied.has(key), 'Overlapping segments or pixel overrides.');
      occupied.add(key);
    }

    effect(region.effect, caps);
  }

  if (value.power !== undefined) {
    // Output and region shapes have been validated above.
    const validated = value as unknown as Config;
    checkPowerShape(value.power, validated);
    const [issue] = budget(validated, value.power).issues;
    check(!issue, issue ?? 'Invalid power budget.');
  }
}

export function parseConfig(text: string, caps: Caps): Config {
  check(new TextEncoder().encode(text).length <= caps.maxBytes, 'Request size exceeded.');
  // Inspect tokens before JSON.parse discards duplicate keys and normalizes numeric syntax.
  const stack: Array<Set<string> | null> = [];
  const regex = /"(?:\\.|[^"\\])*"|[{}[\]]|-?\d+(?:\.\d+)?(?:[eE][+-]?\d+)?|true|false|null/g;
  let nodes = 0,
    bytes = 0;
  const encoder = new TextEncoder();

  for (const token of text.matchAll(regex)) {
    const raw = token[0];

    if (raw === '}' || raw === ']') {
      stack.pop();
      continue;
    }

    if (raw.startsWith('"')) {
      const decoded: unknown = JSON.parse(raw);
      check(typeof decoded === 'string' && !/[\uD800-\uDFFF]/u.test(decoded), 'Invalid Unicode string.');
      const length = encoder.encode(decoded).length;
      bytes += length;
      const isKey = /^\s*:/.test(text.slice(token.index + raw.length));
      check(length <= (isKey ? 24 : 64) && bytes <= 8192, 'JSON string budget exceeded.');

      if (isKey) {
        const keys = stack.at(-1);
        check(keys && !keys.has(decoded), 'Duplicate or misplaced key.');
        keys.add(decoded);
        continue;
      }
    } else if (/^[-\d]/.test(raw)) {
      check(/^\d+$/.test(raw), 'Use unsigned integer literals.');
    }

    check(++nodes <= 1024, 'Too many configuration values.');

    if (raw === '{' || raw === '[') {
      stack.push(raw === '{' ? new Set() : null);
      check(stack.length <= 8, 'Configuration nesting exceeded.');
    }
  }

  const result: unknown = JSON.parse(text);
  validate(result, caps);

  return result;
}

export function capabilities(value: unknown): Caps {
  fields(value, Object.keys(offline));

  for (const key of [
    'maxOutputs',
    'maxPixels',
    'maxRegions',
    'maxKeyframes',
    'maxBytes',
    'buses',
    'reservedGpio',
    'reservedPwm',
  ]) {
    check(uint(value[key], 0, 0xffffffff), 'Invalid capabilities.');
  }

  check(
    value.version === 1 &&
      (value.scheduling === undefined || typeof value.scheduling === 'boolean') &&
      typeof value.saved === 'boolean' &&
      Array.isArray(value.headerPins) &&
      value.headerPins.length === 29 &&
      value.headerPins.every((pin) => uint(pin, 0, 40)),
    'Unexpected board capabilities.',
  );

  for (const key of ['maxOutputs', 'maxPixels', 'maxRegions', 'maxKeyframes', 'maxBytes', 'buses'] as const) {
    check(uint(value[key], 0, offline[key]), 'Device limit exceeds supported schema.');
  }

  // All fields of the version-one capabilities record were checked above.
  return value as unknown as Caps;
}
