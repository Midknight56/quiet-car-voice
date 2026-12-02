#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname -- "$0")/../.."

python3 - <<'PY'
import re
from datetime import date
from pathlib import Path
from urllib.parse import unquote, urlsplit

slug = 'a-real-time-sound-engine-on-qnx-with-a-guard-that-takes-over'
guide = Path('codelab', slug, f'{slug}.md')
lines = guide.read_text(encoding='utf-8').splitlines()


def fail(message):
    raise SystemExit(f'FAIL: {message}')


header = {}
for line in lines:
    if not line.strip():
        break
    match = re.fullmatch(r'([a-z]+): (\S.*)', line)
    if not match or match[1] in header:
        fail(f'invalid or repeated header field: {line}')
    header[match[1]] = match[2].strip()

expected = {
    'id': guide.parent.name,
    'categories': 'qnx, automotive, audio',
    'tags': 'intermediate, real-time, audio, safety',
    'status': 'Published',
    'authors': 'Adrian Ferguson',
}
if set(header) != set(expected) | {'summary', 'published'}:
    fail('header must contain summary, id, categories, tags, status, published and authors')
for key, value in expected.items():
    if header[key] != value:
        fail(f'{key} must be {value!r}, found {header[key]!r}')
if header['id'] != guide.stem:
    fail('id must match the file name')
try:
    if date.fromisoformat(header['published']).isoformat() != header['published']:
        fail('published must use YYYY-MM-DD')
except ValueError:
    fail('published must use YYYY-MM-DD')

body = lines[len(header) + 1:]
if not body or body[0] != '# A real time sound engine on QNX with a guard that takes over':
    fail('guide title is missing or incorrect')

link = re.compile(r'\[[^\]\n]*\]\(\s*(?:<([^>]+)>|([^\s)]+))')
reference = re.compile(r'^ {0,3}\[[^\]]+\]:\s*(?:<([^>]+)>|(\S+))')
fence = None
steps = checked = 0
for index, line in enumerate(body):
    marker = re.match(r'^ {0,3}(`{3,}|~{3,})(.*)$', line)
    if fence:
        if marker and marker[1][0] == fence[0] and len(marker[1]) >= len(fence) and not marker[2].strip():
            fence = None
        continue
    if marker:
        fence = marker[1]
        continue
    if re.match(r'^ {0,3}##\s+\S', line):
        steps += 1
        duration = next((item for item in body[index + 1:] if item.strip()), '')
        if not re.fullmatch(r'Duration: [0-9]{2}:[0-5][0-9]', duration):
            fail(f'{line} must start with Duration: mm:ss')
    matches = list(link.finditer(line))
    if definition := reference.match(line):
        matches.append(definition)
    for match in matches:
        target = match[1] or match[2]
        url = urlsplit(target)
        if url.scheme or url.netloc or url.path.startswith('/'):
            continue
        path = (guide.parent / unquote(url.path)).resolve() if url.path else guide.resolve()
        if not path.is_relative_to(Path.cwd()) or not path.exists():
            fail(f'relative link does not resolve: {target}')
        if url.fragment:
            slugify = lambda heading: re.sub(r'[^\w -]', '', heading.lower()).replace(' ', '-')
            if not path.is_file() or path.suffix.lower() != '.md' or not any(
                slugify(heading[1]) == unquote(url.fragment)
                for heading in re.finditer(r'^#{1,6} +(.+?)\s*#*$', path.read_text(encoding='utf-8'), re.M)
            ):
                fail(f'relative link anchor does not resolve: {target}')
        checked += 1

if fence or not steps or not checked:
    fail('guide needs closed code fences, steps and relative links')
print(f'PASS: 7 header fields, {steps} timed steps, {checked} relative links')
PY
