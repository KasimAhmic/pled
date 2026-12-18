import { type Power, budget, defaultLoad, defaultPower } from './power';
import { preview } from './preview';
import { profiles } from './profiles';
import { type Schedule, enabled, knownZone, localMinute, timeZones } from './schedule';
import {
  type Color,
  type Config,
  type Effect,
  type Output,
  type Protocol,
  type Region,
  check,
  digital,
  kinds,
  parseConfig,
  pinConflict,
  protocols,
  roles,
} from './schema';
import { DeviceSession } from './session';

const device = new DeviceSession();

let selected = 0,
  regionIndex = -1,
  showPower = false,
  epoch = performance.now(),
  error = '';

const el = (id: string) => {
  const element = document.getElementById(id);
  check(element, 'Missing element ' + id);

  return element;
};

function node<Tag extends keyof HTMLElementTagNameMap>(tag: Tag, text = ''): HTMLElementTagNameMap[Tag] {
  const result = document.createElement(tag);
  result.textContent = text;

  return result;
}

function attempt(action: () => void) {
  try {
    error = '';
    action();
  } catch (caughtError) {
    console.error(caughtError);
    error = caughtError instanceof Error ? caughtError.message : String(caughtError);
  }

  draw();
}

function button(parent: HTMLElement, label: string, action: () => void) {
  const control = node('button', label);
  control.onclick = () => attempt(action);
  parent.append(control);

  return control;
}

function field(parent: HTMLElement, label: string, control: HTMLElement) {
  const wrap = node('label', label);
  wrap.append(control);
  parent.append(wrap);
}

function number(
  parent: HTMLElement,
  label: string,
  value: number,
  min: number,
  max: number,
  onChange: (value: number) => void,
  step = 1,
) {
  const input = node('input');
  input.type = 'number';
  input.min = String(min);
  input.max = String(max);
  input.step = String(step);
  input.value = String(value);

  input.onchange = () =>
    attempt(() => {
      check(input.checkValidity() && Number.isFinite(input.valueAsNumber), 'Check ' + label);
      onChange(input.valueAsNumber);
    });

  field(parent, label, input);
}

function choice<Value extends string>(
  parent: HTMLElement,
  label: string,
  value: Value,
  values: readonly Value[],
  onChange: (option: Value) => void,
  labels?: Partial<Record<Value, string>>,
) {
  const select = node('select');

  for (const item of values) {
    const opt = node('option', labels?.[item] ?? item);
    opt.value = item;
    select.append(opt);
  }

  select.value = value;

  select.onchange = () =>
    attempt(() => {
      const item = values.find((candidate) => candidate === select.value);

      if (item !== undefined) {
        onChange(item);
      }
    });

  field(parent, label, select);
}

function toggle(parent: HTMLElement, label: string, checked: boolean, onChange: (checked: boolean) => void) {
  const input = node('input');
  input.type = 'checkbox';
  input.checked = checked;
  input.onchange = () => attempt(() => onChange(input.checked));
  field(parent, label, input);
}

function group(parent: HTMLElement) {
  const div = node('div');
  div.className = 'console-fields';
  parent.append(div);

  return div;
}

function status() {
  const state = [
    device.connected ? 'Connected' : 'Disconnected',
    device.dirty ? 'Unapplied edits' : device.saved ? 'Saved' : 'Applied',
  ];
  const out = el('status');
  out.textContent = state.join(' · ') + ' — ' + (error || device.message);
  out.className = error ? 'status bad' : 'status';

  for (const id of ['apply', 'save', 'connect', 'import']) {
    const actionButton = el(id);

    if (actionButton instanceof HTMLButtonElement) {
      actionButton.disabled =
        device.busy ||
        (id === 'apply' && !device.connected) ||
        (id === 'save' && (!device.connected || device.dirty));
    }
  }
}

function changed() {
  epoch = performance.now();
  device.message = 'Preview updated';
}

function mutate(action: () => void) {
  action();
  changed();
}

function ensurePower(): Power {
  return (device.draft.power ??= defaultPower(device.draft.outputs));
}

function nextOutputName() {
  let outputNumber = 1;

  while (device.draft.outputs.some((output) => output.name === 'Output ' + outputNumber)) {
    ++outputNumber;
  }

  return 'Output ' + outputNumber;
}

function makeOutput(protocol: Protocol): Output {
  return {
    protocol,
    name: nextOutputName(),
    drive: digital(protocol) ? 'digital' : 'pwm',
    pins: [],
    order:
      protocol === 'sk6812' ? 'GRBW' : protocol === 'apa102' ? 'BGR' : protocol === 'ws2812' ? 'GRB' : '',
    count: 1,
    copies: 1,
    activeLow: false,
    effect: { kind: 'static', color: [32, 0, 0, 0] },
  };
}

