"""A site that gives the status asked for in the address, for site_answer_test. site_answer_server.py <port>"""
import http.server, sys


class Site(http.server.BaseHTTPRequestHandler):
    def do_POST(self):
        self.rfile.read(int(self.headers.get("Content-Length", 0)))
        what = self.path.rsplit("/", 1)[1]
        status = int(what) if what.isdigit() else 403 if what == "vote" else 200
        body = b'{"error":"x"}'
        self.send_response(status)
        if status == 302:
            self.send_header("Location", "/200")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *_):
        pass


http.server.HTTPServer(("127.0.0.1", int(sys.argv[1])), Site).serve_forever()
