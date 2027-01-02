// Commits samples in a temporary repository to see that tools/githooks/commit-msg asks for a check
// when it should, and only then.
//
//   node tools/Test-CommitMessageHook.mjs
import { execFileSync, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const hook = path.join(path.dirname(fileURLToPath(import.meta.url)), 'githooks', 'commit-msg');
const repo = fs.mkdtempSync(path.join(os.tmpdir(), 'commit-msg-'));
const env = { ...process.env, GIT_CONFIG_GLOBAL: path.join(repo, 'none'), GIT_CONFIG_NOSYSTEM: '1' };
for (const name of Object.keys(env)) if (/^GIT_(DIR|INDEX_FILE|WORK_TREE|PREFIX)$/.test(name)) delete env[name];
const git = (...args) => execFileSync('git', args, { cwd: repo, env, encoding: 'utf8', stdio: 'pipe' });

let count = 0;
const change = files => {
    for (const file of files) {
        fs.mkdirSync(path.dirname(path.join(repo, file)), { recursive: true });
        fs.writeFileSync(path.join(repo, file), `${++count}\n`);
        git('add', file);
    }
};
const commit = (message, ...args) => spawnSync('git', ['commit', '-m', message, ...args], { cwd: repo, env, encoding: 'utf8' }).status === 0;

const code = 'src/cascadia/TerminalApp/Tab.cpp';
const samples = [
    // message, files, accepted
    ['Tabs: closing one no longer crashes the window', [code], false],
    ['Settings: opening them no longer ends Mullion', [code], false],
    ['Link card: a long description no longer closes the app', [code], false],
    ['Tabs: the picture goes after the click\n\nIt took every window down with 0xc000027b.', [code], false],
    ['Tabs: no more stack overflow\n\nNo-check:', [code], false],
    ['Tabs: no more stack overflow\n\nNo-check: it depends on the order in which XAML lays out', [code], true],
    ['Tabs: closing one no longer crashes the window', [code, 'tools/Check-CrashShapes.mjs'], true],
    ['Tabs: closing one no longer crashes the window', [code, 'src/cascadia/UnitTests_Control/TabTests.cpp'], true],
    ['Tabs: closing one no longer crashes the window', [code, 'src/terminal/adapter/ut_adapter/adapterTest.cpp'], true],
    ['Tabs: closing one no longer crashes the window', [code, 'tools/input-check/steps.ps1'], true],
    ['Tabs: closing one no longer crashes the window', [code, 'doc/troubleshooting.md'], false],
    ['Site: the crash fix is in the download', ['docs/index.html'], true],
    ['Crash records: one line for each window', [code], true],
    ['A printed directory cannot send Mullion to another machine', [code], true],
    ['fixup! Tabs: closing one no longer crashes the window', [code], true],
    ['Tab row: the count is easier to read', [code], true],
];

const wrong = [];
const expect = (what, accepted, wanted) => {
    if (accepted !== wanted) wrong.push(`${what.replace(/\n+/g, ' / ')}: ${accepted ? 'accepted' : 'refused'}`);
    return 1;
};
let looked = 0;
try {
    git('init', '-q', '-b', 'main');
    git('config', 'user.name', 'Sample');
    git('config', 'user.email', 'sample@example.com');
    fs.mkdirSync(path.join(repo, 'hooks'));
    fs.copyFileSync(hook, path.join(repo, 'hooks', 'commit-msg'));
    fs.chmodSync(path.join(repo, 'hooks', 'commit-msg'), 0o755);
    git('config', 'core.hooksPath', 'hooks');

    change([code]);
    looked += expect('the first commit of all', commit('Start'), true);
    git('tag', 'start');
    for (const [message, files, wanted] of samples) {
        // Each on its own: with the subject of the commit before it, one would pass for an amend.
        git('reset', '-q', '--hard', 'start');
        change(files);
        looked += expect(`${message} [${files.join(', ')}]`, commit(message), wanted);
    }
    git('reset', '-q', '--hard', 'start');

    // Committed by path, as AGENTS.md asks for: the check is staged, and stays behind.
    change([code, 'tools/Check-CrashShapes.mjs']);
    looked += expect('a fix committed by path without its check', commit('Panes: no crash on closing', '--', code), false);
    looked += expect('a fix committed by path with its check', commit('Panes: no crash on closing', '--', code, 'tools/Check-CrashShapes.mjs'), true);
    git('reset', '-q', '--hard', 'start');

    // Its check is in the commit already, so an amend that adds only code is fine.
    const fix = 'Panes: closing one no longer crashes the window';
    change([code, 'tools/Check-CrashShapes.mjs']);
    commit(fix);
    change([code]);
    looked += expect('amending a fix that has its check', commit(fix, '--amend'), true);
    looked += expect('rewording a fix that has its check', commit('Panes: closing one is no crash any more', '--amend'), true);

    // The branch was asked; the merge isn't.
    git('checkout', '-q', '-b', 'other');
    change(['src/other.cpp']);
    commit('Other');
    git('checkout', '-q', 'main');
    change([code]);
    commit('Main');
    looked += expect('a merge', spawnSync('git', ['merge', '--no-ff', '-m', 'Merge the crash fixes', 'other'], { cwd: repo, env }).status === 0, true);
}
finally {
    fs.rmSync(repo, { recursive: true, force: true });
}

for (const one of wrong) console.log(`FAIL: ${one}`);
console.log(`${looked} sample commits, ${wrong.length} judged wrong.`);
process.exit(wrong.length || looked < samples.length ? 1 : 0);
