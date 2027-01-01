import { defineConfig } from 'vitepress'

export default defineConfig({
  title: 'Fleeb Engine',
  description: 'A modernized, cross-platform DagorEngine foundation and Fleeb Studio.',
  base: '/DagorEngine/',
  cleanUrls: true,
  outDir: '../../dist',
  lastUpdated: true,
  ignoreDeadLinks: [
    // Sphinx builds separately into dist/reference/ in the same deploy job.
    /^\/DagorEngine\/reference(?:\/|$)/,
  ],
  themeConfig: {
    search: { provider: 'local' },
    nav: [
      { text: 'Engine', link: '/getting-started' },
      { text: 'Studio', link: '/studio' },
      { text: 'Plugins', link: '/plugins' },
      { text: 'Reliability', link: '/reliability' },
      { text: 'Legacy API Reference', link: '/reference/' },
    ],
    sidebar: [
      {
        text: 'Fleeb Engine',
        items: [
          { text: 'Overview', link: '/' },
          { text: 'Getting started', link: '/getting-started' },
          { text: 'Plugins and ABI', link: '/plugins' },
          { text: 'Reliability', link: '/reliability' },
          { text: 'Attribution', link: '/attribution' },
        ],
      },
      {
        text: 'Fleeb Studio',
        items: [
          { text: 'Editor design', link: '/studio' },
          {
            text: 'Style guide',
            link: 'https://github.com/flushwhy/DagorEngine/blob/main/prog/tools/dagorStudio/STYLE_GUIDE.md',
          },
        ],
      },
      {
        text: 'Legacy upstream reference',
        items: [
          { text: 'Legacy API Reference', link: '/reference/' },
          { text: 'DagorEngine / War Thunder / daNetGame', link: '/reference/' },
        ],
      },
    ],
    socialLinks: [
      { icon: 'github', link: 'https://github.com/flushwhy/DagorEngine' },
    ],
    footer: {
      message: 'Built on the DagorEngine foundation by Gaijin Entertainment.',
      copyright: 'See NOTICE.md and the original BSD-3-Clause LICENSE.',
    },
  },
  // Optional Algolia DocSearch can be configured here later.
})