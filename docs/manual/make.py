#!/usr/bin/env python3
"""Builds docs/manual/Luftlinie-Manual.pdf (and manual.html) from the README, in the Luftlinie look.

The README is the manual's text: each "## " section becomes a chapter, and the pictures in img/ (the editor's own
screenshots, from LuftlinieTest / LotseTest --shots with LL_SHOT_SCALE=2) go where FIGURES says. Needs only Python and
Google Chrome:  python3 docs/manual/make.py"""
import html, os, re, subprocess

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))


def version():
    m = re.search(r'project\(Luftlinie VERSION ([0-9.]+)', open(os.path.join(ROOT, 'CMakeLists.txt')).read())
    return m.group(1) if m else ''


def lower_heading(h):
    return h


# ------------------------------------------------------------------------------------------------
#  a small markdown → html
# ------------------------------------------------------------------------------------------------
def inline(s):
    s = html.escape(s, quote=False)
    codes = []

    def keep(m):
        codes.append('<code>' + m.group(1) + '</code>')
        return '\x00%d\x00' % (len(codes) - 1)
    s = re.sub(r'``(.+?)``', keep, s)
    s = re.sub(r'`([^`]+)`', keep, s)
    s = re.sub(r'!\[([^\]]*)\]\(([^)]+)\)', r'<img src="\2" alt="\1">', s)
    s = re.sub(r'\[([^\]]+)\]\((https?://[^)]+)\)', r'<a href="\2">\1</a>', s)
    s = re.sub(r'\[([^\]]+)\]\([^)]+\)', r'\1', s)          # links into other repo files: just the words
    s = re.sub(r'\*\*(.+?)\*\*', r'<b>\1</b>', s)
    s = re.sub(r'(?<![\w*])\*(?!\s)(.+?)(?<!\s)\*(?![\w*])', r'<i>\1</i>', s)
    s = re.sub(r'(?<![\w*])_(?!\s)(.+?)(?<!\s)_(?![\w*])', r'<i>\1</i>', s)
    s = s.replace('&lt;br&gt;', '<br>').replace(' -&gt; ', ' → ').replace('$\\rightarrow$', '→')
    s = re.sub(r'\$([^$]+)\$', lambda m: m.group(1).replace('\\times', '×').replace('\\text', '').replace('{', '').replace('}', ''), s)
    s = re.sub(r'\x00(\d+)\x00', lambda m: codes[int(m.group(1))], s)
    return s


def table(rows):
    cells = []
    for r in rows:
        r = r.strip()
        if r.startswith('|'):
            r = r[1:]
        if r.endswith('|'):
            r = r[:-1]
        cells.append([c.strip() for c in re.split(r'(?<!\\)\|', r)])
    head, body = cells[0], cells[2:]
    align = []
    for c in cells[1]:
        c = c.strip()
        align.append('right' if c.endswith(':') and not c.startswith(':') else 'center' if c.startswith(':') and c.endswith(':') else 'left')
    def td(tag, row):
        return '<tr>' + ''.join('<%s style="text-align:%s">%s</%s>' % (tag, align[i] if i < len(align) else 'left', inline(c.replace('\\|', '|')), tag)
                                for i, c in enumerate(row)) + '</tr>'
    return '<table>' + td('th', head) + ''.join(td('td', r) for r in body) + '</table>'


