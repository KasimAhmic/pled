import { defineConfig } from 'vitest/config';

export default defineConfig({
  test: {
    include: ['web/**/*.test.ts'],
    coverage: { enabled: true, provider: 'v8', reportsDirectory: 'build/coverage', include: ['web/**/*.ts'] },
  },
});
