'use strict';

// -----------------------------------------------------------------------------
// Hardware model and editable power-planning presets
// -----------------------------------------------------------------------------

const MAX_PIXELS = 512;
const STORAGE_KEY = 'pled.hardware.v3';
const LEGACY_STORAGE_KEY = 'pled.hardware.v2';
const USB_RAIL_ID = 'pico-vbus';
const REGULATOR_RAIL_ID = 'pico-3v3';
const POWER_MODES = [
  ['usb', 'USB powered · one cable'],
  ['shared', 'External supply · shared with Pico'],
  ['dedicated', 'USB-powered Pico + dedicated LED supplies']
];
const TYPES = {
  single: { name: 'Single-color LED', detail: '2 leads · PWM', color: '#f5c76d' },
  rgb: { name: 'Discrete RGB LED', detail: '4 leads · 3 PWM channels', color: '#f18ba8' },
  strip: { name: 'Single-color strip', detail: '2 wires · switched power', color: '#f5c76d' },
  addressable: { name: 'Addressable strip', detail: 'RGB / RGBW · digital data', color: '#45e6db' }
};

// Bare LEDs: forward voltage(s), target current per die in mA.
// Fixed strips: supply voltage, full-load mA per metre, emitters per metre.
// Digital strips: supply voltage, full-load mA per addressable pixel.
// These are planning assumptions for common families, not certified SKU ratings.
const PRESETS = [
  { id: 'red3', type: 'single', name: '3 mm red indicator', vf: [2.0], ma: 10 },
  { id: 'red5', type: 'single', name: '5 mm red indicator', vf: [2.0], ma: 20 },
  { id: 'amber5', type: 'single', name: '5 mm amber indicator', vf: [2.1], ma: 20 },
  { id: 'yellow5', type: 'single', name: '5 mm yellow indicator', vf: [2.1], ma: 20 },
  { id: 'green5', type: 'single', name: '5 mm green (InGaN)', vf: [3.0], ma: 20 },
  { id: 'blue5', type: 'single', name: '5 mm blue indicator', vf: [3.0], ma: 20 },
  { id: 'white5', type: 'single', name: '5 mm cool white indicator', vf: [3.0], ma: 20 },
  { id: 'warm5', type: 'single', name: '5 mm warm white indicator', vf: [3.0], ma: 20 },
  { id: 'red0603', type: 'single', name: '0603 red SMD indicator', vf: [2.0], ma: 10 },
  { id: 'white0805', type: 'single', name: '0805 white SMD indicator', vf: [3.0], ma: 10 },
  { id: 'white1w', type: 'single', name: '1 W-class white emitter (driver)', vf: [3.2], ma: 350 },
  { id: 'white3w', type: 'single', name: '3 W-class white emitter (driver)', vf: [3.2], ma: 700 },
  { id: 'rgb5cc', type: 'rgb', name: '5 mm RGB common cathode', vf: [2.0, 3.2, 3.2], ma: 20, polarity: 'cathode' },
  { id: 'rgb5ca', type: 'rgb', name: '5 mm RGB common anode', vf: [2.0, 3.2, 3.2], ma: 20, polarity: 'anode' },
  { id: 'rgb10cc', type: 'rgb', name: '10 mm RGB common cathode', vf: [2.0, 3.2, 3.2], ma: 20, polarity: 'cathode' },
  { id: 'rgb10ca', type: 'rgb', name: '10 mm RGB common anode', vf: [2.0, 3.2, 3.2], ma: 20, polarity: 'anode' },
  { id: 'rgbPiranha', type: 'rgb', name: '4-lead Piranha RGB common anode', vf: [2.3, 4.1, 4.1], ma: 20, polarity: 'anode' },
  { id: 'rgbLow', type: 'rgb', name: 'Low-current RGB indicator', vf: [2.0, 2.8, 2.8], ma: 2, polarity: 'cathode' },
  { id: '3528-30', type: 'strip', name: '12 V 3528 · 30/m · 2.4 W/m', voltage: 12, ma: 200, density: 30 },
  { id: '3528-60', type: 'strip', name: '12 V 3528 · 60/m · 4.8 W/m', voltage: 12, ma: 400, density: 60 },
  { id: '3528-120', type: 'strip', name: '12 V 3528 · 120/m · 9.6 W/m', voltage: 12, ma: 800, density: 120 },
  { id: '5050-30', type: 'strip', name: '12 V 5050 white · 30/m · 7.2 W/m', voltage: 12, ma: 600, density: 30 },
  { id: '5050-60', type: 'strip', name: '12 V 5050 white · 60/m · 14.4 W/m', voltage: 12, ma: 1200, density: 60 },
  { id: '2835-60', type: 'strip', name: '24 V 2835 · 60/m · 4.8 W/m', voltage: 24, ma: 200, density: 60 },
  { id: '2835-120', type: 'strip', name: '24 V 2835 · 120/m · 9.6 W/m', voltage: 24, ma: 400, density: 120 },
  { id: '2835-240', type: 'strip', name: '24 V 2835 · 240/m · 19.2 W/m', voltage: 24, ma: 800, density: 240 },
  { id: 'cob5', type: 'strip', name: '5 V COB white · 320/m · 5 W/m', voltage: 5, ma: 1000, density: 320 },
  { id: 'cob12', type: 'strip', name: '12 V COB white · 320/m · 8 W/m', voltage: 12, ma: 666.67, density: 320 },
  { id: 'cob24', type: 'strip', name: '24 V COB white · 480/m · 10 W/m', voltage: 24, ma: 416.67, density: 480 },
  { id: 'ws2812b', type: 'addressable', name: 'WS2812B / NeoPixel RGB', voltage: 5, ma: 60, protocol: 'ws2812', channels: 3, emitters: 1 },
  { id: 'ws2812eco', type: 'addressable', name: 'WS2812-compatible low-current (verify)', voltage: 5, ma: 36, protocol: 'ws2812', channels: 3, emitters: 1 },
  { id: 'sk6812rgb', type: 'addressable', name: 'SK6812 RGB', voltage: 5, ma: 60, protocol: 'sk6812', channels: 3, emitters: 1 },
  { id: 'sk6812rgbw', type: 'addressable', name: 'SK6812 RGBW / warm white', voltage: 5, ma: 80, protocol: 'sk6812', channels: 4, emitters: 1 },
  { id: 'apa102', type: 'addressable', name: 'APA102C / DotStar RGB', voltage: 5, ma: 50, protocol: 'apa102', channels: 3, emitters: 1 },
  { id: 'sk9822', type: 'addressable', name: 'SK9822 RGB', voltage: 5, ma: 50, protocol: 'sk9822', channels: 3, emitters: 1 },
  { id: 'ws2811-5', type: 'addressable', name: 'WS2811 5 V pixel string', voltage: 5, ma: 60, protocol: 'ws2811', channels: 3, emitters: 1 },
  { id: 'ws2811-12', type: 'addressable', name: 'WS2811 12 V · 3 LEDs/pixel', voltage: 12, ma: 60, protocol: 'ws2811', channels: 3, emitters: 3 },
  { id: 'ws2815', type: 'addressable', name: 'WS2815 12 V RGB (18 W/m at 60/m; verify)', voltage: 12, ma: 25, protocol: 'ws2815', channels: 3, emitters: 1 }
];

const LEFT_PINS = ['GP0', 'GP1', 'GND', 'GP2', 'GP3', 'GP4', 'GP5', 'GND', 'GP6', 'GP7', 'GP8', 'GP9', 'GND', 'GP10', 'GP11', 'GP12', 'GP13', 'GND', 'GP14', 'GP15'];
const RIGHT_PINS = ['VBUS', 'VSYS', 'GND', '3V3_EN', '3V3(OUT)', 'ADC_VREF', 'GP28', 'AGND', 'GP27', 'GP26', 'RUN', 'GP22', 'GND', 'GP21', 'GP20', 'GP19', 'GP18', 'GND', 'GP17', 'GP16'];
const PINS = [...LEFT_PINS.map((name, i) => ({ number: i + 1, name, side: 'left' })), ...RIGHT_PINS.map((name, i) => ({ number: 40 - i, name, side: 'right' }))].map(pin => ({
  ...pin,
  gpio: pin.name.startsWith('GP') ? Number(pin.name.slice(2)) : null,
  kind: pin.name.startsWith('GP') ? 'gpio' : pin.name === 'GND' ? 'ground' : [36, 40].includes(pin.number) ? 'power' : 'system'
}));

