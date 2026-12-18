import { type Color, type Effect } from './schema';

export function preview(
  effect: Effect,
  elapsedMs: number,
  pixel: number,
  count: number,
  global: number,
): Color {
  const period = effect.period ?? 1000,
    phase = elapsedMs % period;

  if (!count) {
    return [0, 0, 0, 0];
  }

  const color: Color = [...effect.color];
  let gain = (((effect.brightness ?? 255) / 255) * global) / 255;

  const mix = (fromColor: Color, toColor: Color, fraction: number) => {
    for (const channelIndex of [0, 1, 2, 3] as const) {
      color[channelIndex] = Math.round(
        fromColor[channelIndex] * (1 - fraction) + toColor[channelIndex] * fraction,
      );
    }
  };

  const palette = (colors: Color[], position: number) => {
    const index = Math.floor(position);
    const currentColor = colors[index % colors.length],
      nextColor = colors[(index + 1) % colors.length];

    if (currentColor && nextColor) {
      mix(currentColor, nextColor, position - index);
    }
  };

  switch (effect.kind) {
    case 'static': {
      break;
    }

    case 'blink': {
      if (2 * phase >= period) {
        gain = 0;
      }

      break;
    }

    case 'fade': {
      mix(effect.color, effect.target ?? [0, 0, 0, 0], (2 * Math.min(phase, period - phase)) / period);
      break;
    }

    case 'rainbow': {
      palette(
        [
          [255, 0, 0, 0],
          [255, 255, 0, 0],
          [0, 255, 0, 0],
          [0, 255, 255, 0],
          [0, 0, 255, 0],
          [255, 0, 255, 0],
        ],
        (phase * 6) / period,
      );
      break;
    }

    case 'sequence': {
      if (effect.steps?.length) {
        palette(effect.steps, (phase * effect.steps.length) / period);
      }

      break;
    }

    case 'chase': {
      const distance = (Math.floor((phase * count) / period) + count - pixel) % count;
      gain *= distance > 16 ? 0 : ((effect.trail ?? 128) / 255) ** distance;
      break;
    }
  }

  for (const channelIndex of [0, 1, 2, 3] as const) {
    color[channelIndex] = Math.round(color[channelIndex] * gain);
  }

  return color;
}
