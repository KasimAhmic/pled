import { type Caps, type Config, capabilities, check, empty, offline, parseConfig } from './schema';

export class DeviceSession {
  draft: Config = empty();
  caps: Caps = structuredClone(offline);
  active = '';
  private wireSnapshot = '';
  saved = false;
  connected = false;
  busy = false;
  message = 'Offline preview';

  constructor(private readonly request: typeof fetch = (input, init) => fetch(input, init)) {}

  get dirty() {
    return JSON.stringify(this.draft) !== this.active;
  }

  private async read(route: string, body?: string): Promise<string> {
    const options: RequestInit = { cache: 'no-store', signal: AbortSignal.timeout(10000) };

    if (body !== undefined) {
      Object.assign(options, {
        method: 'POST',
        headers: { 'Content-Type': 'application/json', 'X-PLED': '1' },
        body,
      });
    }

    let result: Response;

    try {
      result = await this.request('/api/v1/' + route, options);
    } catch (error) {
      this.connected = false;
      throw error;
    }

    const text = await result.text();
    check(result.ok, 'HTTP ' + result.status + ' ' + text.slice(0, 180));

    return text;
  }

  async connect() {
    const caps = capabilities(JSON.parse(await this.read('capabilities')));
    const original = await this.read('config');
    const config = parseConfig(original, caps);
    this.wireSnapshot = original;
    this.caps = caps;

    // Preserve edits made while disconnected, including when retrying discovery.
    if (!this.dirty || (!this.active && JSON.stringify(this.draft) === JSON.stringify(empty()))) {
      this.draft = config;
    }

    this.active = JSON.stringify(config);
    this.saved = caps.saved;
    this.connected = true;
    this.message = this.saved ? 'Saved on device' : 'Applied in RAM';
  }

  async apply() {
    check(this.connected, 'Connect to the device before applying.');
    const snapshot = JSON.stringify(this.draft);
    parseConfig(snapshot, this.caps);
    const reply: unknown = JSON.parse(await this.read('apply', snapshot));
    check(
      typeof reply === 'object' && reply !== null && 'status' in reply && reply.status === 'applied',
      'Unexpected Apply response.',
    );
    this.active = snapshot;
    this.wireSnapshot = snapshot;
    this.saved = false;
    this.message = 'Applied in RAM';
  }

  async save() {
    check(this.connected && !this.dirty, 'Apply edits before saving.');
    const reply: unknown = JSON.parse(await this.read('save', this.wireSnapshot));
    check(
      typeof reply === 'object' && reply !== null && 'status' in reply && reply.status === 'saved',
      'Unexpected Save response.',
    );
    this.saved = true;
    this.message = 'Saved on device';
  }
}
