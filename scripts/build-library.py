#!/usr/bin/env python3
"""Add the English and Spanish books of the public Kiwix library to a catalog, with credits.

  python3 scripts/build-library.py docs/catalog/catalog-next.json

Entries without a "kiwix-" id are kept as they are; the "kiwix-" ones are replaced by the current library.
Raises the revision. The result still has to be signed (docs/catalog/README.md). Only listings, sizes and
published checksums are read; no book is downloaded. Checksums already in the file are reused.
"""
import json
import pathlib
import re
import sys
import urllib.request
import xml.etree.ElementTree as ET
from concurrent.futures import ThreadPoolExecutor

LIBRARY = 'https://download.kiwix.org/library/library_zim.xml'
SOURCE = 'https://download.kiwix.org/zim/'
MIRROR = 'https://ftp.nluug.nl/pub/kiwix/zim/'
# Tonalli blocks scripts inside books, so only kinds made of plain pages are offered; one of each was read in the app.
# Books that are really small web apps open empty or show just a summary: Project Gutenberg, freeCodeCamp, LibreTexts,
# "zimgit" PDF collections, TED and other videos, PhET, maps and most copied websites.
WIKIS = {'wikipedia', 'wikibooks', 'wikivoyage', 'wikiversity', 'wikisource', 'wikiquote', 'wiktionary', 'vikidia'}
READABLE = WIKIS | {'stack_exchange', 'devdocs'}
WIKI_FLAVOURS = {'maxi', 'nopic', 'mini'}  # Only Kiwix's wiki tool makes these, so they mark other wikis.
SHARE_ALIKE = 'CC BY-SA'
# Folder on the Kiwix server: author, licence, original site. Only what the original site itself states.
KNOWN = {
    'wikipedia': ('Wikipedia', SHARE_ALIKE, 'https://{0}.wikipedia.org/'),
    'wikibooks': ('Wikibooks', SHARE_ALIKE, 'https://{0}.wikibooks.org/'),
    'wikivoyage': ('Wikivoyage', SHARE_ALIKE, 'https://{0}.wikivoyage.org/'),
    'wikiversity': ('Wikiversity', SHARE_ALIKE, 'https://{0}.wikiversity.org/'),
    'wikisource': ('Wikisource', SHARE_ALIKE, 'https://{0}.wikisource.org/'),
    'wikiquote': ('Wikiquote', SHARE_ALIKE, 'https://{0}.wikiquote.org/'),
    'wiktionary': ('Wiktionary', SHARE_ALIKE, 'https://{0}.wiktionary.org/'),
    'vikidia': ('Vikidia', SHARE_ALIKE, 'https://{0}.vikidia.org/'),
    'stack_exchange': ('Stack Exchange', SHARE_ALIKE, 'https://stackexchange.com/'),
    'devdocs': ('DevDocs', None, 'https://devdocs.io/'),
}
MODELS = {
    'qwen3-': ('Qwen (Alibaba)', 'Apache-2.0'),
    'medgemma-': ('Google', 'Health AI Developer Foundations'),
    'index-translate-': ('Index team', 'Apache-2.0'),
}


def fetch(url, method='GET'):
    request = urllib.request.Request(url, method=method, headers={'User-Agent': 'tonalli-catalog'})
    for attempt in range(3):
        try:
            with urllib.request.urlopen(request, timeout=60) as reply:
                return int(reply.headers['Content-Length']) if method == 'HEAD' else reply.read()
        except OSError:
            if attempt == 2:
                raise


def clean(value, limit):
    value = re.sub(r'\s+', ' ', re.sub(r'[\x00-\x1f\x7f]', ' ', value or '')).strip()
    return value if len(value.encode()) <= limit else value.encode()[:limit - 3].decode('utf-8', 'ignore').rstrip() + '…'


def credit(folder, language, creator='', name=''):
    """The author only when the publisher names one; the original site when it is known or is part of the name."""
    author, licence, site = KNOWN.get(folder, (None, None, None))
    domain = re.match(r'(?:kiwix\.)?([a-z0-9-]+(?:\.[a-z0-9-]+)+)_', name)
    result = {'source': f'https://{domain[1]}/' if domain else (site or 'https://library.kiwix.org/').format(language)}
    author = author or clean(creator if creator not in ('-', 'Unknown', 'Various') else '', 128)
    if author:
        result['author'] = author
    if licence:
        result['license'] = licence
    return result