def md(src):
    lines = src.split('\n')
    out, i, para = [], 0, []

    def flush():
        if para:
            out.append('<p>' + inline(' '.join(para)) + '</p>')
            para.clear()

    while i < len(lines):
        l = lines[i]
        if l.startswith('```'):
            flush()
            j = i + 1
            while j < len(lines) and not lines[j].startswith('```'):
                j += 1
            body = '\n'.join(lines[i + 1:j])
            kind = 'sh' if l[3:].strip() in ('sh', 'powershell', 'bash') else 'grid'
            out.append('<pre class="%s">%s</pre>' % (kind, html.escape(body)))
            i = j + 1
            continue
        m = re.match(r'^(#{1,6}) (.*)', l)
        if m:
            flush()
            n = len(m.group(1))
            text = lower_heading(m.group(2).strip())
            cls = ''
            if n == 1 and re.match(r'^\d+\. ', text):
                cls = ' class="chapter"'
            out.append('<h%d%s>%s</h%d>' % (n, cls, inline(text), n))
            i += 1
            continue
        if l.strip() in ('---', '***'):
            flush(); out.append('<hr>'); i += 1; continue
        if l.strip() == '$$' or l.strip().startswith('$$'):
            flush()
            text = l.strip().strip('$')
            text = text.replace('\\text{', '').replace('}', '').replace('\\times', '×').replace('{', '')
            out.append('<p class="formula">' + html.escape(text.strip()) + '</p>')
            i += 1
            continue
        if l.startswith('|') and i + 1 < len(lines) and re.match(r'^\|?\s*:?-+:?\s*\|', lines[i + 1]):
            flush()
            j = i
            while j < len(lines) and lines[j].startswith('|'):
                j += 1
            out.append(table(lines[i:j]))
            i = j
            continue
        if re.match(r'^\s*([-*]|\d+\.) ', l):
            flush()
            j = i
            while j < len(lines) and (re.match(r'^\s*([-*]|\d+\.) ', lines[j]) or (lines[j].startswith('  ') and lines[j].strip())):
                j += 1
            out.append(listing(lines[i:j]))
            i = j
            continue
        if l.startswith('>'):
            flush()
            j = i
            while j < len(lines) and lines[j].startswith('>'):
                j += 1
            out.append('<blockquote>' + md('\n'.join(x[1:].strip() for x in lines[i:j])) + '</blockquote>')
            i = j
            continue
        m = re.match(r'^!\[([^\]]*)\]\(([^)]+)\)\s*$', l)
        if m:
            flush()
            out.append('<figure><img src="%s"><figcaption>%s</figcaption></figure>' % (m.group(2), inline(m.group(1))))
            i += 1
            continue
        if l.startswith('<'):
            flush(); out.append(l); i += 1; continue
        if not l.strip():
            flush(); i += 1; continue
        para.append(l.strip())
        i += 1
    flush()
    return '\n'.join(out)


def listing(lines):
    """A list, possibly nested by two-space indents."""
    items, cur = [], None
    for l in lines:
        m = re.match(r'^(\s*)([-*]|\d+\.) (.*)', l)
        if m and len(m.group(1)) == 0:
            cur = {'text': m.group(3), 'sub': [], 'ordered': m.group(2)[0].isdigit()}
            items.append(cur)
        elif cur is not None:
            cur['sub'].append(l[2:])
    tag = 'ol' if items and items[0]['ordered'] else 'ul'
    h = '<%s>' % tag
    for it in items:
        h += '<li>' + inline(it['text'])
        if it['sub']:
            k = next((j for j, x in enumerate(it['sub']) if re.match(r'^\s*([-*]|\d+\.) ', x)), len(it['sub']))
            cont, nested = it['sub'][:k], it['sub'][k:]
            if cont:
                h += ' ' + inline(' '.join(x.strip() for x in cont if x.strip()))
            if nested:
                h += listing(nested)
        h += '</li>'
    return h + '</%s>' % tag


# ------------------------------------------------------------------------------------------------
#  page
# ------------------------------------------------------------------------------------------------
# (picture, caption) placed after the line that starts with the key, in the chapter that holds it
FIGURES = [
    ('## The sky', 'luftlinie-radar.png', 'The radar page: the coast, the runways, range rings, the beam and every aircraft with its data tag.'),
    ('## What it works out', 'luftlinie-flows.png', 'The flows page: the learned flows, the traffic scale on the circle of fifths, the sequence and phase models.'),
    ('## What it works out', 'luftlinie-flight.png', 'The flight page: one aircraft, its phase, profile and what it plays.'),
    ('## Luftlinie: playing the sky', 'luftlinie-board.png', 'The board page: the departures board as a step sequencer.'),
    ('**Lanes**', 'luftlinie-lanes.png', 'The lanes page: eight altitude bands over sixteen bearing sectors, the playhead, the event types and the memory strip.'),
    ('* **The phase.**', None, None),
    ('* *Restart every*', 'luftlinie-phase.png', 'The phase on the lanes page: the steps bunch at the dotted orange warp point (rush, toward the nearest aircraft), the squeezed end of the cycle is hatched as silence, and the dur × step row shows each step’s length.'),
    ('## Lotse: notes through the sky', 'lotse-radar.png', 'Lotse: the same sky, with the notes you play going through it.'),
    ('## Memory (both)', 'luftlinie-memory.png', 'The memory strip: 50 % loop, held for DLH4H, the nearest aircraft; the ticks are the loop’s notes, the orange line is where it is.'),
    ('## Memory (both)', 'lotse-lanes.png', 'Lotse’s lanes page: the chain’s rhythm settings, the event types, the last event and the memory strip.'),
    ('## The pages', 'luftlinie-tuner.png', 'tuner'),
    ('## The pages', 'luftlinie-glyphs.png', 'glyphs'),
    ('## The pages', 'luftlinie-type.png', 'type'),
    ('## The pages', 'luftlinie-midi.png', 'midi: every setting (Luftlinie)'),
    ('## The pages', 'lotse-midi.png', 'midi: every setting (Lotse)'),
]

