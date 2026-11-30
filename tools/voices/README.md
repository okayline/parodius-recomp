# Voice clip tools

Find and decode the announcer's voice clips in your own copy of the game.
The output (WAV files) is made from the game and is never committed.

1. `scan_brr.py ROM [min_blocks]` - rough scan for runs of BRR sound data.
2. `walk2.py` - follows the clip chain from the scan's hits (expects `cand.txt`
   from step 1 in the current folder, writes `clips.json`). Each clip is a
   16-bit length (BRR blocks × 3) followed by the BRR blocks; clips never
   cross a 32 KB bank.
3. `brr.py` - BRR decoder (`decode(offset, blocks)`); the game plays voices at
   pitch 1071, about 8,367 samples per second.
