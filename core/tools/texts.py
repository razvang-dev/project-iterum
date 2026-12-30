"""Render the canonical desktop README in the existing scrollable help window."""
from pathlib import Path
import re

def readme_document(base):
    return (Path(base)/'README.md').read_text(encoding='utf-8')

def document_lines(text):
    fenced=False
    for line in text.splitlines():
        if line.lstrip().startswith('```'):
            fenced=not fenced
            continue
        if fenced:
            yield line,'code'
            continue
        heading=re.match(r'^(#{1,6})\s+(.*)$',line)
        if heading:
            yield heading.group(2),'title' if len(heading.group(1))==1 else 'version'
        elif line.startswith('- '):
            yield '• '+line[2:],'point'
        elif line.startswith('> '):
            yield line[2:],'point'
        elif line.startswith('|'):
            yield line,'code'
        else:
            yield line,'point'


# Display Markdown link labels once; the URL is an action target, not extra prose.
INLINE = re.compile(r'\[([^\]]+)\]\((https?://[^)]+)\)|\*\*(.+?)\*\*|`([^`]+)`')

def document_spans(line, tag):
    """Yield (visible text, Tk style, hyperlink target) for one document line."""
    if tag == 'code':
        yield line, tag, None
        return
    pos = 0
    for m in INLINE.finditer(line):
        if m.start() > pos:
            yield line[pos:m.start()], tag, None
        if m.group(1) is not None:
            yield m.group(1), 'link', m.group(2)
        elif m.group(3) is not None:
            yield m.group(3), 'strong', None
        else:
            yield m.group(4), 'code', None
        pos = m.end()
    if pos < len(line):
        yield line[pos:], tag, None