FONTS = os.path.join(ROOT, 'Resources', 'fonts')
CSS = """
@font-face { font-family: Plex; src: url('file://%(f)s/IBMPlexMono-Regular.ttf'); }
@font-face { font-family: Plex; font-weight: 600; src: url('file://%(f)s/IBMPlexMono-Medium.ttf'); }
@font-face { font-family: Inter; src: url('file://%(f)s/Inter-Regular.ttf'); }
@font-face { font-family: Inter; font-weight: 600; src: url('file://%(f)s/Inter-Medium.ttf'); }
@page { size: A4; margin: 16mm 15mm 18mm 15mm; background: #0d0d0c; }
html { background: #0d0d0c; -webkit-print-color-adjust: exact; print-color-adjust: exact; }
body { font-family: Inter, sans-serif; color: #e9e5dc; background: #0d0d0c; font-size: 9.8pt; line-height: 1.55; margin: 0; }
h1, h2, h3 { font-weight: 600; letter-spacing: -.01em; }
h1 { font-size: 26pt; margin: 0 0 .4em; padding-top: .2em; }
h1.chapter { page-break-before: always; }
h1.chapter .n { font-family: Plex; font-size: 10pt; background: #f2a71d; color: #131311; padding: 1px 6px; vertical-align: 6pt; margin-right: 10px; }
h1.chapter::after { content: ''; display: inline-block; width: .5em; height: .9em; background: #f2a71d; margin-left: 4px; vertical-align: -2px; }
h3 { font-size: 12pt; color: #f2a71d; margin: 1.4em 0 .3em; }
b { font-weight: 600; color: #fff; }
i { color: #e9e5dc; font-style: normal; font-family: Plex; font-size: .95em; }
code, pre { font-family: Plex; font-size: 8.6pt; }
p code, li code, td code { color: #f2a71d; }
pre { background: #1a1917; padding: 9px 11px; white-space: pre-wrap; page-break-inside: avoid; border-left: 2px solid #f2a71d; }
a { color: #f2a71d; text-decoration: none; }
ul, ol { padding-left: 1.3em; }
li { margin: .2em 0; }
li::marker { color: #8e8982; }
table { border-collapse: collapse; width: 100%; margin: .8em 0; font-size: 9pt; }
th { text-align: left; color: #8e8982; font-family: Plex; font-weight: 400; border-bottom: 1px solid #4a4743; }
th, td { padding: 4px 7px; border-bottom: 1px solid #252321; vertical-align: top; }
tr { page-break-inside: avoid; }
figure { margin: 1.1em 0; page-break-inside: avoid; }
figure img { width: 100%; outline: 1px dotted #f2a71d; outline-offset: 3px; }
figcaption { font-family: Plex; font-size: 8pt; color: #8e8982; margin-top: 7px; }
figcaption::before { content: 'fig'; background: #f2a71d; color: #131311; padding: 0 4px; margin-right: 7px; }
.gallery { display: grid; grid-template-columns: 1fr 1fr; gap: 0 14px; }
.cover { height: 255mm; display: flex; flex-direction: column; justify-content: flex-end; page-break-after: always; }
.cover h1 { font-size: 54pt; margin: 0; line-height: 1; }
.cover h1 span { display: inline-block; width: .45em; height: .8em; background: #f2a71d; margin-left: 6px; vertical-align: -4px; }
.cover p { color: #8e8982; margin: .4em 0; max-width: 130mm; font-size: 11pt; }
.cover .v { font-family: Plex; font-size: 8.5pt; color: #8e8982; margin-top: 2.5em; border-top: 1px dotted #4a4743; padding-top: 8px; }
.cover .v b { background: #2e2c29; color: #e9e5dc; padding: 1px 6px; font-weight: 400; }
.toc { font-family: Plex; font-size: 10pt; margin-top: 2em; }
.toc ol { list-style: none; padding: 0; }
.toc li { border-bottom: 1px dotted #4a4743; padding: 5px 0; }
.toc li span { color: #f2a71d; margin-right: 14px; }
""".replace('%(f)s', FONTS)


