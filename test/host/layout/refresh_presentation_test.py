"""Validate production-rendered refresh text; --root accepts exact r4 captures."""
from pathlib import Path
import argparse

def progress(labels):
    flat=' '.join(labels.split())
    assert 'Step 2 of 3: Saving book details' in flat, 'Name and number the current step'
    assert 'This step: 7600 / 10020 books' in flat, 'Scope the book counter to its step'
    assert 'Overall: 60%' in flat, 'Distinguish whole-refresh percentage'
    assert 'min remaining' not in flat, 'Do not present a phase ETA as a whole-refresh ETA'

def back(labels, profile):
    lines=labels.splitlines()
    if profile=='x4-pro':
        assert 'Back' in lines[0] and lines.count('Back')==0, 'Touch has only header Back'
    else:
        assert 'Back' not in lines[0] and sum(line in ('Back','› Back') for line in lines)==1, 'Buttons have one Back action'

def memory(labels):
    flat=' '.join(labels.split())
    for text in ('Refresh paused to free memory. Nothing is lost.',
                 'Start over resumes the saved refresh.', 'checkpoint is damaged',
                 'starts a fresh refresh', 'saved library stays available'):
        assert text in flat, text

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--root',type=Path,default=Path(__file__).resolve().parents[3])
    p.add_argument('--check',choices=('progress','back','memory'),required=True)
    a=p.parse_args()
    for profile in ('x4-pro','default'):
        state='memory-pause' if a.check=='memory' else 'progress'
        labels=(a.root/'reports/device-look/refresh'/profile/(state+'.txt')).read_text()
        if a.check=='back':back(labels,profile)
        else:globals()[a.check](labels)
    print(a.check,'production device-look regression PASS')