function assignPins(config: Config, output: Output, index: number) {
  const assigned: number[] = [];

  for (let role = 0; role < roles(output.protocol).length; ++role) {
    const gpio = device.caps.headerPins.findIndex(
      (physical, gpio) =>
        physical !== 0 &&
        !assigned.includes(gpio) &&
        (output.drive !== 'pwm' || !assigned.some((assignedPin) => assignedPin % 16 === gpio % 16)) &&
        !pinConflict(
          { ...config, outputs: config.outputs.filter((_output, outputIndex) => outputIndex !== index) },
          device.caps,
          gpio,
          output.drive,
          digital(output.protocol),
          -1,
          -1,
        ),
    );
    check(gpio >= 0, 'No compatible GPIO is available.');
    assigned.push(gpio);
  }

  output.pins = assigned;
}

function add(output: Output, duplicate = false) {
  const cfg = device.draft;
  check(cfg.outputs.length < device.caps.maxOutputs, 'Maximum outputs reached.');
  const source = selected;
  const copied = duplicate
    ? cfg.regions
        .filter((region) => region.output === source)
        .map((region) => ({ ...structuredClone(region), output: cfg.outputs.length }))
    : [];
  check(
    cfg.regions.length + copied.length <= device.caps.maxRegions,
    'Too many pixel overrides to duplicate.',
  );
  assignPins(cfg, output, -1);
  check(
    cfg.outputs.reduce((pixelTotal, item) => pixelTotal + item.count, output.count) <= device.caps.maxPixels,
    'Pixel budget exceeded.',
  );

  if (digital(output.protocol)) {
    check(
      cfg.outputs.filter((item) => digital(item.protocol)).length < device.caps.buses,
      'Bus budget exhausted.',
    );
  }

  const power = ensurePower();
  const sourceLoad = power.loads[source];
  power.loads.push(duplicate && sourceLoad ? structuredClone(sourceLoad) : defaultLoad(output));
  selected = cfg.outputs.length;
  cfg.outputs.push(output);
  cfg.regions.push(...copied);
  regionIndex = -1;
  changed();
}

function removeOutput() {
  const config = device.draft;
  config.outputs.splice(selected, 1);
  config.power?.loads.splice(selected, 1);
  config.regions = config.regions.filter((region) => region.output !== selected);

  config.regions.forEach((region) => {
    if (region.output > selected) {
      --region.output;
    }
  });

  selected = Math.max(0, selected - 1);
  regionIndex = -1;
  changed();
}

function setRegion(first: number, count: number, individual: boolean) {
  const config = device.draft,
    output = config.outputs[selected];

  if (!output) {
    return;
  }

  const existing = config.regions.findIndex(
    (region) => region.output === selected && region.first === first && region.individual === individual,
  );

  if (existing >= 0) {
    regionIndex = existing;

    return;
  }

  check(config.regions.length < device.caps.maxRegions, 'Region limit reached.');
  check(first + count <= output.count && count > 0, 'Segment exceeds pixel count.');
  const base = config.regions.find(
    (region) =>
      !region.individual &&
      region.output === selected &&
      region.first <= first &&
      first < region.first + region.count,
  );

  const newRegion: Region = {
    output: selected,
    first,
    count,
    individual,
    effect: structuredClone(base?.effect ?? output.effect),
  };

  check(
    !config.regions.some(
      (otherRegion) =>
        otherRegion.output === selected &&
        otherRegion.individual === individual &&
        first < otherRegion.first + otherRegion.count &&
        otherRegion.first < first + count,
    ),
    'Segments overlap.',
  );
  regionIndex = config.regions.length;
  config.regions.push(newRegion);
  changed();
}

