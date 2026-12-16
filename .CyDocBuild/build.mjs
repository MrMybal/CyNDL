import { readFileSync } from 'node:fs'
import { execFileSync } from 'node:child_process'
import { dirname, resolve } from 'node:path'
import { fileURLToPath } from 'node:url'

const workspace = dirname(fileURLToPath(import.meta.url))
const tool = resolve(process.argv[2] ?? '../CyDoc')
const pkg = JSON.parse(readFileSync(resolve(tool, 'package.json'), 'utf8'))
if (pkg.name !== 'cydoc' || pkg.version !== '0.2.0') throw new Error('CyDoc 0.2.0 required')
for (const action of ['build', 'check']) {
  execFileSync(process.execPath, [resolve(tool, 'tools/cli.mjs'), action, 'cydoc.config.json'],
    { cwd: workspace, stdio: 'inherit' })
}
const report = JSON.parse(readFileSync(resolve(workspace, '../Documentation/DocData/translation-report.json'), 'utf8'))
if (report.missing.length || report.outdated.length || report.untracked.length || !report.current)
  throw new Error('Translate all pages before distributing the manual')
