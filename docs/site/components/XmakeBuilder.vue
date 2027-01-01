<script setup lang="ts">
import { computed, ref } from 'vue'

type Platform = 'macos' | 'windows' | 'linux'

const platform = ref<Platform>('macos')
const plugins = ref({
  plugin_enet: false,
  plugin_steamaudio: false,
  plugin_rive: false,
})

const platformOptions: { value: Platform; label: string; target: string }[] = [
  { value: 'macos', label: 'macOS ARM64', target: 'macosx' },
  { value: 'windows', label: 'Windows x86_64', target: 'windows' },
  { value: 'linux', label: 'Linux x86_64', target: 'linux' },
]

const selectedPlatform = computed(
  () => platformOptions.find((item) => item.value === platform.value)!,
)

const configureCommand = computed(() => {
  const arch = platform.value === 'windows' ? 'x64' : platform.value === 'macos' ? 'arm64' : 'x86_64'
  const enabledPlugins = Object.entries(plugins.value)
    .filter(([, enabled]) => enabled)
    .map(([name]) => '--' + name + '=yes')

  return [
    'xmake f -y',
    '-p ' + selectedPlatform.value.target,
    '-a ' + arch,
    ...enabledPlugins,
  ].join(' ')
})

const commands = computed(() => [
  { title: 'Configure', command: configureCommand.value },
  { title: 'Build Fleeb Studio', command: 'xmake build dagor-studio' },
  { title: 'Run self-tests', command: 'dagor-studio --self-test' },
])

async function copyCommand(command: string) {
  try {
    await navigator.clipboard.writeText(command)
  } catch {
    // The command remains selectable if clipboard access is blocked.
  }
}
</script>

<template>
  <section class="xmake-builder" aria-labelledby="xmake-builder-title">
    <h3 id="xmake-builder-title">Build command helper</h3>
    <p>Choose a target. Add only the plugins you want to enable.</p>

    <strong>Operating system</strong>
    <div class="choice-row" role="group" aria-label="Operating system">
      <button
        v-for="item in platformOptions"
        :key="item.value"
        type="button"
        :aria-pressed="platform === item.value"
        @click="platform = item.value"
      >
        {{ item.label }}
      </button>
    </div>

    <strong>Optional plugins</strong>
    <label class="plugin-option">
      <input v-model="plugins.plugin_enet" type="checkbox">
      <span><code>plugin_enet</code><small>Off by default. Enable only when needed.</small></span>
    </label>
    <label class="plugin-option">
      <input v-model="plugins.plugin_steamaudio" type="checkbox">
      <span><code>plugin_steamaudio</code><small>Headless miniaudio; Steam Audio SDK is optional.</small></span>
    </label>
    <label class="plugin-option">
      <input v-model="plugins.plugin_rive" type="checkbox">
      <span><code>plugin_rive</code><small>Headless RGBA overlay; rive-cpp is optional.</small></span>
    </label>

    <div v-for="item in commands" :key="item.title" class="command-block">
      <div class="command-heading">
        <span>{{ item.title }}</span>
        <button type="button" @click="copyCommand(item.command)">Copy</button>
      </div>
      <code>{{ item.command }}</code>
    </div>
    <p><small>
      The six optional GPU SDK flags are separate and stay off unless configured.
      See <a href="https://github.com/flushwhy/DagorEngine/blob/main/BUILD_XMAKE.md">BUILD_XMAKE.md</a>.
    </small></p>
  </section>
</template>