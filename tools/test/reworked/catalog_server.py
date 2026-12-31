"""A site that misbehaves on purpose, for mod_catalog_test: catalog_server.py <folder with the five ZIPs> <port>.
/<case>/catalog.json answers as the case says; the files are the same in all."""
import hashlib, http.server, json, os, sys, zipfile

folder, port = sys.argv[1], int(sys.argv[2])
zips = {}
for f in sorted(os.listdir(folder)):
    if f.endswith('.zip'):
        data = open(os.path.join(folder, f), 'rb').read()
        z = zipfile.ZipFile(os.path.join(folder, f))
        zips[f] = (data, json.loads(z.read(next(n for n in z.namelist() if n.endswith('mod.json')))))
hits = {}


def listing(case, base):
    items = []
    for f, (data, about) in zips.items():
        items.append({'id': about['id'], 'version': about['version'], 'name': about['name'], 'sizeBytes': len(data),
                      'archiveSha256': hashlib.sha256(data).hexdigest(), 'downloadUrl': base + 'zip/' + f, 'previewUrl': base + 'cover.png',
                      'videoUrl': base + 'turbo.mp4', 'viewerUrl': base + '3d', 'rating': 4.5, 'voteCount': 12,
                      'specs': {'boostOutlets': len(about['turbo']['boostNodes'])}})
    one = items[0]
    if case == 'partial': return {'formatVersion': 1, 'limited': True, 'items': items[:2]}
    if case == 'fewer': items = items[:4]
    if case == 'bare': items = [{'id': 'community.0b7e', 'version': '1.0.0', 'name': 'Só o nome'}] + items
    if case == 'hash': one['archiveSha256'] = '0' * 64
    if case == 'size': one['sizeBytes'] -= 100
    if case == 'short': one['sizeBytes'] += 100
    if case == 'cut': one['downloadUrl'] = base + 'cut/' + list(zips)[0]
    if case == 'away': one['downloadUrl'] = base + 'away/' + list(zips)[0]
    if case == 'other': one['id'] = 'reworked.somebody'
    if case == 'newer': one['version'] = '1.0.1'
    if case == 'outside':
        one['downloadUrl'] = 'https://example.com/a.zip'
        items[1]['downloadUrl'] = 'file:///etc/passwd'
        items[2]['downloadUrl'] = base.replace('127.0.0.1', '127.0.0.1:1@127.0.0.1') + 'a.zip'
        items[3]['page'] = 'javascript:alert(1)'
    if case == 'odd':
        return {'formatVersion': 1, 'limited': False, 'items': [None, 3, {}, {'id': '../x', 'version': '1', 'name': 'a'}, dict(one, sizeBytes=-4, rating='five', specs=None), one, *items[1:]]}
    return {'formatVersion': 2 if case == 'future' else 1, 'limited': False, 'items': items}


class Site(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass

    def do_GET(self):
        base = f'http://127.0.0.1:{port}/'
        part = self.path.strip('/').split('/')
        hits[self.path] = hits.get(self.path, 0) + 1
        code, body, cut, head = 200, b'', None, {}
        if part[-1] == 'catalog.json':
            case = part[0]
            if case == 'down': code = 503
            elif case == 'garbage': body = b'<html>not a list'
            else: body = json.dumps(listing(case, base)).encode()
        elif part[0] == 'zip': body = zips[part[1]][0]
        elif part[0] == 'cut': body = zips[part[1]][0]; cut = len(body) // 2
        elif part[0] == 'away': code = 302; head['Location'] = base + 'zip/' + part[1]
        elif part[0] == 'cover.png': body = b'\x89PNG picture'
        elif part[0] == 'hits': body = json.dumps(hits).encode()
        else: code = 404
        self.send_response(code)
        for k, v in head.items(): self.send_header(k, v)
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body[:cut] if cut else body)


http.server.ThreadingHTTPServer(('127.0.0.1', port), Site).serve_forever()