function scheduleEditor(parent: HTMLElement, output?: Output) {
  if (!device.caps.scheduling) {
    return;
  }

  const block = node('fieldset');
  block.className = 'schedule-card';
  block.append(node('legend', output ? 'Output power schedule' : 'Global power schedule'));
  parent.append(block);
  const fields = group(block);
  const policy = output ? output.schedule : device.draft.globalSchedule;
  const commit = (next: Schedule) => {
    if (output) {
      output.schedule = next;
    } else {
      device.draft.globalSchedule = next;
    }

    changed();
  };

  if (!output) {
    choice(fields, 'Installation timezone', device.draft.timeZone ?? 'UTC', timeZones, (zone) => {
      device.draft.timeZone = zone;
      changed();
    });

    const browserZone = Intl.DateTimeFormat().resolvedOptions().timeZone;

    if (knownZone(browserZone) && browserZone !== (device.draft.timeZone ?? 'UTC')) {
      button(block, 'Use browser timezone · ' + browserZone, () => {
        device.draft.timeZone = browserZone;
        changed();
      });
    }
  }

  const modes: Schedule['mode'][] = output ? ['on', 'off', 'daily'] : ['device', 'on', 'off', 'daily'];
  choice(
    fields,
    output ? 'Output policy' : 'Global policy',
    policy?.mode ?? (output ? 'on' : 'device'),
    modes,
    (mode) => {
      if (mode === 'daily' && !device.draft.timeZone) {
        device.draft.timeZone = 'UTC';
      }

      commit(mode === 'daily' ? { mode, onMinute: 1200, offMinute: 0 } : { mode });
    },
    { device: 'Use output schedules', on: 'Always on', off: 'Always off', daily: 'Daily window' },
  );

  if (policy?.mode === 'daily') {
    for (const [key, label] of [
      ['onMinute', 'Turn on at'],
      ['offMinute', 'Turn off at'],
    ] as const) {
      const input = node('input');
      input.type = 'time';
      input.value = [Math.floor(policy[key] / 60), policy[key] % 60]
        .map((part) => String(part).padStart(2, '0'))
        .join(':');
      input.onchange = () =>
        attempt(() => {
          check(/^\d{2}:\d{2}$/.test(input.value), 'Enter a time in hours and minutes.');
          const minute = Number(input.value.slice(0, 2)) * 60 + Number(input.value.slice(3));
          check(
            minute < 1440 && minute !== policy[key === 'onMinute' ? 'offMinute' : 'onMinute'],
            'Choose different on and off times.',
          );
          commit({ ...policy, [key]: minute });
        });
      field(fields, label, input);
    }

    block.append(
      node('small', 'Times follow the installation clock. An earlier off time ends the window the next day.'),
    );
  }

  if (output && device.draft.globalSchedule && device.draft.globalSchedule.mode !== 'device') {
    block.append(node('small', 'The global policy currently controls this output.'));
  }
}

function drawRack() {
  const root = el('rack');
  root.replaceChildren();

  for (const [outputIndex, output] of device.draft.outputs.entries()) {
    button(root, (outputIndex === selected ? '● ' : '') + (output.name || output.protocol), () => {
      selected = outputIndex;
      regionIndex = -1;
    });
  }

  const fields = group(root);
  let next: Protocol = 'ws2812';
  // This chooser changes only the pending selection, before the Add button is pressed.
  const protocolSelect = node('select');

  for (const protocol of protocols) {
    protocolSelect.append(node('option', protocol));
  }

  protocolSelect.value = next;

  protocolSelect.onchange = () => {
    next = protocols.find((protocol) => protocol === protocolSelect.value) ?? 'ws2812';
  };

  field(fields, 'Output type', protocolSelect);
  button(root, 'Add output', () => add(makeOutput(next)));
  number(fields, 'Global brightness', device.draft.brightness, 0, 255, (brightness) =>
    mutate(() => {
      device.draft.brightness = brightness;
    }),
  );
  scheduleEditor(root);
}

function colorFields(parent: HTMLElement, label: string, color: Color, white: boolean, commit = () => {}) {
  const picker = node('input');
  picker.type = 'color';
  picker.value =
    '#' +
    color
      .slice(0, 3)
      .map((channelValue) => channelValue.toString(16).padStart(2, '0'))
      .join('');
  picker.onchange = () =>
    attempt(() =>
      mutate(() => {
        for (const channelIndex of [0, 1, 2] as const) {
          color[channelIndex] = Number.parseInt(
            picker.value.slice(1 + 2 * channelIndex, 3 + 2 * channelIndex),
            16,
          );
        }

        commit();
      }),
    );
  const card = node('fieldset');
  card.className = 'color-card';
  card.append(node('legend', label));
  parent.append(card);
  const controls = group(card);
  picker.style.backgroundColor = picker.value;
  field(controls, 'RGB', picker);

  if (white) {
    number(controls, 'White (0–255)', color[3], 0, 255, (intensity) =>
      mutate(() => {
        color[3] = intensity;
        commit();
      }),
    );
  }
}

function effectEditor(root: HTMLElement, effect: Effect, output: Output) {
  const white = ['rgbw', 'sk6812'].includes(output.protocol);
  const fields = group(root);
  choice(fields, 'Effect', effect.kind, kinds, (kind) =>
    mutate(() => {
      if (effect.kind === 'sequence' && effect.steps?.[0]) {
        effect.color = [...effect.steps[0]];
      }

      effect.kind = kind;

      if (kind === 'static') {
        delete effect.period;
      }

      if (kind !== 'fade') {
        delete effect.target;
      }

      if (kind !== 'chase') {
        delete effect.trail;
      }

      if (kind === 'sequence') {
        effect.steps ??= [structuredClone(effect.color)];
      } else {
        delete effect.steps;
      }

      if (kind === 'fade') {
        effect.target ??= [0, 0, 0, 0];
      }
    }),
  );
  number(fields, 'Brightness', effect.brightness ?? 255, 0, 255, (brightness) =>
    mutate(() => {
      effect.brightness = brightness;
    }),
  );

  if (effect.kind !== 'static') {
    number(fields, 'Period (ms)', effect.period ?? 1000, 1, 60000, (period) =>
      mutate(() => {
        effect.period = period;
      }),
    );
  }

  if (effect.kind === 'chase') {
    number(fields, 'Trail intensity', effect.trail ?? 128, 0, 255, (trail) =>
      mutate(() => {
        effect.trail = trail;
      }),
    );
  }

  if (effect.kind === 'sequence' && effect.steps) {
    effect.steps.forEach((step, keyframeIndex) =>
      colorFields(root, 'Color ' + (keyframeIndex + 1), step, white, () => {
        if (keyframeIndex === 0) {
          effect.color = [...step];
        }
      }),
    );

    button(root, 'Add keyframe', () => {
      check(effect.steps && effect.steps.length < device.caps.maxKeyframes, 'Keyframe limit reached.');
      effect.steps.push([...(effect.steps.at(-1) ?? effect.color)]);
      changed();
    });

    button(root, 'Remove last keyframe', () => {
      check(effect.steps && effect.steps.length > 1, 'Keep at least one keyframe.');
      effect.steps.pop();
      changed();
    });
  } else if (effect.kind !== 'rainbow') {
    colorFields(root, 'Color 1', effect.color, white);

    if (effect.kind === 'fade') {
      const target = effect.target ?? [0, 0, 0, 0];

      colorFields(root, 'Color 2', target, white, () => {
        effect.target = target;
      });
    }
  }
}

