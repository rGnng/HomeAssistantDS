import http.server
import json
import os
import pathlib
import subprocess
import sys
import tempfile
import threading

calls = []
reads = 0


class Mock(http.server.BaseHTTPRequestHandler):
    def respond(self, code, data):
        assert self.headers.get("Authorization") == "Bearer local-test"
        self.send_response(code)
        self.end_headers()
        self.wfile.write(json.dumps(data).encode())

    def do_GET(self):
        global reads
        assert self.path == "/api/states"
        reads += 1
        if reads > 4:
            self.respond(401, {})
            return
        self.respond(200, [
            dict(entity_id="light.z", state="unavailable"),
            dict(entity_id="light.desk", state="on" if calls else "off", attributes={"friendly_name": "Desk"}),
            dict(entity_id="scene.dinner", state="unknown"),
            dict(entity_id="switch.office", state="on"),
            dict(entity_id="binary_sensor.door", state="off"),
            dict(entity_id="sensor.temp", state="23"),
            dict(entity_id="lock.door", state="locked"),
        ])

    def do_POST(self):
        body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        calls.append((self.path, body))
        self.respond(500 if len(calls) == 2 else 200, [])


with tempfile.TemporaryDirectory() as home, http.server.HTTPServer(("127.0.0.1", 0), Mock) as server:
    config = pathlib.Path(home) / ".config/homeassistantds/config.json"
    config.parent.mkdir(parents=True)
    config.write_text(json.dumps({"url": f"http://127.0.0.1:{server.server_port}/", "token": "local-test"}))
    config.chmod(0o600)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    subprocess.run([sys.argv[1]], env=dict(os.environ, HOME=home), check=True, timeout=15)
    server.shutdown()
    assert calls == [
        ("/api/services/light/turn_on", {"entity_id": "light.desk"}),
        ("/api/services/switch/turn_off", {"entity_id": "switch.office"}),
        ("/api/services/scene/turn_on", {"entity_id": "scene.dinner"}),
    ]
