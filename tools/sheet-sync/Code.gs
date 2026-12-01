/**
 * Parodius translation: Google Sheet -> GitHub sync (Google Apps Script).
 *
 * Lives in the "Parodius translation" Google Sheet (Extensions > Apps Script).
 * Every 5 minutes, and from the "Parodius" menu, it turns the "script" tab
 * into translation/script.tsv (same format as tools/sheet_to_tsv.py) and
 * commits it to parodius-project/parodius-recomp, only when something changed.
 * The sheet is the master copy: edits made to script.tsv in the repository
 * are overwritten by the next sync.
 *
 * Setup (once): see translation/README.md, "Automatic sync".
 *   Project Settings > Script properties: GITHUB_TOKEN = a fine-grained token
 *   for parodius-project/parodius-recomp only, with Contents: Read and write.
 *   Then run installTrigger() once from the editor and allow access.
 */
const REPO = 'parodius-project/parodius-recomp';
const BRANCH = 'main';
const PATH = 'translation/script.tsv';
const TAB = 'script';

function onOpen() {
  SpreadsheetApp.getUi().createMenu('Parodius')
    .addItem('Sync to GitHub now', 'syncNow')
    .addToUi();
}

function syncNow() {
  const result = syncToGitHub();
  SpreadsheetApp.getActiveSpreadsheet().toast(result, 'Parodius sync', 8);
}

function installTrigger() {
  ScriptApp.getProjectTriggers()
    .filter(t => t.getHandlerFunction() === 'syncToGitHub')
    .forEach(t => ScriptApp.deleteTrigger(t));
  ScriptApp.newTrigger('syncToGitHub').timeBased().everyMinutes(5).create();
  return 'Sync runs every 5 minutes.';
}

/** The tab as TSV: one line per non-empty row, tabs and line breaks inside a
 *  cell become a space / a literal \n, rows padded to the header's width. */
function sheetAsTsv_() {
  const sheet = SpreadsheetApp.getActiveSpreadsheet().getSheetByName(TAB);
  const rows = sheet.getDataRange().getDisplayValues();
  const width = rows[0].filter(String).length;
  const out = [];
  for (const row of rows) {
    const cells = row.slice(0, width).map(c => String(c)
      .replace(/\t/g, ' ').replace(/\r\n/g, '\\n').replace(/\n/g, '\\n'));
    if (!cells.some(c => c.trim() !== '')) continue;
    while (cells.length < width) cells.push('');
    out.push(cells.join('\t'));
  }
  return out.join('\n') + '\n';
}

function github_(method, url, body) {
  const token = PropertiesService.getScriptProperties().getProperty('GITHUB_TOKEN');
  if (!token) throw new Error('GITHUB_TOKEN is not set in Script properties');
  const options = {
    method: method,
    headers: { Authorization: 'Bearer ' + token, Accept: 'application/vnd.github+json',
               'X-GitHub-Api-Version': '2022-11-28' },
    muteHttpExceptions: true,
  };
  if (body) { options.contentType = 'application/json'; options.payload = JSON.stringify(body); }
  const res = UrlFetchApp.fetch('https://api.github.com' + url, options);
  return { code: res.getResponseCode(), json: res.getContentText() ? JSON.parse(res.getContentText()) : {} };
}

function syncToGitHub() {
  const lock = LockService.getScriptLock();
  if (!lock.tryLock(30000)) return 'Another sync is running.';
  try {
    const tsv = sheetAsTsv_();
    const url = '/repos/' + REPO + '/contents/' + PATH;
    const cur = github_('get', url + '?ref=' + BRANCH);
    let sha = null;
    if (cur.code === 200) {
      sha = cur.json.sha;
      const old = Utilities.newBlob(Utilities.base64Decode(cur.json.content.replace(/\n/g, ''))).getDataAsString('UTF-8');
      if (old === tsv) return 'Already up to date.';
    } else if (cur.code !== 404) {
      throw new Error('GitHub read failed: ' + cur.code + ' ' + JSON.stringify(cur.json).slice(0, 200));
    }
    const put = github_('put', url, {
      message: 'Translation sync from the Google Sheet',
      content: Utilities.base64Encode(Utilities.newBlob(tsv, 'text/plain').getBytes()),
      branch: BRANCH,
      sha: sha || undefined,
    });
    if (put.code !== 200 && put.code !== 201)
      throw new Error('GitHub write failed: ' + put.code + ' ' + JSON.stringify(put.json).slice(0, 200));
    return 'Synced: ' + put.json.commit.sha.slice(0, 7);
  } finally {
    lock.releaseLock();
  }
}