function drawEditor() {
  const root = el('editor'),
    output = device.draft.outputs[selected];
  root.replaceChildren();

  if (!output) {
    root.append(node('h2', 'No outputs configured'));

    return;
  }

  root.append(node('h2', output.name || output.protocol));
  button(root, 'Duplicate', () =>
    add({ ...structuredClone(output), name: (output.name || output.protocol) + ' copy' }, true),
  );
  button(root, 'Remove', removeOutput);
  const fields = group(root),
    name = node('input');
  name.value = output.name ?? '';
  name.maxLength = 48;

  const rename = () => {
    if (new TextEncoder().encode(name.value).length > 48) {
      name.setCustomValidity('Use at most 48 UTF-8 bytes.');
      name.reportValidity();

      return;
    }

    name.setCustomValidity('');
    output.name = name.value;
    const heading = root.querySelector('h2');

    if (heading) {
      heading.textContent = output.name || output.protocol;
    }

    const rackItem = el('rack').querySelectorAll('button')[selected];

    if (rackItem) {
      rackItem.textContent = '● ' + (output.name || output.protocol);
    }

    changed();
    drawBoard();
    status();
  };

  name.oninput = rename;

  name.onchange = () => {
    if (name.value !== output.name) {
      rename();
    }
  };

  name.onblur = () => {
    name.value = output.name ?? '';
    name.setCustomValidity('');
  };

  field(fields, 'Output name', name);

  choice(fields, 'Protocol', output.protocol, protocols, (protocol) => {
    const next = makeOutput(protocol);
    assignPins(device.draft, next, selected);
    if (output.schedule) {
      next.schedule = output.schedule;
    }

    next.name = output.name ?? protocol;
    device.draft.outputs[selected] = next;
    device.draft.regions = device.draft.regions.filter((region) => region.output !== selected);
    regionIndex = -1;
    ensurePower().loads[selected] = defaultLoad(next);
    changed();
  });

  if (!digital(output.protocol)) {
    choice(fields, 'Drive', output.drive, ['pwm', 'digital'], (drive) =>
      mutate(() => {
        output.drive = drive;
      }),
    );
    toggle(fields, 'Active low', output.activeLow, (activeLow) =>
      mutate(() => {
        output.activeLow = activeLow;
      }),
    );
  } else {
    const order = node('input');
    order.value = output.order;
    order.maxLength = 4;
    order.onchange = () =>
      attempt(() =>
        mutate(() => {
          output.order = order.value;
        }),
      );
    field(fields, 'Channel order', order);

    number(fields, 'Logical pixels', output.count, 1, device.caps.maxPixels, (pixelCount) => {
      check(
        !device.draft.regions.some(
          (region) => region.output === selected && region.first + region.count > pixelCount,
        ),
        'Remove out-of-range regions before reducing the strip.',
      );
      output.count = pixelCount;
      const load = ensurePower().loads[selected];

      if (load) {
        load.unitsMilli = pixelCount * 1000;
      }

      changed();
    });
  }

  number(fields, 'Parallel copies', output.copies, 1, 255, (copies) =>
    mutate(() => {
      output.copies = copies;
    }),
  );

  roles(output.protocol).forEach((role, roleIndex) => {
    const pinSelect = node('select');

    device.caps.headerPins.forEach((physical, gpio) => {
      if (!physical) {
        return;
      }

      const reason = pinConflict(
        device.draft,
        device.caps,
        gpio,
        output.drive,
        digital(output.protocol),
        selected,
        roleIndex,
      );
      const option = node('option', 'GP' + gpio + ' · pin ' + physical + (reason ? ' · ' + reason : ''));
      option.value = String(gpio);
      option.disabled = Boolean(reason);
      pinSelect.append(option);
    });

    pinSelect.value = String(output.pins[roleIndex]);
    pinSelect.onchange = () =>
      attempt(() =>
        mutate(() => {
          output.pins[roleIndex] = Number(pinSelect.value);
        }),
      );
    field(fields, role, pinSelect);
  });

  const strip = node('div');
  strip.id = 'preview';
  root.append(strip);

  for (let pixelIndex = 0; pixelIndex < output.count; ++pixelIndex) {
    const pixelButton = button(strip, String(pixelIndex), () => {
      if (digital(output.protocol)) {
        setRegion(pixelIndex, 1, true);
      }
    });

    pixelButton.title = 'Pixel ' + pixelIndex;
    const current = device.draft.regions[regionIndex];
    pixelButton.setAttribute(
      'aria-pressed',
      String((current?.individual && current.first === pixelIndex) || false),
    );
  }

  const selectedRegion = device.draft.regions[regionIndex];
  scheduleEditor(root, output);
  root.append(node('h3', 'Effect assignment'));

  if (digital(output.protocol)) {
    const scopes = node('div');
    scopes.className = 'scope-list';
    root.append(scopes);

    const scope = (label: string, index: number) => {
      const item = button(scopes, label, () => {
        regionIndex = index;
      });

      item.setAttribute('aria-pressed', String(index === regionIndex));

      return item;
    };

    scope('Whole output', -1);
    const segments = device.draft.regions.filter(
      (region) => region.output === selected && !region.individual,
    );

    const rangeLabel = (region: Region) =>
      'Segment ' +
      (segments.indexOf(region) + 1) +
      ' · ' +
      region.first +
      '–' +
      (region.first + region.count - 1);

    let activeButton: HTMLButtonElement | undefined;

    device.draft.regions.forEach((region, index) => {
      if (region.output !== selected) {
        return;
      }

      const item = scope(region.individual ? 'Pixel ' + region.first : rangeLabel(region), index);

      if (region === selectedRegion) {
        activeButton = item;
      }
    });

    const freePixel = () =>
      Array.from({ length: output.count }, (_unused, pixelIndex) => pixelIndex).find((pixelIndex) =>
        segments.every(
          (segment) => pixelIndex < segment.first || pixelIndex >= segment.first + segment.count,
        ),
      );

    const addSegment = button(root, 'Add segment', () => {
      const first = freePixel();
      check(first !== undefined, 'Shorten a segment to free a pixel.');
      setRegion(first, 1, false);
    });

    const updateAvailability = () => {
      addSegment.disabled =
        freePixel() === undefined || device.draft.regions.length >= device.caps.maxRegions;
      addSegment.title = addSegment.disabled
        ? 'A new segment needs a free pixel and an available region.'
        : '';
    };

    updateAvailability();

    if (selectedRegion && !selectedRegion.individual) {
      const fields = group(root);

      for (const [key, label, min, max] of [
        ['first', 'First pixel', 0, output.count - 1],
        ['count', 'Segment length', 1, output.count],
      ] as const) {
        const input = node('input');
        input.type = 'number';
        input.min = String(min);
        input.max = String(max);
        input.value = String(selectedRegion[key]);

        input.onchange = () => {
          const value = input.valueAsNumber;
          const first = key === 'first' ? value : selectedRegion.first;
          const count = key === 'count' ? value : selectedRegion.count;

          if (
            !Number.isInteger(value) ||
            first < 0 ||
            count < 1 ||
            first + count > output.count ||
            segments.some(
              (segment) =>
                segment !== selectedRegion &&
                first < segment.first + segment.count &&
                segment.first < first + count,
            )
          ) {
            error = 'Keep the segment inside this output and clear of other segments.';
            input.value = String(selectedRegion[key]);
          } else {
            error = '';
            selectedRegion[key] = value;

            if (activeButton) {
              activeButton.textContent = rangeLabel(selectedRegion);
            }

            updateAvailability();
            changed();
          }

          status();
        };

        field(fields, label, input);
      }
    }

    if (selectedRegion) {
      button(root, selectedRegion.individual ? 'Remove pixel override' : 'Remove segment', () => {
        device.draft.regions.splice(regionIndex, 1);
        regionIndex = -1;
        changed();
      });
    }
  }

  effectEditor(root, selectedRegion?.effect ?? output.effect, output);
}