def book(row):
    folder, file = row['url'].split('/zim/')[1].removesuffix('.meta4').split('/', 1)
    language = 'es' if row['language'].split(',')[0] == 'spa' else 'en'
    match = re.fullmatch(r'(.+)_(\d{4}-\d{2}[a-z]?)\.zim', file)
    if not match:
        return None
    name = re.sub(r'[^a-z0-9]+', '-', match[1].lower()).strip('-')
    entry = {'id': f'kiwix-{name}'[:128], 'title': clean(row.get('title'), 200) or match[1], 'kind': 'zim',
             'language': language, 'version': match[2], 'url': f'{MIRROR}{folder}/{file}'}
    flavour = {'nopic': {'en': 'no pictures', 'es': 'sin imágenes'}, 'mini': {'en': 'introductions only', 'es': 'solo introducciones'}}
    if row.get('flavour') in flavour:
        entry['title'] += f" ({flavour[row['flavour']][language]})"
    description = clean(row.get('description'), 300)
    if description and description not in ('-', entry['title']):
        entry['description'] = description
    entry.update(credit(folder, language, row.get('creator', ''), row['name']))
    return entry


def complete(entry, known):
    old = known.get(entry['url'])
    if old:
        return {**entry, 'bytes': old['bytes'], 'sha256': old['sha256']}
    try:
        digest = fetch(SOURCE + entry['url'][len(MIRROR):] + '.sha256').decode('ascii').split()[0].lower()
        if not re.fullmatch(r'[0-9a-f]{64}', digest):
            raise ValueError('bad checksum file')
        return {**entry, 'bytes': fetch(entry['url'], 'HEAD'), 'sha256': digest}
    except (OSError, ValueError, IndexError, TypeError) as error:
        print('skipped', entry['id'], error, file=sys.stderr)
        return None


def main():
    path = pathlib.Path(sys.argv[-1])
    catalog = json.loads(path.read_text(encoding='utf-8'))
    known = {entry['url']: entry for entry in catalog['entries']}
    chosen = [entry for entry in catalog['entries'] if not entry['id'].startswith('kiwix-')]
    for entry in chosen:
        if entry['kind'] == 'zim':
            entry.update(credit(entry['url'][len(MIRROR):].split('/')[0], entry['language']))
        else:
            author, licence = next(value for key, value in MODELS.items() if entry['id'].startswith(key))
            entry.update(author=author, license=licence, source=entry['url'].split('/resolve/')[0])
    taken = {entry['url'].rsplit('/', 1)[1].rsplit('_', 1)[0] for entry in chosen if entry['kind'] == 'zim'}
    rows = [node.attrib for node in ET.fromstring(fetch(LIBRARY))]
    books = {}
    for row in rows:
        folder = row['url'].split('/zim/')[1].split('/')[0]
        if row.get('language', '') not in ('eng', 'spa') or not (
                folder in READABLE or folder == 'other' and row.get('flavour') in WIKI_FLAVOURS):
            continue
        entry = book(row)
        if entry and entry['url'].rsplit('/', 1)[1].rsplit('_', 1)[0] not in taken:
            previous = books.get(entry['id'])
            if not previous or previous['version'] < entry['version']:
                books[entry['id']] = entry
    with ThreadPoolExecutor(6) as pool:
        found = [entry for entry in pool.map(lambda entry: complete(entry, known), books.values()) if entry]
    found.sort(key=lambda entry: (entry['language'] != 'es', entry['title'].casefold(), entry['id']))
    catalog['entries'] = chosen + found
    catalog['revision'] += 1
    text = json.dumps(catalog, ensure_ascii=False, indent=1) + '\n'
    path.write_text(text, encoding='utf-8', newline='\n')
    print(f"revision {catalog['revision']}: {len(chosen)} chosen + {len(found)} library books, {len(text.encode())} bytes")


if __name__ == '__main__':
    main()
