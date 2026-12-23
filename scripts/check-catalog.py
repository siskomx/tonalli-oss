#!/usr/bin/env python3
"""Check that every download in a catalog still exists and matches what the publisher lists.

  python3 scripts/check-catalog.py [CATALOG.json]

Kiwix keeps only its newest editions, so old links stop working. Run this before each release.
It reads sizes and published checksums only; no pack is downloaded.
"""
import json
import pathlib
import sys
import urllib.error
import urllib.request
from concurrent.futures import ThreadPoolExecutor

ROOT = pathlib.Path(__file__).resolve().parent.parent
MIRROR = 'https://ftp.nluug.nl/pub/kiwix/'


def size(url):
    with urllib.request.urlopen(urllib.request.Request(url, method='HEAD'), timeout=60) as reply:
        return int(reply.headers.get('X-Linked-Size') or reply.headers.get('Content-Length') or -1)


def published_hash(url):
    if not url.startswith(MIRROR):
        return None  # Only Kiwix publishes a checksum file next to each download.
    source = 'https://download.kiwix.org/' + url[len(MIRROR):] + '.sha256'
    with urllib.request.urlopen(source, timeout=60) as reply:
        return reply.read(200).decode('ascii').split()[0]


def check(entry):
    problems = []
    try:
        actual = size(entry['url'])
        if actual != entry['bytes']:
            problems.append(f"size is {actual}, catalog says {entry['bytes']}")
        digest = published_hash(entry['url'])
        if digest is None:
            problems.append('note: no published checksum to compare')
        elif digest != entry['sha256']:
            problems.append('checksum differs from the published one')
    except (urllib.error.URLError, TimeoutError) as error:
        problems.append(f'cannot be downloaded: {error}')
    return entry['id'], problems


def main():
    path = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / 'crates/core/assets/catalog/catalog-v1.json'
    entries = json.loads(path.read_text(encoding='utf-8'))['entries']
    failed = False
    with ThreadPoolExecutor(4) as pool:
        for name, problems in pool.map(check, entries):
            bad = [problem for problem in problems if not problem.startswith('note:')]
            failed |= bool(bad)
            print('FAIL' if bad else 'ok  ', name, *problems, sep='  ')
    return failed


if __name__ == '__main__':
    sys.exit(main())
