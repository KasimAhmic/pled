// @vitest-environment happy-dom
import { readFileSync } from 'node:fs';

import { afterAll, expect, it, vi } from 'vitest';

import { empty, offline } from './schema';

afterAll(() => {
  vi.unstubAllGlobals();
  vi.useRealTimers();
});

it('edits the live workspace, renders wiring, and sends the edited snapshot', async () => {
  vi.useFakeTimers();
  document.body.innerHTML = readFileSync('web/index.html', 'utf8').split('<body>')[1]!.split('</body>')[0]!;
  const fetcher = vi
    .fn<typeof fetch>()
    .mockResolvedValueOnce(Response.json(offline))
    .mockResolvedValueOnce(Response.json(empty()));
  vi.stubGlobal('fetch', fetcher);
  await import('./app');
  await vi.waitFor(() => expect(document.getElementById('status')?.textContent).toContain('Connected'));

  const click = (label: string, root: ParentNode = document) => {
    const button = [...root.querySelectorAll('button')].find((element) => element.textContent === label);
    expect(button, label).toBeDefined();
    button!.click();
  };

  const control = (label: string) => {
    const wrap = [...document.querySelectorAll('label')].find(
      (element) => element.firstChild?.textContent === label,
    );
    const input = wrap?.querySelector('input,select') as HTMLInputElement | HTMLSelectElement | null;
    expect(input, label).toBeTruthy();

    return input!;
  };

  const change = (input: HTMLInputElement | HTMLSelectElement, value: string) => {
    input.value = value;

    input.dispatchEvent(new Event('change', { bubbles: true }));
  };

  change(control('Output type'), 'sk6812');
  click('Add output');
  change(control('Output name'), 'Shelf lights');
  change(control('Installation timezone'), 'Australia/Lord_Howe');
  change(control('Output policy'), 'daily');
  change(control('Turn on at'), '19:45');
  change(control('Global policy'), 'off');
  expect(document.querySelector('#editor')?.textContent).toContain('global policy currently controls');
  change(control('Logical pixels'), '6');
  change(control('Data'), '6');
  expect(document.querySelectorAll('#preview button')).toHaveLength(6);
  expect(document.querySelector('#board')?.textContent).toContain('GP6 · Shelf lights Data');
  click('2', document.querySelector('#preview')!);
  expect(document.querySelector('.scope-list [aria-pressed="true"]')?.textContent).toBe('Pixel 2');
  click('Whole output');
  expect(document.querySelector('#editor')?.textContent).not.toMatch(/Period|Duration|Repeats/);
  click('Add segment');
  change(control('Segment length'), '2');
  click('Add segment');
  change(control('First pixel'), '3');
  change(control('Segment length'), '2');
  click('Add segment');
  click('Segment 2 · 3–4');
  expect(control('First pixel').value).toBe('3');
  expect(control('Segment length').value).toBe('2');
  change(control('First pixel'), '1');
  expect(control('First pixel').value).toBe('3');
  change(control('Effect'), 'sequence');
  click('Add keyframe');
  expect([...document.querySelectorAll('.color-card legend')].map((legend) => legend.textContent)).toEqual([
    'Color 1',
    'Color 2',
  ]);
  change(document.querySelector<HTMLInputElement>('.color-card input[type="color"]')!, '#123456');
  change(control('White (0–255)'), '42');
  click('Duplicate');
  expect(document.querySelectorAll('#rack button').length).toBeGreaterThanOrEqual(3);
  click('Remove');
  click('Wiring & power');
  expect(document.querySelectorAll('.topology-options button small')).toHaveLength(3);
  expect(
    [...document.querySelectorAll('#calculator label')].every((label) => label.querySelector('small')),
  ).toBe(true);
  expect(document.getElementById('power')?.hidden).toBe(false);
  expect(document.getElementById('calculator')?.textContent).toContain('maximum');
  click('Outputs');

  fetcher.mockResolvedValueOnce(Response.json({ status: 'applied' }));

  click('Apply');
  await vi.waitFor(() => expect(document.getElementById('status')?.textContent).toContain('Applied in RAM'));
  const sent = JSON.parse(String(fetcher.mock.calls.at(-1)?.[1]?.body));
  expect(sent.timeZone).toBe('Australia/Lord_Howe');
  expect(sent.globalSchedule).toEqual({ mode: 'off' });
  expect(sent.outputs[0].schedule).toEqual({ mode: 'daily', onMinute: 1185, offMinute: 0 });
  expect(sent.outputs).toHaveLength(1);
  expect(sent.regions[0].first).toBe(2);
  expect(sent.outputs[0].name).toBe('Shelf lights');
  expect(
    sent.regions.slice(1).map((region: { first: number; count: number }) => [region.first, region.count]),
  ).toEqual([
    [0, 2],
    [3, 2],
    [2, 1],
  ]);
  expect(sent.regions[2].effect.steps[0]).toEqual([18, 52, 86, 42]);
  expect(sent.outputs[0].pins).toEqual([6]);

  fetcher.mockResolvedValueOnce(Response.json({ status: 'saved' }));

  click('Save');
  await vi.waitFor(() => expect(document.getElementById('status')?.textContent).toContain('Saved on device'));
  fetcher.mockResolvedValueOnce(Response.json(offline)).mockResolvedValueOnce(Response.json(sent));
  click('Connect');
  await vi.waitFor(() => expect(document.querySelector('#connect')?.hasAttribute('disabled')).toBe(false));
  click('Segment 2 · 3–4');
  expect(control('Segment length').value).toBe('2');
  expect(control('Turn on at').value).toBe('19:45');
  expect(control('RGB').value).toBe('#123456');
});