function drawBoard() {
  const board = el('board');
  board.replaceChildren();

  const special: Record<number, string> = {
    3: 'GND',
    8: 'GND',
    13: 'GND',
    18: 'GND',
    23: 'GND',
    28: 'GND',
    30: 'RUN',
    33: 'AGND',
    35: 'ADC_VREF',
    36: '3V3(OUT)',
    37: '3V3_EN',
    38: 'GND',
    39: 'VSYS',
    40: 'VBUS',
  };

  for (let row = 1; row <= 20; ++row) {
    for (const pin of [row, 41 - row]) {
      const gp = device.caps.headerPins.indexOf(pin),
        label = gp >= 0 ? 'GP' + gp : (special[pin] ?? 'Reserved');
      const owner = device.draft.outputs.find((output) => output.pins.includes(gp));
      const item = node(
        'span',
        pin +
          ' · ' +
          label +
          (owner
            ? ' · ' + (owner.name || owner.protocol) + ' ' + roles(owner.protocol)[owner.pins.indexOf(gp)]
            : ''),
      );
      item.className = owner
        ? 'assigned'
        : label.includes('GND')
          ? 'ground'
          : [36, 39, 40].includes(pin)
            ? 'power-pin'
            : '';
      board.append(item);
    }
  }
}

function paint() {
  const strip = document.getElementById('preview'),
    output = device.draft.outputs[selected];

  if (!showPower && strip && output) {
    const ms = Math.floor(performance.now() - epoch);

    const active = enabled(
      device.draft.globalSchedule,
      output.schedule,
      localMinute(device.draft.timeZone ?? 'UTC', Date.now()),
    );
    strip.title = 'Preview uses the browser clock in the installation timezone';

    Array.from(strip.children).forEach((el, pixelIndex) => {
      if (!(el instanceof HTMLElement)) {
        return;
      }

      const region =
        device.draft.regions.find(
          (candidate) =>
            candidate.output === selected && candidate.individual && candidate.first === pixelIndex,
        ) ??
        device.draft.regions.find(
          (candidate) =>
            candidate.output === selected &&
            pixelIndex >= candidate.first &&
            pixelIndex < candidate.first + candidate.count,
        );
      let [red, green, blue, white] = preview(
        region?.effect ?? output.effect,
        ms,
        pixelIndex - (region?.first ?? 0),
        region?.count ?? output.count,
        active ? device.draft.brightness : 0,
      );

      if (output.protocol === 'single' || output.protocol === 'strip') {
        green = blue = red;
      }

      if (!['sk6812', 'rgbw'].includes(output.protocol)) {
        white = 0;
      }

      el.style.setProperty(
        '--pixel',
        'rgb(' +
          [red + white, green + white, blue + white]
            .map((channelValue) => Math.min(255, channelValue))
            .join(',') +
          ')',
      );
    });
  }
}