def fig(name, cap):
    return '<figure><img src="img/%s"><figcaption>%s</figcaption></figure>' % (name, inline(cap))


def build():
    text = open(os.path.join(ROOT, 'README.md'), encoding='utf-8').read()
    text = text.replace('](docs/manual/', '](')   # pictures in the README itself
    lines = text.split('\n')
    intro_end = next(i for i, l in enumerate(lines) if l.startswith('## '))
    intro = '\n'.join(l for l in lines[:intro_end] if not l.startswith(('# ', '<p align'))).strip()   # the cover has its own title
    # the README's own bold one-line headings ("**Lanes**") become subheadings
    rest = '\n'.join('### ' + l.strip('*') if re.match(r'^\*\*[^*]+\*\*$', l.strip()) else l for l in lines[intro_end:])
    rest = re.sub(r'(?m)^  (\|)', r'\1', rest)   # a table indented under a list item stands on its own
    gallery = {}
    for key, name, cap in FIGURES:
        if name is None:
            continue
        if key == '## The pages':
            gallery.setdefault(key[3:], []).append(fig(name, cap))
            continue
        k = '### ' + key.strip('*') if re.match(r'^\*\*[^*]+\*\*$', key) else key
        out, done = [], False
        for l in rest.split('\n'):
            if not done and l.startswith(k):
                if k.startswith('#'):
                    # after the section's first paragraph
                    out.append(l); out.append('\x01' + name + '\x02' + cap)
                else:
                    out.append('\x01' + name + '\x02' + cap); out.append(l)
                done = True
            else:
                out.append(l)
        rest = '\n'.join(out)
    # chapters
    chapters, body = [], []
    for part in re.split(r'(?m)^## ', rest)[1:]:
        title, _, txt = part.partition('\n')
        chapters.append(title.strip())
        # figures marked \x01: placed after the first paragraph of a chapter, or before a list item
        blocks = txt.split('\n')
        pending, out = [], []
        for l in blocks:
            if l.startswith('\x01'):
                n, c = l[1:].split('\x02')
                if out and not out[-1].strip() == '' and not l:
                    pass
                pending.append((n, c))
                continue
            if pending and (l.startswith('* ') and out):
                for n, c in pending: out.append('<FIG %s|%s>' % (n, c))
                pending = []
            out.append(l)
            if pending and l.strip() == '' and any(x.strip() for x in out[:-1]):
                for n, c in pending: out.append('<FIG %s|%s>' % (n, c))
                out.append('')
                pending = []
        for n, c in pending: out.append('<FIG %s|%s>' % (n, c))
        h = md('\n'.join(out))
        h = re.sub(r'<p>&lt;FIG ([^|]+)\|(.*?)&gt;</p>|<FIG ([^|]+)\|(.*?)>',
                   lambda m: fig(m.group(1) or m.group(3), html.unescape(m.group(2) or m.group(4))), h)
        if title.strip() in gallery:
            h += '<div class="gallery">' + ''.join(gallery[title.strip()]) + '</div>'
        body.append('<h1 class="chapter"><span class="n">%02d</span>%s</h1>%s' % (len(chapters), inline(title.strip()), h))
    toc = '<div class="toc"><ol>' + ''.join('<li><span>%02d</span>%s</li>' % (i + 1, inline(c)) for i, c in enumerate(chapters)) + '</ol></div>'
    cover = ('<div class="cover"><h1>Luftlinie<br>+ Lotse<span></span></h1>%s%s'
             '<p class="v"><b>v%s</b>&nbsp; manual &nbsp;·&nbsp; github.com/femifleming/luftlinie &nbsp;·&nbsp; VST3 · AU · LV2 · Max for Live · apps for macOS, Windows, Linux</p></div>'
             % (md(intro), toc, version()))
    page = ('<!doctype html><html><head><meta charset="utf-8"><title>Luftlinie + Lotse — manual</title>'
            '<style>%s</style></head><body>%s%s</body></html>' % (CSS, cover, ''.join(body)))
    out_html = os.path.join(HERE, 'manual.html')
    open(out_html, 'w', encoding='utf-8').write(page)
    pdf = os.path.join(HERE, 'Luftlinie-Manual.pdf')
    chrome = '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome'
    subprocess.run([chrome, '--headless=new', '--disable-gpu', '--no-pdf-header-footer', '--allow-file-access-from-files',
                    '--print-to-pdf=' + pdf, 'file://' + out_html], check=True, capture_output=True)
    print('wrote', pdf)


if __name__ == '__main__':
    build()
