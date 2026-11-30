#!/usr/bin/env python3
"""Write translation/script.tsv from the Google Sheet's values.

The sheet ("Parodius translation", tab "script") is where kura edits; Claude
reads it with the Google Sheets connector (get_values, range script!A:H),
saves the reply JSON, and runs:  tools/sheet_to_tsv.py reply.json
Rows are written as the sheet has them; tabs or real line breaks inside a
cell become a space / a literal \\n so the TSV stays one line per row.
"""
import json, os, sys
data = json.load(open(sys.argv[1]))
rows = data.get('values', data)
width = len(rows[0])
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'translation', 'script.tsv')
with open(out, 'w', encoding='utf-8', newline='\n') as f:
    for r in rows:
        if not any(str(c).strip() for c in r):
            continue
        r = [str(c).replace('\t', ' ').replace('\r\n', '\\n').replace('\n', '\\n') for c in r]
        f.write('\t'.join(r + [''] * (width - len(r))) + '\n')
print('wrote', sum(1 for _ in open(out)) - 1, 'rows to', os.path.relpath(out))