function drawPower() {
  const root = el('calculator');
  root.replaceChildren();
  const powerPlan = device.draft.power ?? defaultPower(device.draft.outputs);

  const edit = (action: () => void) => {
    device.draft.power = powerPlan;
    mutate(action);
  };

  const topologyFields = group(root);
  root.prepend(node('h3', 'How is the installation powered?'));
  topologyFields.classList.add('topology-options');

  for (const [value, title, description] of [
    ['usb', 'USB only', 'USB powers the Pico and the LEDs through VBUS or the regulated 3V3 rail.'],
    ['shared', 'Shared supply', 'One external supply feeds both the Pico input and a separate LED branch.'],
    [
      'dedicated',
      'Independent supplies',
      'USB powers the Pico. External supplies power the LED branches separately.',
    ],
  ] as const) {
    const option = button(topologyFields, title, () => {
      check(
        value === 'dedicated' || !powerPlan.additional?.length,
        'Remove additional supplies before changing topology.',
      );

      edit(() => {
        powerPlan.mode = value;
      });
    });

    option.append(node('small', description));
    option.setAttribute('aria-pressed', String(value === powerPlan.mode));
  }

  root.append(node('h3', 'Supply ratings'));
  const ratings = group(root);
  const ratingsFields = [
    ['inputMv', 'Pico input (mV)', powerPlan.mode === 'shared' ? 1800 : 4500, 5500],
    ['inputMa', 'Input supply (mA)', 1, 50000],
    ['pathMa', 'Pico cable/path limit (mA)', 1, 50000],
    ['externalMv', 'Separate LED supply (mV)', 1, 48000],
    ['externalMa', 'LED supply (mA)', 1, 50000],
    ['externalPathMa', 'LED wiring limit (mA)', 1, 50000],
    ['regulatorMa', '3V3 external limit (mA)', 1, 299],
    ['reserveMa', 'Pico/Wi-Fi reserve (input mA)', 100, 1000],
    ['efficiency', 'Regulator efficiency (%)', 50, 100],
    ['margin', 'Headroom (%)', 10, 90],
  ] as const;

  for (const [key, label, min, max] of ratingsFields) {
    if ((key === 'externalMv' || key === 'externalMa') && powerPlan.mode !== 'dedicated') {
      continue;
    }

    if (key === 'externalPathMa' && powerPlan.mode === 'usb') {
      continue;
    }

    number(ratings, label, powerPlan[key], min, max, (value) =>
      edit(() => {
        powerPlan[key] = value;
      }),
    );
  }

  if (powerPlan.mode === 'dedicated') {
    button(root, 'Add independent LED supply', () =>
      edit(() => {
        const supplies = (powerPlan.additional ??= []);
        check(supplies.length < 3, 'Maximum four separate supplies.');

        supplies.push({ mv: 5000, ma: 2000, pathMa: 1500 });
      }),
    );
  }

  powerPlan.additional?.forEach((supply, supplyIndex) => {
    root.append(node('h3', 'Additional supply ' + (supplyIndex + 1)));
    const fields = group(root);
    number(fields, 'Voltage (mV)', supply.mv, 1, 48000, (voltage) =>
      edit(() => {
        supply.mv = voltage;
      }),
    );
    number(fields, 'Rated current (mA)', supply.ma, 1, 50000, (current) =>
      edit(() => {
        supply.ma = current;
      }),
    );
    number(fields, 'Wiring limit (mA)', supply.pathMa, 1, 50000, (wiringLimit) =>
      edit(() => {
        supply.pathMa = wiringLimit;
      }),
    );
    button(root, 'Remove supply ' + (supplyIndex + 1), () =>
      edit(() => {
        check(
          !powerPlan.loads.some((load) => load.supply === supplyIndex + 1),
          'Reassign this supply before removing it.',
        );
        powerPlan.additional?.splice(supplyIndex, 1);

        powerPlan.loads.forEach((load) => {
          if (load.supply && load.supply > supplyIndex + 1) {
            --load.supply;
          }
        });
      }),
    );
  });

  device.draft.outputs.forEach((output, outputIndex) => {
    const load = powerPlan.loads[outputIndex];

    if (!load) {
      return;
    }

    root.append(node('h3', output.name || output.protocol));
    const fields = group(root),
      preset = node('select');
    preset.append(node('option', 'Select a planning estimate'));

    for (const profile of profiles) {
      const option = node('option', profile.name);
      option.value = profile.id;
      preset.append(option);
    }

    preset.onchange = () =>
      attempt(() =>
        edit(() => {
          const item = profiles.find((item) => item.id === preset.value);

          if (!item) {
            return;
          }

          load.bare = Boolean(item.vf);
          load.mv = Math.round((item.voltage ?? Math.max(...(item.vf ?? [3.3]))) * 1000);
          load.unitMa = Math.ceil(item.ma);
          load.channels = item.type === 'rgb' ? 3 : 1;
        }),
      );
    field(fields, 'Profile (estimated ratings)', preset);
    choice(fields, 'Supply rail', load.rail, ['vbus', '3v3', 'external'], (rail) =>
      edit(() => {
        load.rail = rail;
        delete load.supply;
      }),
    );

    if (load.rail === 'external' && powerPlan.additional?.length) {
      number(
        fields,
        'Supply (0 = primary)',
        load.supply ?? 0,
        0,
        powerPlan.additional.length,
        (supplyIndex) =>
          edit(() => {
            load.supply = supplyIndex;
          }),
      );
    }

    for (const [key, label, max] of [
      ['mv', 'LED rated voltage / Vf (mV)', 48000],
      ['unitMa', 'Current per unit/channel (mA)', 50000],
      ['channels', 'Rated channels', 4],
    ] as const) {
      number(fields, label, load[key], 1, max, (value) =>
        edit(() => {
          load[key] = value;
        }),
      );
    }

    number(
      fields,
      'Unit power (W, replaces unit current)',
      (load.unitMa * load.mv) / 1000000,
      0.001,
      2400,
      (watts) =>
        edit(() => {
          load.unitMa = Math.ceil((watts * 1000000) / load.mv);
        }),
      0.001,
    );

    if (!digital(output.protocol)) {
      number(
        fields,
        'Load units (LEDs or metres)',
        load.unitsMilli / 1000,
        0.001,
        1000,
        (units) =>
          edit(() => {
            load.unitsMilli = Math.round(units * 1000);
          }),
        0.001,
      );
    }

    toggle(fields, 'Bare LED with current limiter', load.bare, (bare) =>
      edit(() => {
        load.bare = bare;
      }),
    );
    toggle(fields, 'Direct GPIO drive', load.direct, (direct) =>
      edit(() => {
        load.direct = direct;
      }),
    );
  });

  const help: Record<string, string> = {
    'Pico input (mV)': 'Voltage delivered to the board. Enter 5000 for a 5 V input.',
    'Input supply (mA)': 'Current available from the source feeding the Pico.',
    'Pico cable/path limit (mA)': 'Lowest current rating along the cable and connectors feeding the Pico.',
    'Separate LED supply (mV)': 'Output voltage printed on the primary LED supply.',
    'LED supply (mA)': 'Maximum continuous current from the primary LED supply.',
    'LED wiring limit (mA)': 'Current capacity of the weakest wire or connector on the primary LED branch.',
    '3V3 external limit (mA)': 'Current budget available for external loads on the regulated 3.3 V pin.',
    'Pico/Wi-Fi reserve (input mA)': 'Input current reserved for the board and radio before budgeting LEDs.',
    'Regulator efficiency (%)':
      'Estimated conversion efficiency used to translate 3V3 loads into input current.',
    'Headroom (%)': 'Percentage of each supply and path rating kept in reserve.',
    'Voltage (mV)': 'Output voltage of this independent supply.',
    'Rated current (mA)': 'Continuous current rating printed on this supply.',
    'Wiring limit (mA)': 'Maximum current through this branch’s cables and connectors.',
    'Profile (estimated ratings)': 'Start with an estimated load, then enter the ratings for your part.',
    'Supply rail':
      'Choose the physical connection feeding this load: USB VBUS, regulated 3V3 or an external branch.',
    'Supply (0 = primary)':
      'Select the external source wired to this output. Additional supplies are numbered above.',
    'LED rated voltage / Vf (mV)':
      'Use the rated supply voltage for a strip or forward voltage for a bare LED.',
    'Current per unit/channel (mA)':
      'Enter current per channel, or combined current with rated channels set to 1.',
    'Rated channels': 'Number of channels covered separately by the current rating for one unit.',
    'Unit power (W, replaces unit current)':
      'Alternative to entering current. Watts are converted using the LED voltage.',
    'Load units (LEDs or metres)': 'Quantity per parallel copy. Match the units used by the current rating.',
    'Bare LED with current limiter':
      'Select for an individual LED with a resistor or constant-current driver.',
    'Direct GPIO drive': 'Select only if the GPIO pin itself supplies the LED current.',
  };

  for (const label of root.querySelectorAll('label')) {
    const description = help[label.firstChild?.textContent ?? ''];

    if (description) {
      label.append(node('small', description));
    }
  }

  try {
    const estimate = budget(device.draft, powerPlan);
    root.append(
      node('h3', 'LED load estimate'),
      node(
        'p',
        (estimate.estimatedMw / 1000).toFixed(2) +
          ' W configured · ' +
          (estimate.maximumMw / 1000).toFixed(2) +
          ' W maximum',
      ),
    );
    root.append(
      node(
        'p',
        'Input ' +
          estimate.source.toFixed(0) +
          ' mA · 3V3 ' +
          estimate.regulated.toFixed(0) +
          ' mA · VBUS ' +
          estimate.vbus.toFixed(0) +
          ' mA · External ' +
          estimate.external.toFixed(0) +
          ' mA · GPIO ' +
          estimate.gpio.toFixed(0) +
          ' mA',
      ),
    );
    estimate.branches.forEach((ma, supplyIndex) =>
      root.append(node('p', 'Additional supply ' + (supplyIndex + 1) + ' · ' + ma.toFixed(0) + ' mA')),
    );

    for (const issue of estimate.issues) {
      root.append(node('p', issue));
    }
  } catch (caughtError) {
    console.error(caughtError);
    root.append(node('p', String(caughtError)));
  }
}

