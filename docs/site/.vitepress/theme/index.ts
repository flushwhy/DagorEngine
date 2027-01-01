import DefaultTheme from 'vitepress/theme'
import XmakeBuilder from '../../components/XmakeBuilder.vue'
import './custom.css'

export default {
  extends: DefaultTheme,
  enhanceApp({ app }) {
    app.component('XmakeBuilder', XmakeBuilder)
  },
}