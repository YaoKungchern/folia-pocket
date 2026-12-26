#!/usr/bin/env python3
# Folia 掌机自动更新助手：检查 GitHub 最新 arm64 包，镜像下载与校验，退出应用时替换 app 目录
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tarfile
import time
import urllib.request

BASE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.join(BASE, 'app')
STAGE = os.path.join(BASE, 'update')
VERFILE = os.path.join(BASE, 'version')
LOG = os.path.join(BASE, 'update.log')
API = 'https://api.github.com/repos/chthollyphile/folia-major/releases/latest'
MIRRORS = [
    'https://edgeone.gh-proxy.com/',
    'https://ghproxy.net/',
    'https://gh-proxy.com/',
    'https://github.moeyy.xyz/',
    '',
]


def log(msg):
    try:
        with open(LOG, 'a', encoding='utf-8') as f:
            f.write('[%s] %s\n' % (time.strftime('%Y-%m-%d %H:%M:%S'), msg))
    except Exception:
        pass


def fetch(url, timeout=40):
    req = urllib.request.Request(url, headers={'User-Agent': 'folia-pad'})
    with urllib.request.urlopen(req, timeout=timeout) as r:
        return r.read()


def ver_key(v):
    parts = []
    for x in v.lstrip('v').split('.'):
        digits = ''.join(ch for ch in x if ch.isdigit())
        parts.append(int(digits) if digits else 0)
    return tuple(parts)


def get_current():
    try:
        return open(VERFILE, encoding='utf-8').read().strip() or '0.0.0'
    except Exception:
        return '0.0.0'


def check():
    os.makedirs(STAGE, exist_ok=True)
    if os.path.isfile(os.path.join(STAGE, 'ready')):
        log('update already staged; waiting for next launch')
        return 0
    cur = get_current()
    try:
        data = json.loads(fetch(API, 40).decode('utf-8'))
    except Exception as e:
        log('api failed: %s' % e)
        return 1
    tag = data.get('tag_name', '').lstrip('v')
    asset = None
    for a in data.get('assets', []):
        if a.get('name', '').endswith('linux-arm64.tar.gz'):
            asset = a
            break
    if not asset:
        log('no linux-arm64.tar.gz asset for %s' % tag)
        return 1
    log('latest %s current %s' % (tag, cur))
    if not tag or ver_key(tag) <= ver_key(cur):
        log('up to date')
        return 0
    size = int(asset.get('size', 0))
    digest = asset.get('digest') or ''
    url = asset['browser_download_url']
    path = os.path.join(STAGE, 'folia.tar.gz')
    ok = False
    for mirror in MIRRORS:
        full = mirror + url if mirror else url
        try:
            log('downloading via %s' % (mirror or 'origin'))
            req = urllib.request.Request(full, headers={'User-Agent': 'folia-pad'})
            with urllib.request.urlopen(req, timeout=60) as r, open(path, 'wb') as f:
                while True:
                    chunk = r.read(262144)
                    if not chunk:
                        break
                    f.write(chunk)
            got = os.path.getsize(path)
            if size and got != size:
                log('size mismatch %s != %s via %s' % (got, size, mirror or 'origin'))
                continue
            if digest.startswith('sha256:'):
                h = hashlib.sha256()
                with open(path, 'rb') as f:
                    for chunk in iter(lambda: f.read(1048576), b''):
                        h.update(chunk)
                if h.hexdigest() != digest[7:]:
                    log('sha256 mismatch via %s' % (mirror or 'origin'))
                    continue
            ok = True
            log('downloaded %d bytes via %s' % (got, mirror or 'origin'))
            break
        except Exception as e:
            log('download failed via %s: %s' % (mirror or 'origin', e))
    if not ok:
        log('all download sources failed')
        return 1
    extract = os.path.join(STAGE, 'extract')
    if os.path.isdir(extract):
        shutil.rmtree(extract)
    os.makedirs(extract)
    log('extracting')
    try:
        with tarfile.open(path, 'r:gz') as tf:
            tf.extractall(extract)
    except Exception as e:
        log('extract failed: %s' % e)
        return 1
    root = None
    for name in os.listdir(extract):
        p = os.path.join(extract, name)
        if os.path.isdir(p) and os.path.exists(os.path.join(p, 'folia-major')):
            root = p
            break
    if not root:
        log('extract root not found')
        return 1
    os.remove(path)
    with open(os.path.join(STAGE, 'ready'), 'w', encoding='utf-8') as f:
        f.write(root)
    with open(os.path.join(STAGE, 'version'), 'w', encoding='utf-8') as f:
        f.write(tag)
    log('staged %s at %s' % (tag, root))
    return 0


def apply():
    ready = os.path.join(STAGE, 'ready')
    if not os.path.isfile(ready):
        return 0
    root = open(ready, encoding='utf-8').read().strip()
    tag = open(os.path.join(STAGE, 'version'), encoding='utf-8').read().strip()
    if not os.path.isdir(root) or not os.path.exists(os.path.join(root, 'folia-major')):
        log('stage missing, skip apply')
        return 1
    old = BASE + '/app.old'
    if os.path.isdir(old):
        shutil.rmtree(old, ignore_errors=True)
    os.rename(APP, old)
    os.rename(root, APP)
    with open(VERFILE, 'w', encoding='utf-8') as f:
        f.write(tag)
    log('applied %s' % tag)
    subprocess.Popen(['rm', '-rf', old, STAGE], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return 0


if __name__ == '__main__':
    if len(sys.argv) > 1 and sys.argv[1] == 'apply':
        sys.exit(apply())
    sys.exit(check())