function draw() {
  el('layout-tab').setAttribute('aria-pressed', String(!showPower));
  el('power-tab').setAttribute('aria-pressed', String(showPower));
  el('layout').hidden = showPower;
  el('power').hidden = !showPower;

  if (showPower) {
    drawPower();
  } else {
    drawRack();
    drawEditor();
    drawBoard();
    paint();
  }

  status();
}

async function operation(run: () => Promise<void>) {
  if (device.busy) {
    return;
  }

  device.busy = true;
  error = '';
  status();

  try {
    await run();
  } catch (caughtError) {
    console.error(caughtError);
    error = caughtError instanceof Error ? caughtError.message : String(caughtError);
  } finally {
    device.busy = false;
    draw();
  }
}

el('connect').onclick = () => void operation(() => device.connect());

el('apply').onclick = () => void operation(() => device.apply());

el('save').onclick = () => void operation(() => device.save());

el('layout-tab').onclick = () =>
  attempt(() => {
    showPower = false;
  });

el('power-tab').onclick = () =>
  attempt(() => {
    showPower = true;
  });

el('export').onclick = () =>
  attempt(() => {
    const text = JSON.stringify(device.draft);
    parseConfig(text, device.caps);

    const url = URL.createObjectURL(new Blob([text], { type: 'application/json' }));

    const downloadLink = node('a');
    downloadLink.href = url;
    downloadLink.download = 'pled.json';
    downloadLink.click();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
  });

const upload = el('file');

check(upload instanceof HTMLInputElement, 'Missing upload control.');

el('import').onclick = () => upload.click();

upload.onchange = () =>
  void operation(async () => {
    const file = upload.files?.[0];

    if (!file) {
      return;
    }

    upload.value = '';
    check(file.size <= device.caps.maxBytes, 'File too large.');
    device.draft = parseConfig(
      new TextDecoder('utf-8', { fatal: true, ignoreBOM: true }).decode(await file.arrayBuffer()),
      device.caps,
    );
    selected = 0;
    regionIndex = -1;
    changed();
  });

draw();

setInterval(paint, 50);

void operation(() => device.connect());
