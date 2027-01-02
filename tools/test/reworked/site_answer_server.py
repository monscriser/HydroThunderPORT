"""A site that gives the status asked for in the address, for site_answer_test, and under /visit/ one that takes the stars of
visitors. site_answer_server.py <port> [catalog.json]: with a list, the game can be pointed at it (ht_mod_catalog)."""
import http.server, json, sys

keys, votes, lost, asked = {}, {}, set(), []


class Site(http.server.BaseHTTPRequestHandler):
    def give(self, status, body):
        body = body if isinstance(body, bytes) else json.dumps(body).encode()
        self.send_response(status)
        if status == 302:
            self.send_header("Location", "/200")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def visit(self, what, sent):
        token = self.headers.get("Authorization", "").removeprefix("Bearer ")
        asked.append(what)
        if what == "guest":
            token = f"{asked.count("guest"):064x}"
            keys[token] = {}
            return self.give(200, {"token": token})
        if what == "start":
            return self.give(200, {"code": "ABCD-1234", "secret": "b" * 64})
        if what == "check":  # the account gets the stars of the visitor
            keys["c" * 64] = dict(keys.pop(sent.get("guest", ""), {}))
            return self.give(200, {"token": "c" * 64, "name": "Piloto"})
        if what == "forget":  # the test: the site loses its visitors
            keys.clear()
            return self.give(200, {})
        if what == "asked":
            return self.give(200, {"asked": asked})
        if token not in keys:
            return self.give(401, {"error": "x"})
        if what == "vote":
            if sent["id"].endswith("9"):
                return self.give(403, {"error": "x"})
            keys[token][sent["id"]] = sent["stars"]
        mine = [{"id": i, "stars": s} for i, s in keys[token].items() if s]
        self.give(200, {"name": "Piloto" if token == "c" * 64 else "", "votes": mine, "own": [], "notices": []})

    def do_GET(self):
        self.give(200, open(sys.argv[2], "rb").read()) if self.path.endswith("catalog.json") and len(sys.argv) > 2 else self.give(404, {})

    def do_POST(self):
        sent = self.rfile.read(int(self.headers.get("Content-Length", 0)))
        what = self.path.rsplit("/", 1)[1]
        if self.path.startswith("/visit/") or len(sys.argv) > 2:
            return self.visit(what, json.loads(sent or b"{}"))
        status = int(what) if what.isdigit() else 403 if what == "vote" else 200
        self.give(status, b'{"error":"x"}')

    def log_message(self, *_):
        pass


http.server.ThreadingHTTPServer(("127.0.0.1", int(sys.argv[1])), Site).serve_forever()