const $ = id => document.getElementById(id);
const escapeHtml = value => String(value ?? '').replace(/[&<>"']/g, char => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' })[char]);
const clamp = (value, min, max) => Math.min(max, Math.max(min, value));
const fmt = (value, digits = 2) => Number.isFinite(value) ? value.toFixed(digits) : '—';
const blankColor = () => ({ r: 0, g: 0, b: 0, w: 0 });
const id = () => `${Date.now().toString(36)}-${Math.random().toString(36).slice(2, 8)}`;
const pinAt = number => PINS.find(pin => pin.number === number);
const pinLabel = number => number == null ? 'Unassigned' : `${pinAt(number)?.name ?? '?'} / P${number}`;
const selectedDevice = () => state.devices.find(device => device.id === selectedId);
const supplyFor = device => state.supplies.find(supply => supply.id === device.supplyId);
const isBare = device => device.type === 'single' || device.type === 'rgb';
const clocked = device => ['apa102', 'sk9822', 'custom-clocked'].includes(device.protocol);

let state = { schemaVersion: 3, board: 'pico2_w', power: newPowerConfig(), supplies: boardRails(), devices: [] };
let migrationMessage = '';
let selectedId = null;
let activeLead = null;
let selectedPixels = new Set();
let anchorPixel = 0;
let multiSelect = false;

// -----------------------------------------------------------------------------
// Model creation, roles and preset application
// -----------------------------------------------------------------------------

function newPowerConfig() {
  return {
    mode: 'usb', sharedSupplyId: null,
    usbVoltage: 5, usbAmps: 1, usbHeadroom: 20,
    picoReserveMa: 300, regulatorEfficiency: 85
  };
}

function boardRails() {
  return [
    { id: USB_RAIL_ID, name: 'Pico VBUS · P40', source: 'vbus', voltage: 5, amps: .5 },
    { id: REGULATOR_RAIL_ID, name: 'Pico 3V3(OUT) / GPIO · P36', source: '3v3', voltage: 3.3, amps: .25 }
  ];
}

function newSupply(name = 'External supply', voltage = 5, amps = 2.5) {
  return { id: id(), name, source: 'external', voltage, amps, headroom: 20, reserveMa: 0 };
}

function newDevice(type) {
  const defaults = { single: 'red5', rgb: 'rgb5ca', strip: '3528-60', addressable: 'sk6812rgbw' };
  const device = {
    id: id(), type, name: `${TYPES[type].name} ${state.devices.filter(item => item.type === type).length + 1}`,
    supplyId: state.supplies[0]?.id ?? null, drive: 'driver', polarity: 'anode',
    preset: 'custom', voltage: 5, vf: [2, 3.2, 3.2], ma: 20, density: 60, length: 1,
    protocol: 'ws2812', channels: 3, colorOrder: 'GRB', emitters: 1, count: 6, enabled: true, brightness: 100,
    color: { r: 69, g: 230, b: 219, w: 0 }, pixels: Array.from({ length: 6 }, blankColor), pins: {}
  };
  applyPreset(device, defaults[type]);
  if (type === 'addressable') device.pixels = Array.from({ length: 6 }, () => ({ r: 69, g: 230, b: 219, w: 0 }));
  if (isBare(device)) {
    device.drive = 'direct';
    device.supplyId = REGULATOR_RAIL_ID;
    device.ma = Math.min(device.ma, 4);
    device.preset = 'custom';
  } else {
    const compatible = state.supplies.find(supply => supplyAvailable(supply) && Math.abs(supply.voltage - device.voltage) <= .05);
    device.supplyId = compatible?.id ?? null;
  }
  syncPowerPin(device);
  return device;
}

function applyPreset(device, presetId) {
  device.preset = presetId;
  const preset = PRESETS.find(item => item.id === presetId);
  if (!preset) return;
  for (const key of ['voltage', 'vf', 'ma', 'density', 'protocol', 'channels', 'emitters', 'polarity']) {
    if (preset[key] !== undefined) device[key] = Array.isArray(preset[key]) ? [...preset[key]] : preset[key];
  }
  if (device.type === 'addressable') device.colorOrder = device.channels === 4 ? 'GRBW' : clocked(device) ? 'BGR' : 'GRB';
  if (device.channels === 3) device.pixels.forEach(pixel => { pixel.w = 0; });
  cleanPins(device);
}

function roles(device) {
  const ground = { key: 'ground', label: 'Common ground', detail: 'Pico GND ↔ supply / driver ground or LED return', kind: 'ground', color: '#72dba3' };
  const signal = (key, label, detail, color, pwm = false) => ({ key, label, detail, color, kind: 'gpio', pwm });
  const driver = device.drive !== 'direct';
  const supply = supplyFor(device);
  const gpioSourcesLed = isBare(device) && !driver && (device.type === 'single' || device.polarity === 'cathode');
  const power = supply && supply.source !== 'external' && !gpioSourcesLed
    ? [{ key: 'power', label: device.type === 'rgb' && !driver ? 'Common anode (+)' : 'Supply V+',
        detail: `${supply.source === 'vbus' ? 'VBUS · P40' : '3V3(OUT) · P36'} → ${isBare(device) && driver ? 'current-limiting driver supply' : device.type === 'rgb' ? 'common positive / driver supply' : 'load positive'}`,
        kind: 'power', number: supply.source === 'vbus' ? 40 : 36, color: '#ff7587' }]
    : [];
  let signals;

  if (device.type === 'single') {
    signals = [signal('control', driver ? 'Driver / PWM' : 'Anode / PWM', driver ? 'GPIO → suitable LED driver input' : 'GPIO → series resistor → LED anode', '#f5c76d', true)];
  } else if (device.type === 'rgb') {
    signals = [['r', 'Red', '#fa6d7d'], ['g', 'Green', '#7ee99b'], ['b', 'Blue', '#79aaff']].map(([key, label, color]) => signal(key, `${label} / PWM`, driver ? 'GPIO → channel driver input' : `GPIO → resistor → ${device.polarity === 'anode' ? 'cathode' : 'anode'}`, color, true));
  } else if (device.type === 'strip') {
    signals = [signal('control', 'MOSFET / PWM', 'GPIO → driver / MOSFET gate', '#f5c76d', true)];
  } else {
    signals = [signal('data', 'Data / DIN', 'GPIO → compatible logic buffer → DIN', '#45e6db'), ...(clocked(device) ? [signal('clock', 'Clock / CIN', 'GPIO → compatible logic buffer → CIN', '#79aaff')] : [])];
  }

  return [...signals, ...power, ground];
}

function pinMatches(pin, role, device) {
  if (!pin || !role || pin.kind !== role.kind) return false;
  if (role.kind === 'power') return pin.number === role.number && supplyAvailable(supplyFor(device));
  return true;
}

function syncPowerPin(device) {
  cleanPins(device);
  const role = roles(device).find(item => item.kind === 'power');
  if (role && supplyAvailable(supplyFor(device))) device.pins.power = role.number;
  else delete device.pins.power;
}

function cleanPins(device) {
  const allowed = new Set(roles(device).map(role => role.key));
  for (const key of Object.keys(device.pins)) if (!allowed.has(key)) delete device.pins[key];
  const power = roles(device).find(role => role.kind === 'power');
  if (power && device.pins.power !== power.number) delete device.pins.power;
}

function pinUse(number, excludeDevice, excludeRole) {
  for (const device of state.devices) {
    for (const role of roles(device)) {
      if (role.kind !== 'gpio' || device.id === excludeDevice && role.key === excludeRole) continue;
      if (device.pins[role.key] === number) return { device, role };
    }
  }
  return null;
}

function pwmConflict(pin, device, role) {
  if (!role?.pwm || pin?.gpio == null) return null;
  for (const other of state.devices) {
    for (const otherRole of roles(other)) {
      if (!otherRole.pwm || other.id === device.id && otherRole.key === role.key) continue;
      const otherPin = pinAt(other.pins[otherRole.key]);
      // RP2350 bank-0 GPIOs separated by 16 share a PWM slice/channel.
      if (otherPin?.gpio != null && otherPin.gpio % 16 === pin.gpio % 16) return { device: other, role: otherRole };
    }
  }
  return null;
}

function selectDevice(device) {
  selectedId = device?.id ?? null;
  activeLead = device ? roles(device)[0].key : null;
  selectedPixels = new Set(device?.type === 'addressable' ? [0] : []);
  anchorPixel = 0;
  multiSelect = false;
  renderAll();
}

function addDevice(type) {
  const device = newDevice(type);
  state.devices.push(device);
  selectDevice(device);
  changed();
}

// -----------------------------------------------------------------------------
// Power calculation (full load, independent of preview color or brightness)
// -----------------------------------------------------------------------------

function loadFor(device, supply) {
  const issues = [];
  const unit = device.type === 'strip' ? 'm' : device.type === 'addressable' ? 'pixels' : 'LED';
  const quantity = device.type === 'strip' ? device.length : device.type === 'addressable' ? device.count : 1;
  const maPerUnit = device.ma * (device.type === 'rgb' ? 3 : 1);
  let ma = maPerUnit * quantity;
  const requiredVoltage = isBare(device) ? Math.max(...device.vf.slice(0, device.type === 'rgb' ? 3 : 1)) : device.voltage;
  if (!supply) issues.push('Select a power rail.');
  if (supply) {
    if (isBare(device)) {
      if (supply.voltage <= requiredVoltage) issues.push('Rail voltage must exceed forward voltage with driver / resistor headroom.');
      else if (supply.voltage - requiredVoltage < .3) issues.push('Very little voltage headroom; verify the driver and LED tolerances.');
    } else if (Math.abs(supply.voltage - requiredVoltage) > .05) {
      issues.push(`Voltage mismatch: ${fmt(requiredVoltage, 1)} V load on ${fmt(supply.voltage, 1)} V rail.`);
    }
    if (device.drive === 'direct' && isBare(device)) {
      if (supply.source !== '3v3') issues.push('Direct GPIO mode requires the Pico 3.3 V rail.');
      if (device.ma > 4) issues.push('Direct mode exceeds the conservative 4 mA/die planning limit.');
    }
    if (!supplyAvailable(supply)) issues.push('This power connection is unavailable in the selected power mode.');
  }
  if (!Number.isFinite(ma) || ma <= 0 || quantity <= 0 || requiredVoltage <= 0) issues.push('Enter positive voltage, current and quantity.');
  if (device.type === 'strip' && device.density <= 0) issues.push('Enter a positive emitter density.');
  if (device.type === 'addressable' && device.emitters <= 0) issues.push('Enter a positive emitters-per-pixel value.');
  return { device, quantity, maPerUnit, ma, unit, issues, watts: supply ? supply.voltage * ma / 1000 : NaN };
}

function supplyAvailable(supply) {
  if (!supply) return false;
  if (supply.source === 'vbus') return state.power.mode !== 'shared';
  if (supply.source === '3v3') return true;
  return state.power.mode !== 'usb';
}

function loadsFor(supply) {
  return state.devices.filter(device => device.supplyId === supply.id).map(device => loadFor(device, supply));
}

function ratedBudget(supply) {
  return Math.max(0, supply.amps * 1000 * (1 - (supply.headroom ?? 0) / 100) - (supply.reserveMa ?? 0));
}

function totalCurrent(loads) {
  return loads.reduce((sum, load) => sum + load.ma, 0);
}

function upstreamBudget() {
  const power = state.power;
  const shared = power.mode === 'shared';
  const source = shared ? state.supplies.find(supply => supply.id === power.sharedSupplyId && supply.source === 'external') : null;
  const voltage = shared ? source?.voltage ?? 0 : power.usbVoltage;
  const usable = shared ? source ? ratedBudget(source) : 0 : power.usbAmps * 1000 * (1 - power.usbHeadroom / 100);
  const vbus = totalCurrent(loadsFor(state.supplies.find(supply => supply.id === USB_RAIL_ID)));
  const regulator = totalCurrent(loadsFor(state.supplies.find(supply => supply.id === REGULATOR_RAIL_ID)));
  const sharedLoads = source ? loadsFor(source) : [];
  const external = totalCurrent(sharedLoads);
  const efficiency = power.regulatorEfficiency / 100;
  const conversion = voltage > 0 && efficiency > 0 ? 3.3 / (voltage * efficiency) : Infinity;
  const regulatorInput = regulator === 0 ? 0 : regulator * conversion;
  const total = power.picoReserveMa + (shared ? 0 : vbus) + regulatorInput + external;
  const issues = [];

  if (shared && (!source || voltage < 1.8 || voltage > 5.5)) issues.push('Select a compatible 1.8–5.5 V external supply for VSYS (pin 39), allowing for any isolation diode drop.');
  if (!shared && (power.usbAmps <= 0 || voltage < 4.75 || voltage > 5.25)) issues.push('Enter a valid verified 5 V USB source rating.');
  if (efficiency <= 0 || efficiency > 1) issues.push('Enter valid end-to-end regulator efficiency.');
  if (shared && vbus > 0) issues.push('VBUS-powered loads require USB power; reassign them in shared external mode.');
  if (total > usable) issues.push('Combined upstream power budget exceeded.');

  return { source, voltage, usable, vbus, regulator, regulatorInput, external, conversion, total, remaining: usable - total, issues };
}

function railBudget(supply) {
  const loads = loadsFor(supply);
  const total = totalCurrent(loads);
  const upstream = upstreamBudget();
  let usable = ratedBudget(supply);
  let invalid = loads.some(load => load.issues.length) || supply.amps <= 0 || supply.voltage <= 0 || (!supplyAvailable(supply) && loads.length > 0);
  let limit = 'Independent supply budget';

  if (supply.source === 'vbus') {
    usable = supplyAvailable(supply) ? Math.min(usable, Math.max(0, upstream.usable - state.power.picoReserveMa - upstream.regulatorInput)) : 0;
    invalid ||= upstream.issues.length > 0 && loads.length > 0;
    limit = 'USB budget after Pico reserve and 3.3 V conversion; also capped by verified VBUS path';
  } else if (supply.source === '3v3') {
    const otherInput = state.power.picoReserveMa + upstream.external + (state.power.mode === 'shared' ? 0 : upstream.vbus);
    usable = Math.min(usable, 299, Math.max(0, upstream.usable - otherInput) / upstream.conversion);
    invalid ||= upstream.issues.length > 0 && loads.length > 0;
    limit = 'Shared input budget after other loads; also capped by configured regulator / GPIO budget';
  } else if (upstream.source?.id === supply.id) {
    usable = Math.max(0, usable - state.power.picoReserveMa - upstream.regulatorInput);
    invalid ||= upstream.issues.length > 0;
    limit = 'Shared external budget after Pico and regulator input demand';
  }

  if (!supplyAvailable(supply)) usable = 0;
  return { loads, usable, total, remaining: usable - total, invalid, limit };
}

function capacityText(load, budget) {
  if (load.issues.length || budget.invalid || load.maPerUnit <= 0) return '—';
  let extra = Math.max(0, budget.remaining) / load.maPerUnit;
  if (isBare(load.device) && load.device.drive === 'direct') return 'GPIO-limited';
  if (load.unit === 'm') return `${fmt(Math.floor(extra * 100) / 100)} m (~${Math.floor(extra * load.device.density)} emitters)`;
  extra = Math.floor(extra);
  return `${extra} ${load.unit === 'LED' && extra !== 1 ? 'LEDs' : load.unit}${load.device.emitters > 1 && load.unit === 'pixels' ? ` (${extra * load.device.emitters} emitters)` : ''}`;
}

function configIssues() {
  const issues = [];
  for (const device of state.devices) {
    for (const role of roles(device)) {
      const pin = pinAt(device.pins[role.key]);
      if (!pinMatches(pin, role, device)) issues.push(`${device.name}: assign ${role.label}.`);
      else if (role.kind === 'gpio' && (pinUse(pin.number, device.id, role.key) || pwmConflict(pin, device, role))) issues.push(`${device.name}: pin / PWM conflict at ${pin.name}.`);
    }
    for (const issue of loadFor(device, supplyFor(device)).issues) issues.push(`${device.name}: ${issue}`);
  }
  const directMa = state.devices.filter(device => isBare(device) && device.drive === 'direct').reduce((sum, device) => sum + device.ma * (device.type === 'rgb' ? 3 : 1), 0);
  if (directMa > 20) issues.push('Combined direct GPIO load exceeds the conservative 20 mA prototype planning limit.');
  issues.push(...upstreamBudget().issues);
  for (const supply of state.supplies) {
    const budget = railBudget(supply);
    if (budget.remaining < 0) issues.push(`${supply.name}: power budget exceeded.`);
    if (supply.amps <= 0 || supply.voltage <= 0) issues.push(`${supply.name}: invalid supply rating.`);
    if (supply.source === '3v3' && (supply.voltage !== 3.3 || supply.amps >= .3)) issues.push(`${supply.name}: use a verified external load limit below 300 mA.`);
    if (supply.source === 'vbus' && supply.voltage !== state.power.usbVoltage) issues.push(`${supply.name}: voltage must follow the USB source.`);
  }
  return issues;
}

// -----------------------------------------------------------------------------
// Reusable HTML and LED illustrations
// -----------------------------------------------------------------------------

function icon(type) {
  const single = `<path d="M25 39v16M45 39v12" stroke="#a8b5be" stroke-width="3"/><path d="M20 38V23a15 15 0 0 1 30 0v15z" fill="#8a6437" stroke="#f5c76d" stroke-width="2"/><path d="M19 39h32" stroke="#f5c76d" stroke-width="4"/><path d="M26 23a9 9 0 0 1 8-9" stroke="#fff1bd" stroke-width="2" fill="none"/>`;
  const rgb = `<path d="M19 38v13M29 38v19M40 38v13M50 38v13" stroke="#a8b5be" stroke-width="2.5"/><path d="M17 38V22a18 18 0 0 1 36 0v16z" fill="#334451" stroke="#a4bbc8" stroke-width="2"/><circle cx="25" cy="24" r="6" fill="#f76a79"/><circle cx="35" cy="19" r="6" fill="#79e99a"/><circle cx="45" cy="24" r="6" fill="#79aaff"/><path d="M15 39h40" stroke="#b9cad5" stroke-width="3"/>`;
  const strip = `<rect x="3" y="15" width="64" height="28" rx="3" fill="#b7a98e" stroke="#e0cfac"/><path d="M7 20h56M7 38h56" stroke="#8e7656" stroke-width="2"/><path d="M3 24H0M3 33H0" stroke="#c4a16b" stroke-width="3"/>${[12, 29, 46].map(x => `<rect x="${x}" y="22" width="12" height="14" rx="2" fill="#f8e9cc"/><rect x="${x + 3}" y="25" width="6" height="8" fill="#f3c55e"/>`).join('')}`;
  const addressable = `<rect x="3" y="15" width="64" height="28" rx="3" fill="#26343b" stroke="#75929c"/><path d="M5 20h60M5 38h60" stroke="#c1a16a" stroke-width="2"/><path d="M3 23H0M3 29H0M3 35H0" stroke="#c4a16b" stroke-width="2"/>${['#f56c7b', '#7ee99b', '#79aaff'].map((color, i) => `<rect x="${10 + i * 19}" y="22" width="14" height="14" rx="2" fill="#dce8e9"/><rect x="${13 + i * 19}" y="25" width="8" height="8" fill="${color}"/>`).join('')}`;
  return `<div class="device-icon" aria-hidden="true"><svg viewBox="0 0 70 60">${({ single, rgb, strip, addressable })[type]}</svg></div>`;
}

function field(label, key, value, options = {}) {
  const { type = 'number', min = 0, max = 1000000, step = 'any', full = false, hint = '', disabled = false, data = 'field' } = options;
  return `<label class="field ${full ? 'full' : ''}"><span>${escapeHtml(label)}</span><input type="${type}" data-${data}="${key}" value="${escapeHtml(value)}" ${type === 'number' ? `min="${min}" max="${max}" step="${step}" required` : 'maxlength="70"'} ${disabled ? 'disabled' : ''}>${hint ? `<small>${escapeHtml(hint)}</small>` : ''}</label>`;
}

function selectField(label, key, value, options, full = false, data = 'field') {
  return `<label class="field ${full ? 'full' : ''}"><span>${escapeHtml(label)}</span><select data-${data}="${key}">${options.map(([optionValue, text]) => `<option value="${escapeHtml(optionValue)}" ${String(optionValue) === String(value) ? 'selected' : ''}>${escapeHtml(text)}</option>`).join('')}</select></label>`;
}

function sectionTitle(number, title, extra = '') {
  return `<div class="section-title"><div><div class="eyebrow">${number}</div><h3>${title}</h3></div>${extra}</div>`;
}

function colorHex(color) {
  return '#' + ['r', 'g', 'b'].map(key => color[key].toString(16).padStart(2, '0')).join('');
}

function fromHex(hex) {
  return { r: parseInt(hex.slice(1, 3), 16), g: parseInt(hex.slice(3, 5), 16), b: parseInt(hex.slice(5, 7), 16) };
}

function previewColor(color, device) {
  const scale = device.enabled ? device.brightness / 100 : 0;
  const white = device.channels === 4 ? color.w : 0;
  const values = ['r', 'g', 'b'].map((key, i) => Math.round(clamp(color[key] + white * [1, .77, .48][i], 0, 255) * scale));
  return `rgb(${values.join(',')})`;
}

function deviceSummary(device) {
  const assigned = roles(device).filter(role => device.pins[role.key] != null).length;
  const quantity = device.type === 'addressable' ? `${device.count} pixels` : device.type === 'strip' ? `${device.length} m` : '1 LED';
  return `${quantity} · ${assigned}/${roles(device).length} leads`;
}

// -----------------------------------------------------------------------------
// Rendering: rack, output editor and pinout
// -----------------------------------------------------------------------------

function renderRack() {
  $('device-count').textContent = String(state.devices.length).padStart(2, '0');
  $('devices').innerHTML = state.devices.length ? state.devices.map((device, i) => `<button class="device-card ${device.id === selectedId ? 'active' : ''}" data-device="${device.id}" aria-pressed="${device.id === selectedId}">${icon(device.type)}<span class="device-copy"><strong>${escapeHtml(device.name)}</strong><small>${escapeHtml(deviceSummary(device))}</small></span><span class="device-index">${String(i + 1).padStart(2, '0')}</span></button>`).join('') : '<div class="empty">No outputs yet. Add a device below.</div>';
  $('add-types').innerHTML = Object.entries(TYPES).map(([key, type]) => `<button class="type-card" data-add="${key}">${icon(key)}<span><strong>+ ${type.name}</strong><small>${type.detail}</small></span></button>`).join('');
}

function renderElectricalFields(device) {
  const presetOptions = [['custom', 'Custom / manual values'], ...PRESETS.filter(preset => preset.type === device.type).map(preset => [preset.id, preset.name])];
  let html = selectField('Product / family preset', 'preset', device.preset, presetOptions, true);
  if (isBare(device)) {
    if (device.type === 'rgb') {
      html += selectField('Common lead', 'polarity', device.polarity, [['anode', 'Common anode (+)'], ['cathode', 'Common cathode (−)']], true);
      for (const [i, channel] of ['Red', 'Green', 'Blue'].entries()) html += field(`${channel} forward V`, `vf${i}`, device.vf[i], { min: .1, max: 100, step: .1 });
    } else html += field('Forward voltage (V)', 'vf0', device.vf[0], { min: .1, max: 100, step: .1 });
    html += field('Target current / die (mA)', 'ma', device.ma, { min: .1, max: 10000, step: .1 });
    html += selectField('Drive circuit', 'drive', device.drive, [['driver', 'External driver / transistor'], ['direct', 'Direct GPIO + series resistors']], true);
  } else {
    html += field('Rated supply (V)', 'voltage', device.voltage, { min: .1, max: 100, step: .1 });
    html += field(device.type === 'strip' ? 'Full load (mA / metre)' : 'Full load (mA / pixel)', 'ma', device.ma, { min: .01, max: 100000, step: 'any' });
    if (device.type === 'strip') {
      html += field('Length (metres)', 'length', device.length, { min: .01, max: 1000, step: .01 });
      html += field('Emitters per metre', 'density', device.density, { min: 1, max: 10000, step: 1 });
    } else {
      html += field(`Addressable pixels (1–${MAX_PIXELS})`, 'count', device.count, { min: 1, max: MAX_PIXELS, step: 1 });
      html += field('Physical LEDs / pixel', 'emitters', device.emitters, { min: 1, max: 100, step: 1 });
      html += selectField('Protocol', 'protocol', device.protocol, [['ws2812', 'WS2812 / compatible'], ['sk6812', 'SK6812'], ['ws2811', 'WS2811'], ['ws2815', 'WS2815 (backup data per datasheet)'], ['apa102', 'APA102 / DotStar'], ['sk9822', 'SK9822'], ['custom', 'Custom one-wire'], ['custom-clocked', 'Custom data + clock']], true);
      html += selectField('Color channels', 'channels', device.channels, [[3, 'RGB'], [4, 'RGBW']]);
      const orders = ['RGB', 'RBG', 'GRB', 'GBR', 'BRG', 'BGR'].flatMap(order => device.channels === 4 ? Array.from({ length: 4 }, (_, i) => order.slice(0, i) + 'W' + order.slice(i)) : [order]);
      html += selectField('Wire color order', 'colorOrder', device.colorOrder ?? (device.channels === 4 ? 'GRBW' : 'GRB'), orders.map(order => [order, order]));
    }
  }
  return html;
}

function routeText(device) {
  const supply = supplyFor(device);
  const rail = supply ? `${escapeHtml(supply.name)} (${fmt(supply.voltage, 1)} V)` : 'Unassigned rail';
  if (device.type === 'single') return device.drive === 'direct' ? 'Anode → GPIO via resistor · cathode → selected GND. Load budgeted on Pico 3V3.' : `Anode / cathode → rated current-limiting driver circuit on ${rail}. GPIO controls driver; ground is shared.`;
  if (device.type === 'rgb') {
    if (device.drive === 'direct') return device.polarity === 'anode' ? 'Common anode → 3V3(OUT), P36 · R/G/B cathodes → GPIO through one resistor each; active-low.' : 'Common cathode → selected GND · R/G/B anodes → GPIO through one resistor each; active-high.';
    return `Common ${device.polarity} → ${device.polarity === 'anode' ? rail + ' positive' : 'driver circuit ground'}; R/G/B → suitable channel drivers and resistors. ${device.polarity === 'anode' ? 'Use low-side drivers.' : 'Use suitable high-side/source drivers.'}`;
  }
  if (device.type === 'strip') return `Strip + → ${rail} positive · strip − → rated low-side MOSFET / driver · supply − → common ground.`;
  return `V+ → ${rail} positive · strip GND → supply − and Pico GND · DIN${clocked(device) ? ' / CIN' : ''} → selected signal pin(s) through compatible level shifting.`;
}

function renderEditor() {
  const device = selectedDevice();
  if (!device) { $('editor').innerHTML = '<div class="empty"><h2>No output selected</h2><p>Add an LED or strip to begin mapping.</p></div>'; return; }
  const load = loadFor(device, supplyFor(device));
  const direct = isBare(device) && device.drive === 'direct';
  const supplyOptions = [['', 'Select a power connection'], ...state.supplies
    .filter(supply => !direct || supply.source === '3v3')
    .map(supply => [supply.id, `${direct ? 'Direct GPIO / 3.3 V budget' : supply.name} · ${supply.voltage} V${supplyAvailable(supply) ? '' : ' (unavailable in current mode)'}`])];
  $('editor').innerHTML = `<div class="panel-heading"><div class="device-heading">${icon(device.type)}<div><div class="eyebrow">02 / Output editor · ${TYPES[device.type].detail}</div><h2>${escapeHtml(device.name)}</h2></div></div><button class="icon-btn" id="remove-device" title="Remove output">Remove</button></div>
    <div class="editor-body"><div class="field-grid">${field('Output name', 'name', device.name, { type: 'text', full: true })}${selectField('Power connection', 'supplyId', device.supplyId ?? '', supplyOptions, true)}</div>
    <section class="section">${sectionTitle('01 / Model', 'Electrical parameters')}<div class="field-grid">${renderElectricalFields(device)}</div><div class="note">Preset values are editable estimates. Current is specified at full load, not multiplied by selected brightness. Bare LED calculations assume a linear/resistive drive (no DC-DC efficiency credit).</div>${load.issues.map(issue => `<div class="note warn">${escapeHtml(issue)}</div>`).join('')}</section>
    <section class="section">${sectionTitle('02 / Connect', 'Lead assignments', '<span class="chip">SELECT → PIN</span>')}<div id="leads" class="leads"></div><div class="rail-route">${routeText(device)}</div>${device.type === 'addressable' ? '<div class="note">Use an appropriate level shifter, especially for 5 V data logic; check the actual protocol and backup-data wiring. GPIO never carries strip power.</div>' : '<div class="note">Use resistors / constant-current drive for bare LEDs and a rated power switch for strips. The map is a signal assignment, not a complete electrical schematic.</div>'}</section>
    <section class="section">${sectionTitle('03 / Output', 'Lighting preview', `<span class="chip">${device.enabled ? 'ON' : 'OFF'}</span>`)}<div class="field-grid"><div class="field"><span>Output state</span><label><input type="checkbox" data-field="enabled" ${device.enabled ? 'checked' : ''}> Enabled</label></div><label class="field"><span>Brightness <b id="brightness-value">${device.brightness}%</b></span><input type="range" data-field="brightness" min="0" max="100" value="${device.brightness}"></label></div><div id="color-controls"></div></section></div>`;
  renderLeads();
  renderColors();
}

function renderLeads() {
  const device = selectedDevice();
  if (!device || !$('leads')) return;
  $('leads').innerHTML = roles(device).map(role => `<div class="lead-row"><button class="lead ${role.key === activeLead ? 'active' : ''}" data-lead="${role.key}" aria-pressed="${role.key === activeLead}"><span><i style="--lead:${role.color}"></i><span>${role.label}<small>${role.detail}</small></span></span><b>${pinLabel(device.pins[role.key])}</b></button><button class="icon-btn clear" data-clear="${role.key}" ${device.pins[role.key] == null ? 'disabled' : ''} aria-label="Clear ${role.label}">×</button></div>`).join('');
}

function renderBoard() {
  const device = selectedDevice();
  const role = device && roles(device).find(item => item.key === activeLead);
  $('mapping-info').innerHTML = role ? `<strong>${escapeHtml(device.name)} / ${role.label}</strong>${role.kind === 'ground' ? 'Choose a standard ground pin. Grounds can be shared; AGND is reserved here.' : role.kind === 'power' ? 'Choose the highlighted supply pin. Power pins can be shared within the calculated budget.' : 'Choose an available GPIO. Occupied pins and overlapping PWM channels are blocked.'}` : '<strong>No lead selected</strong>Choose an output and a lead to begin.';
  const renderPin = pin => {
    const used = pinUse(pin.number, device?.id, role?.key);
    const pwm = device && pwmConflict(pin, device, role);
    const assigned = device && roles(device).some(item => device.pins[item.key] === pin.number);
    const enabled = !!role && pinMatches(pin, role, device) && !used && !pwm;
    const title = used ? `Used by ${used.device.name} / ${used.role.label}` : pwm ? `Shares PWM channel with ${pwm.device.name} / ${pwm.role.label}` : pin.kind === 'system' ? 'Reserved system pin; not an LED power output or GPIO.' : pin.kind === 'power' ? `${pin.name}: selectable only for the matching power connection.` : `${pin.name} — physical pin ${pin.number}`;
    return `<button class="pin ${pin.side} ${pin.kind} ${assigned ? 'assigned' : ''} ${used || pwm ? 'occupied' : ''}" data-pin="${pin.number}" title="${escapeHtml(title)}" aria-label="Physical pin ${pin.number}, ${pin.name}${used ? ', occupied' : ''}" ${enabled ? '' : 'disabled'}><span>${pin.name}</span><span class="pin-num">${pin.number}</span></button>`;
  };
  $('board').innerHTML = `<div class="pin-column">${PINS.filter(pin => pin.side === 'left').map(renderPin).join('')}</div><div class="board-art" aria-hidden="true"><div class="usb"></div><div class="boot"></div><div class="board-label">BOOTSEL</div><div class="chip-art">RP2350<br>MCU</div><div class="board-brand">Pico</div><div class="board-label">2 W</div><div class="radio-art">2.4 GHz<br>WIRELESS</div><div class="antenna"></div><div class="board-label">ANTENNA</div></div><div class="pin-column">${PINS.filter(pin => pin.side === 'right').map(renderPin).join('')}</div>`;
}

function choosePin(number) {
  const device = selectedDevice();
  const role = device && roles(device).find(item => item.key === activeLead);
  const pin = pinAt(number);
  if (!role || !pinMatches(pin, role, device) || pinUse(number, device.id, role.key) || pwmConflict(pin, device, role)) return;
  device.pins[role.key] = number;
  const next = roles(device).find(item => device.pins[item.key] == null);
  if (next) activeLead = next.key;
  renderRack(); renderLeads(); renderBoard(); renderMetrics(); changed();
}

// -----------------------------------------------------------------------------
// Lighting controls: RGBW, individual pixels and group selection
// -----------------------------------------------------------------------------

function renderColors() {
  const device = selectedDevice();
  const host = $('color-controls');
  if (!device || !host) return;
  if (device.type === 'single' || device.type === 'strip') {
    host.innerHTML = `<div class="color-preview"><div class="row" style="gap:12px"><div id="fixed-preview" class="device-icon" style="background:${device.enabled ? `rgba(245,199,109,${device.brightness / 100 * .55})` : '#111923'};border-radius:4px">${icon(device.type)}</div><div><strong>Fixed color output</strong><p class="muted">Physical LED color is fixed; only power and brightness are adjustable.</p></div></div></div>`;
    return;
  }
  const colors = device.type === 'addressable' ? [...selectedPixels].map(i => device.pixels[i]).filter(Boolean) : [device.color];
  const first = colors[0] ?? blankColor();
  const mixed = colors.some(color => colorHex(color) !== colorHex(first));
  const mixedWhite = colors.some(color => color.w !== first.w);
  const white = device.type === 'addressable' && device.channels === 4;
  host.innerHTML = `${device.type === 'rgb' ? `<div class="color-preview row" style="gap:12px"><span id="rgb-preview" class="rgb-preview" style="--pixel:${previewColor(device.color, device)}"></span><div><strong>RGB output</strong><p class="muted">Simulated color and brightness</p></div></div>` : ''}${device.type === 'addressable' ? `<div class="color-preview"><div class="pixel-tools"><button class="small" id="select-all">Select all</button><button class="small" id="select-none">Clear</button><label><input type="checkbox" id="multi-select" ${multiSelect ? 'checked' : ''}> Multi-select</label><span class="mono muted">${colors.length}/${device.count} selected</span></div><div class="pixels" id="pixels">${device.pixels.map((color, i) => `<button class="pixel ${selectedPixels.has(i) ? 'selected' : ''}" data-pixel="${i}" aria-pressed="${selectedPixels.has(i)}" aria-label="Pixel ${i + 1}" style="--pixel:${previewColor(color, device)}"><i></i>${i + 1}</button>`).join('')}</div><div class="note">Click a pixel; Ctrl / ⌘ adds or removes, Shift selects a range. Multi-select also works on touchscreens.</div></div>` : ''}<div class="color-editor"><input type="color" id="color-picker" aria-label="RGB color" value="${colorHex(first)}" ${colors.length ? '' : 'disabled'}><div><div class="field"><span>RGB / Hex ${mixed ? '· MIXED' : ''}</span><input id="hex-color" value="${mixed ? '' : colorHex(first).toUpperCase()}" placeholder="#RRGGBB" maxlength="7" aria-label="Hex color" ${colors.length ? '' : 'disabled'}></div><div class="mono muted" id="rgb-readout">${mixed ? 'Mixed colors' : `R ${first.r} · G ${first.g} · B ${first.b}`}</div>${white ? `<label class="field"><span>White channel ${mixedWhite ? '· MIXED' : ''} <b id="white-value">${mixedWhite ? '—' : first.w}</b></span><input id="white-channel" type="range" min="0" max="255" value="${first.w}" ${colors.length ? '' : 'disabled'}></label>` : ''}</div></div>`;
}

function updateColor(patch) {
  const device = selectedDevice();
  if (!device) return;
  if (device.type === 'rgb') Object.assign(device.color, patch);
  if (device.type === 'addressable') for (const i of selectedPixels) if (device.pixels[i]) Object.assign(device.pixels[i], patch);
  const colors = device.type === 'rgb' ? [device.color] : [...selectedPixels].map(i => device.pixels[i]).filter(Boolean);
  const first = colors[0] ?? blankColor();
  const mixed = colors.some(color => colorHex(color) !== colorHex(first));
  if ('r' in patch) {
    $('color-picker').value = colorHex(first);
    $('hex-color').value = colorHex(first).toUpperCase();
    $('rgb-readout').textContent = `R ${first.r} · G ${first.g} · B ${first.b}`;
  } else if ($('white-value')) $('white-value').textContent = first.w;
  document.querySelectorAll('[data-pixel]').forEach(button => { button.style.setProperty('--pixel', previewColor(device.pixels[Number(button.dataset.pixel)], device)); });
  if ($('rgb-preview')) $('rgb-preview').style.setProperty('--pixel', previewColor(device.color, device));
  if (!mixed && $('rgb-readout')) $('rgb-readout').textContent = `R ${first.r} · G ${first.g} · B ${first.b}`;
  changed();
}

function selectPixel(index, event) {
  if (event.shiftKey) {
    selectedPixels = new Set(Array.from({ length: Math.abs(index - anchorPixel) + 1 }, (_, i) => Math.min(anchorPixel, index) + i));
  } else if (multiSelect || event.ctrlKey || event.metaKey) {
    if (selectedPixels.has(index)) selectedPixels.delete(index); else selectedPixels.add(index);
    anchorPixel = index;
  } else {
    selectedPixels = new Set([index]);
    anchorPixel = index;
  }
  renderColors();
}

// -----------------------------------------------------------------------------
// Power rail UI and status dashboard
// -----------------------------------------------------------------------------

function renderPowerSettings() {
  const power = state.power;
  const shared = power.mode === 'shared';
  const options = [['', 'Choose external supply'], ...state.supplies.filter(supply => supply.source === 'external').map(supply => [supply.id, `${supply.name} · ${supply.voltage} V`])];
  const upstream = upstreamBudget();
  const modeDescription = {
    usb: 'One USB cable feeds Pico, VBUS and the 3.3 V regulator. External LED supplies are unavailable in this mode.',
    shared: 'One external supply feeds VSYS (P39) and LED loads in parallel. VBUS is unavailable. Use suitable power isolation before connecting USB for programming.',
    dedicated: 'USB powers the Pico and its local rails; independent external supplies power other LEDs. Share grounds, not positive rails.'
  }[power.mode];
  $('power-mode').innerHTML = `<div class="field-grid">${selectField('Installation power mode', 'mode', power.mode, POWER_MODES, true, 'power-field')}
    ${shared ? selectField('Supply feeding VSYS (P39)', 'sharedSupplyId', power.sharedSupplyId ?? '', options, true, 'power-field') :
      field('USB source voltage (V)', 'usbVoltage', power.usbVoltage, { min: 4.75, max: 5.25, step: .05, data: 'power-field' }) +
      field('Verified USB input rating (A)', 'usbAmps', power.usbAmps, { min: .001, max: 10, data: 'power-field' }) +
      field('USB headroom (%)', 'usbHeadroom', power.usbHeadroom, { min: 0, max: 95, step: 1, data: 'power-field' })}
    ${field('Pico / Wi-Fi input reserve (mA)', 'picoReserveMa', power.picoReserveMa, { min: 0, max: 5000, data: 'power-field' })}
    ${field('3.3 V path efficiency (%)', 'regulatorEfficiency', power.regulatorEfficiency, { min: 1, max: 100, step: 1, data: 'power-field' })}</div>
    <div class="note">${modeDescription}</div><div class="note warn">Verify the USB source, cable, connector, PCB and regulator limits. Defaults are illustrative planning assumptions, not certified safe ratings. Do not back-feed USB VBUS or connect 12 / 24 V to VSYS.</div>
    <div class="power-topology"><div class="topology-root"><span class="eyebrow">Upstream input</span><strong>${shared ? escapeHtml(upstream.source?.name ?? 'Unassigned external supply') : 'USB · VBUS'}</strong><small>${fmt(upstream.voltage, 2)} V · ${fmt(upstream.usable / 1000, 3)} A usable</small></div>
    <div class="topology-branches"><div><span>Pico + Wi-Fi</span><strong>${fmt(power.picoReserveMa, 0)} mA</strong></div><div><span>${shared ? 'Parallel LED loads' : 'VBUS LED loads'}</span><strong>${fmt(shared ? upstream.external : upstream.vbus, 0)} mA</strong></div><div><span>3V3 + GPIO</span><strong>${fmt(upstream.regulator, 1)} mA</strong><small>${fmt(upstream.regulatorInput, 1)} mA input</small></div></div></div>`;
}

function renderSupplies() {
  renderPowerSettings();
  $('supplies').innerHTML = state.supplies.map(supply => {
    const external = supply.source === 'external';
    const available = supplyAvailable(supply);
    const body = external
      ? `${field('Rail name', 'name', supply.name, { type: 'text', full: true, data: 'supply-field' })}${field('Output voltage (V)', 'voltage', supply.voltage, { min: .1, max: 100, step: .1, data: 'supply-field' })}${field('Supply rating (A)', 'amps', supply.amps, { min: .001, max: 1000, data: 'supply-field' })}${field('Headroom (%)', 'headroom', supply.headroom, { min: 0, max: 95, step: 1, data: 'supply-field' })}${field('Other load reserve (mA)', 'reserveMa', supply.reserveMa, { min: 0, max: 1000000, data: 'supply-field' })}`
      : `${field('Rail voltage (V)', 'voltage', supply.voltage, { disabled: true, data: 'supply-field' })}${field(supply.source === 'vbus' ? 'Verified VBUS path limit (A)' : 'Verified 3.3 V load limit (A)', 'amps', supply.amps, { min: .001, max: supply.source === '3v3' ? .299 : 10, data: 'supply-field' })}`;
    const description = external ? (state.power.sharedSupplyId === supply.id && state.power.mode === 'shared' ? 'Shared upstream supply · VSYS + parallel LED loads' : 'Separate external LED supply') : supply.source === 'vbus' ? 'P40 · USB input; no regulation or current boost' : 'P36 and direct GPIO share the same regulator budget; keep external loading below 300 mA.';

    return `<div class="supply-card" data-supply="${escapeHtml(supply.id)}">${sectionTitle(external ? 'External rail' : 'Built-in Pico rail', escapeHtml(supply.name), external ? `<button class="small" data-remove-supply="${escapeHtml(supply.id)}">Remove</button>` : '<span class="chip">FIXED</span>')}<div class="field-grid">${body}</div><div class="note ${available ? '' : 'warn'}">${description}${available ? '' : ' · unavailable in current mode'}</div></div>`;
  }).join('');
}

function renderPower() {
  const groups = state.supplies.map(supply => {
    const budget = railBudget(supply);
    const over = budget.remaining < 0;
    const percent = budget.usable > 0 ? budget.total / budget.usable * 100 : budget.total ? 100 : 0;
    return `<article class="power-group"><div class="row"><div><h3>${escapeHtml(supply.name)} <span class="chip">${fmt(supply.voltage, 1)} V</span></h3><p class="muted">${fmt(budget.usable / 1000, 3)} A effective capacity · ${escapeHtml(budget.limit)}</p></div><div class="big-number ${over ? 'over' : ''}">${fmt(budget.total / 1000, 3)} A</div></div><div class="bar"><div class="${over ? 'over' : ''}" style="width:${clamp(percent, 0, 100)}%"></div></div><div class="row mono muted"><span>${fmt(percent, 1)}% of usable budget</span><span>${over ? 'OVER BY' : 'REMAINING'} ${fmt(Math.abs(budget.remaining) / 1000, 3)} A · ${fmt(Math.abs(budget.remaining) * supply.voltage / 1000)} W</span></div>${budget.invalid ? '<div class="note warn">One or more loads / rail values are incompatible. Figures are nominal demand only; resolve design checks before relying on capacity.</div>' : ''}${budget.loads.length ? `<div class="table-scroll"><table><thead><tr><th>Output</th><th>Quantity</th><th class="num">Current</th><th class="num">Power</th><th>Extra capacity*</th></tr></thead><tbody>${budget.loads.map(load => `<tr><td>${escapeHtml(load.device.name)}${load.issues.map(issue => `<div class="note warn">${escapeHtml(issue)}</div>`).join('')}</td><td>${load.quantity} ${load.unit}</td><td class="num">${fmt(load.ma / 1000, 3)} A</td><td class="num">${fmt(load.watts)} W</td><td>${capacityText(load, budget)}</td></tr>`).join('')}</tbody></table></div>` : '<div class="note">No outputs assigned to this rail.</div>'}</article>`;
  });
  const unassigned = state.devices.filter(device => !supplyFor(device));
  const upstream = upstreamBudget();
  const upstreamPercent = upstream.usable > 0 ? upstream.total / upstream.usable * 100 : upstream.total ? 100 : 0;
  const upstreamCard = `<article class="power-group upstream-group"><div class="row"><div><h3>Combined input budget <span class="chip">${state.power.mode === 'shared' ? 'VSYS' : 'USB'}</span></h3><p class="muted">Pico reserve + LED loads + conversion loss · counted once</p></div><div class="big-number ${upstream.remaining < 0 ? 'over' : ''}">${fmt(upstream.total / 1000, 3)} A</div></div><div class="bar"><div class="${upstream.remaining < 0 ? 'over' : ''}" style="width:${clamp(upstreamPercent, 0, 100)}%"></div></div><div class="row mono muted"><span>${fmt(upstream.usable / 1000, 3)} A usable</span><span>${upstream.remaining < 0 ? 'OVER BY' : 'REMAINING'} ${fmt(Math.abs(upstream.remaining) / 1000, 3)} A</span></div>${upstream.issues.map(issue => `<div class="note warn">${escapeHtml(issue)}</div>`).join('')}</article>`;
  $('power-results').innerHTML = upstreamCard + groups.join('') + (unassigned.length ? `<div class="note error">Unassigned rail: ${unassigned.map(device => escapeHtml(device.name)).join(', ')}. These outputs are excluded from rail totals.</div>` : '') + '<p class="note">*Extra capacity assumes spending the entire remaining budget on that one output type; values are not additive. Physical LED count is approximate for fixed strips. This does not assess GPIO, driver, thermal, wiring or power-injection limits. Power all configured loads for worst-case sizing, even if preview is off.</p>';
}

function renderMetrics() {
  const pins = new Set(state.devices.flatMap(device => roles(device).filter(role => role.kind === 'gpio' && device.pins[role.key] != null).map(role => device.pins[role.key])));
  const watts = state.supplies.reduce((sum, supply) => sum + railBudget(supply).total * supply.voltage / 1000, 0);
  const issues = configIssues();
  const metrics = [['Outputs', state.devices.length, `${state.supplies.length} power rail(s)`], ['GPIO mapped', `${pins.size}/26`, 'Physical header GPIO'], ['Rated demand', `${fmt(watts)} W`, 'Assigned rails · full load'], ['Design checks', issues.length ? `${issues.length} open` : 'Clear', issues.length ? 'Review wiring & power' : 'Planning checks only']];
  $('metrics').innerHTML = metrics.map(([label, value, detail], index) => `<div class="metric"><div class="eyebrow">${label}</div><strong class="${index === 3 && issues.length ? 'warning' : ''}">${value}</strong><small>${detail}</small></div>`).join('');
}

function renderAll() {
  renderRack(); renderEditor(); renderBoard(); renderSupplies(); renderPower(); renderMetrics();
}

// -----------------------------------------------------------------------------
// Persistence / portable firmware reference
// -----------------------------------------------------------------------------

function payload() {
  return {
    schemaVersion: 3, board: 'pico2_w',
    power: { ...state.power, picoInputPin: state.power.mode === 'shared' ? 39 : null },
    supplies: state.supplies.map(supply => ({ ...supply })),
    outputs: state.devices.map(device => {
      const common = { id: device.id, type: device.type, name: device.name, supplyId: device.supplyId, enabled: device.enabled, brightness: device.brightness, preset: device.preset,
        powerConnection: isBare(device) && device.drive === 'direct' ? 'gpio' : supplyFor(device)?.source ?? null,
        pins: Object.fromEntries(roles(device).map(role => { const pin = pinAt(device.pins[role.key]); return [role.key, pin ? { physical: pin.number, gpio: pin.gpio } : null]; })) };
      if (isBare(device)) return { ...common, drive: device.drive, ...(device.type === 'rgb' ? { polarity: device.polarity, color: { ...device.color } } : {}), forwardVoltageV: device.vf.slice(0, device.type === 'rgb' ? 3 : 1), currentMaPerDie: device.ma };
      if (device.type === 'strip') return { ...common, voltage: device.voltage, currentMaPerMetre: device.ma, lengthMetres: device.length, emittersPerMetre: device.density };
      return { ...common, voltage: device.voltage, currentMaPerPixel: device.ma, protocol: device.protocol, channels: device.channels, colorOrder: device.colorOrder ?? (device.channels === 4 ? 'GRBW' : 'GRB'), count: device.count, emittersPerPixel: device.emitters, leds: device.pixels.map(color => device.channels === 4 ? { ...color } : { r: color.r, g: color.g, b: color.b }) };
    })
  };
}

function setStatus(message, kind = '') {
  $('status').textContent = message;
  $('status').className = `status ${kind}`;
}

function changed() {
  setStatus('Unsaved changes · prototype only; hardware is not connected.');
}

function applyPreview() {
  const issues = configIssues();
  if (issues.length) { setStatus(`Preview not applied: ${issues[0]}${issues.length > 1 ? ` (+${issues.length - 1} other checks)` : ''}`, 'bad'); return; }
  console.info('PLED preview payload', payload());
  setStatus('Configuration validated locally and applied to preview state only. No device command sent.', 'good');
}

function saveLayout() {
  try {
    localStorage.setItem(STORAGE_KEY, JSON.stringify(state));
    setStatus('Layout saved in this browser. This does not write to the Pico or LittleFS.', 'good');
  } catch (error) { setStatus(`Browser storage unavailable: ${error.message}. Export JSON instead.`, 'bad'); }
}

function exportLayout() {
  const blob = new Blob([JSON.stringify(payload(), null, 2)], { type: 'application/json' });
  const url = URL.createObjectURL(blob);
  const link = document.createElement('a');
  link.href = url; link.download = 'pled-layout.json'; link.click();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
  setStatus('JSON exported. Pin numbers and GPIO indices are both included; unfinished layouts may contain null assignments.', 'good');
}

function migrateLayout(saved) {
  const oldRails = saved.supplies;
  const builtIn = boardRails();
  const mapping = new Map();

  for (const rail of oldRails) {
    const replacement = builtIn.find(item => item.source === rail.source);
    if (!replacement) continue;
    mapping.set(rail.id, replacement.id);
    const previousLimit = ratedBudget(rail) / 1000;
    replacement.amps = Math.max(.001, Math.min(replacement.amps, previousLimit));
  }

  const external = oldRails.filter(rail => rail.source === 'external');
  state = { schemaVersion: 3, board: 'pico2_w', power: newPowerConfig(), supplies: [...builtIn, ...external], devices: saved.devices };
  if (external.length) state.power.mode = 'dedicated';

  for (const device of state.devices) {
    if (mapping.has(device.supplyId)) device.supplyId = mapping.get(device.supplyId);
    if (isBare(device) && device.drive === 'direct') device.supplyId = REGULATOR_RAIL_ID;
    syncPowerPin(device);
  }

  migrationMessage = 'Previous layout migrated; external assignments preserved. Review new shared power budget, built-in limits and mode before applying.';
}

function loadLayout() {
  try {
    const saved = JSON.parse(localStorage.getItem(STORAGE_KEY) ?? 'null');
    if (saved?.schemaVersion === 3 && saved.power && Array.isArray(saved.devices) && Array.isArray(saved.supplies) && saved.supplies.some(supply => supply.id === USB_RAIL_ID) && saved.supplies.some(supply => supply.id === REGULATOR_RAIL_ID)) {
      state = saved;
      return;
    }

    const legacy = JSON.parse(localStorage.getItem(LEGACY_STORAGE_KEY) ?? 'null');
    if (legacy?.schemaVersion === 2 && Array.isArray(legacy.devices) && Array.isArray(legacy.supplies)) {
      migrateLayout(legacy);
      return;
    }
  } catch (error) {
    console.warn('Unable to load local layout', error);
  }

  const device = newDevice('addressable');
  device.name = 'RGBW strip 1';
  device.pins = { data: 9, power: 40, ground: 38 }; // GP6, VBUS and GND.
  state.devices.push(device);
}

// -----------------------------------------------------------------------------
// Event delegation and validation
// -----------------------------------------------------------------------------

function changeDeviceField(input) {
  const device = selectedDevice();
  if (!device) return;
  const key = input.dataset.field;
  const isNumber = input.type === 'number' || input.type === 'range' || key === 'channels';
  if (input.type === 'number' && !input.checkValidity()) { input.reportValidity(); renderEditor(); return; }
  let value = input.type === 'checkbox' ? input.checked : isNumber ? Number(input.value) : input.value;
  if (key === 'name') value = value.trim() || TYPES[device.type].name;
  if (key === 'preset') applyPreset(device, value);
  else if (/^vf[0-2]$/.test(key)) { device.vf[Number(key[2])] = value; device.preset = 'custom'; }
  else {
    if (key === 'count') {
      value = clamp(Math.round(value), 1, MAX_PIXELS);
      device.pixels = Array.from({ length: value }, (_, i) => device.pixels[i] ?? blankColor());
      selectedPixels = new Set([...selectedPixels].filter(i => i < value));
      anchorPixel = clamp(anchorPixel, 0, value - 1);
    }
    device[key] = value;
    if (['voltage', 'ma', 'density', 'protocol', 'channels', 'emitters', 'polarity'].includes(key)) device.preset = 'custom';
    if (key === 'channels') {
      device.colorOrder = value === 4 ? 'GRBW' : 'GRB';
      if (value === 3) device.pixels.forEach(pixel => { pixel.w = 0; });
    }
    if (key === 'protocol' || key === 'channels') cleanPins(device);
    if (key === 'drive' && value === 'direct' && isBare(device)) {
      device.supplyId = REGULATOR_RAIL_ID;
      if (device.ma > 4) { device.ma = 4; device.preset = 'custom'; }
    }
  }
  if (['supplyId', 'drive', 'polarity', 'preset'].includes(key)) syncPowerPin(device);
  if (!roles(device).some(role => role.key === activeLead)) activeLead = roles(device)[0].key;
  renderAll(); changed();
}

function changeSupplyField(input) {
  const supply = state.supplies.find(item => item.id === input.closest('[data-supply]')?.dataset.supply);
  if (!supply) return;
  const key = input.dataset.supplyField;
  if (input.type === 'number' && !input.checkValidity()) { input.reportValidity(); renderSupplies(); return; }
  if (supply.source !== 'external' && key !== 'amps') return;
  const value = input.type === 'number' ? Number(input.value) : input.value;
  supply[key] = key === 'name' ? value.trim() || 'DC rail' : value;
  renderAll(); changed();
}

function changePowerField(input) {
  const key = input.dataset.powerField;
  if (input.type === 'number' && !input.checkValidity()) { input.reportValidity(); renderSupplies(); return; }
  state.power[key] = input.type === 'number' ? Number(input.value) : input.value || null;
  state.supplies.find(supply => supply.id === USB_RAIL_ID).voltage = state.power.usbVoltage;

  if (key === 'mode' && state.power.mode === 'shared') {
    let source = state.supplies.find(supply => supply.id === state.power.sharedSupplyId && supply.source === 'external');
    if (!source) {
      source = state.supplies.find(supply => supply.source === 'external' && supply.voltage >= 1.8 && supply.voltage <= 5.5);
      if (!source) { source = newSupply('Shared 5 V supply'); state.supplies.push(source); }
      state.power.sharedSupplyId = source.id;
    }
  }

  // Do not silently rewire existing outputs when the installation mode changes.
  renderAll(); changed();
}

function wireEvents() {
  document.addEventListener('click', event => {
    const button = event.target.closest('button');
    if (!button || button.disabled) return;
    const data = button.dataset;
    if (data.tab) {
      document.querySelectorAll('[data-tab]').forEach(tab => { const active = tab.dataset.tab === data.tab; tab.classList.toggle('active', active); tab.setAttribute('aria-pressed', active); });
      $('layout').hidden = data.tab !== 'layout'; $('power').hidden = data.tab !== 'power';
    } else if (data.add) addDevice(data.add);
    else if (data.device) selectDevice(state.devices.find(device => device.id === data.device));
    else if (data.lead) { activeLead = data.lead; renderLeads(); renderBoard(); }
    else if (data.clear) { delete selectedDevice().pins[data.clear]; activeLead = data.clear; renderAll(); changed(); }
    else if (data.pin) choosePin(Number(data.pin));
    else if (data.pixel !== undefined) selectPixel(Number(data.pixel), event);
    else if (data.removeSupply) {
      if (state.devices.some(device => device.supplyId === data.removeSupply)) { setStatus('Reassign outputs before removing their power rail.', 'bad'); return; }
      if (state.power.mode === 'shared' && state.power.sharedSupplyId === data.removeSupply) { setStatus('Select another VSYS supply before removing this rail.', 'bad'); return; }
      state.supplies = state.supplies.filter(supply => supply.id !== data.removeSupply || supply.source !== 'external');
      if (state.power.sharedSupplyId === data.removeSupply) state.power.sharedSupplyId = null;
      renderAll(); changed();
    } else if (button.id === 'remove-device') {
      state.devices = state.devices.filter(device => device.id !== selectedId); selectDevice(state.devices[0]); changed();
    } else if (button.id === 'select-all') { selectedPixels = new Set(selectedDevice().pixels.map((_, i) => i)); renderColors(); }
    else if (button.id === 'select-none') { selectedPixels.clear(); renderColors(); }
    else if (button.id === 'add-supply') { state.supplies.push(newSupply(`External rail ${state.supplies.length + 1}`)); renderAll(); changed(); }
    else if (button.id === 'apply') applyPreview();
    else if (button.id === 'save') saveLayout();
    else if (button.id === 'export') exportLayout();
  });

  document.addEventListener('change', event => {
    const input = event.target;
    if (input.dataset.field) changeDeviceField(input);
    else if (input.dataset.supplyField) changeSupplyField(input);
    else if (input.dataset.powerField) changePowerField(input);
    else if (input.id === 'multi-select') multiSelect = input.checked;
    else if (input.id === 'hex-color') {
      const hex = input.value.trim();
      if (/^#?[0-9a-f]{6}$/i.test(hex)) updateColor(fromHex(hex.startsWith('#') ? hex : '#' + hex));
      else { setStatus('Enter a valid six-digit hexadecimal color.', 'bad'); renderColors(); }
    }
    else if (input.id === 'color-picker' || input.id === 'white-channel') renderColors();
  });

  document.addEventListener('input', event => {
    const input = event.target;
    if (input.id === 'color-picker') updateColor(fromHex(input.value));
    else if (input.id === 'white-channel') updateColor({ w: Number(input.value) });
    else if (input.dataset.field === 'brightness') {
      const device = selectedDevice(); device.brightness = Number(input.value); $('brightness-value').textContent = `${device.brightness}%`;
      if ($('rgb-preview')) $('rgb-preview').style.setProperty('--pixel', previewColor(device.color, device));
      if ($('fixed-preview')) $('fixed-preview').style.background = device.enabled ? `rgba(245,199,109,${device.brightness / 100 * .55})` : '#111923';
      document.querySelectorAll('[data-pixel]').forEach(button => button.style.setProperty('--pixel', previewColor(device.pixels[Number(button.dataset.pixel)], device)));
      changed();
    }
  });
}

loadLayout();
wireEvents();
selectDevice(state.devices[0]);
if (migrationMessage) setStatus(migrationMessage);
