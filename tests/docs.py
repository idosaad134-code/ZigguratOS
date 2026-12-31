"""Every Ziggurat Script example in the documentation has to be free of mistakes, and every link has to lead somewhere.
   python3 tests/docs.py <zigui>"""
import os
import re
import subprocess
import sys
import tempfile

here = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
bad = 0
for doc in ('README.md', 'docs/ZIGGURAT-SCRIPT.md', 'docs/ARCHITECTURE.md', 'docs/ZPM.md', 'docs/TABLETFS.md', 'docs/TESTING.md'):
    text = open(os.path.join(here, doc), encoding='utf-8').read()
    n = 0
    for code in re.findall(r'^ *```\n(.*?)^ *```', text, re.S | re.M):
        if not re.search(r'\b(PRINT|FOR|WINDOW|WHILE|SPRITE|FUNC|SETTING|TRY)\b.*[;{]', code):
            continue
        with tempfile.NamedTemporaryFile('w', suffix='.zs', delete=False, encoding='utf-8') as f:
            f.write(code)
        r = subprocess.run([sys.argv[1], 'zs', '--check', f.name], capture_output=True, text=True)
        os.unlink(f.name)
        n += 1
        if r.returncode:
            bad += 1
            print('MISTAKE in %s:\n%s%s' % (doc, code, r.stderr))
    for picture in re.findall(r'^```mermaid\n(.*?)^```', text, re.S | re.M):       # in a box, a / at the start means a slanted box
        for box in re.findall(r'\w\[(/[^\]]*[^\]/\\])\]', picture):
            bad += 1
            print('%s: this box of a diagram needs quotes: [%s]' % (doc, box))
    links = 0
    for link in re.findall(r'\]\(([^)#]+)', text) + re.findall(r'src="([^"]+)"', text):
        if re.match(r'https?:|\.\./\.\./(\.\./)?(releases|issues)', link):
            continue
        links += 1
        if not os.path.exists(os.path.join(here, os.path.dirname(doc), link)):
            bad += 1
            print('%s: there is no %s' % (doc, link))
    print('%-28s %2d programs, %2d links' % (doc, n, links))
sys.exit(bad)
