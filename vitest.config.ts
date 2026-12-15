import { platform } from 'node:os';

import { defineConfig } from 'vitest/config';

export default defineConfig({
  test: {
    globals: true,
    coverage: {
      enabled: true,
      provider: 'v8',
      thresholds: {
        'src/util/*': {
          branches: 100,
          functions: 100,
          lines: 100,
          statements: 100,
        },
      },
    }
  },
});
