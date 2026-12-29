"""Stand-in for Route53 and the IP sources, for tests/run.sh.

Serves /ip/<n> from $MOCK_DIR/ip<n>, logs every request to $MOCK_DIR/requests.
"""
import http.server
import os
import sys

DIR = os.environ["MOCK_DIR"]
ZONES = (
    '<?xml version="1.0"?><ListHostedZonesByNameResponse><HostedZones><HostedZone>'
    "<Id>/hostedzone/ZTEST</Id><Name>rwhq.net.</Name><Config><PrivateZone>false</PrivateZone>"
    "</Config></HostedZone></HostedZones><DNSName>rwhq.net</DNSName></ListHostedZonesByNameResponse>"
)
CHANGE = "<ChangeResourceRecordSetsResponse><ChangeInfo><Id>/change/C1</Id><Status>PENDING</Status></ChangeInfo></ChangeResourceRecordSetsResponse>"


class Handler(http.server.BaseHTTPRequestHandler):
    def _send(self, code, body):
        self.send_response(code)
        self.end_headers()
        self.wfile.write(body.encode())

    def _log(self, line):
        with open(os.path.join(DIR, "requests"), "a") as f:
            f.write(line + "\n")

    def _signed(self):
        auth = self.headers.get("Authorization", "")
        token = self.headers.get("X-Amz-Security-Token")
        if token and "x-amz-security-token" not in auth:
            return False
        key = "ASIATEMP" if token == "TEMPTOKEN" else "AKIDTEST"
        return auth.startswith(f"AWS4-HMAC-SHA256 Credential={key}/") and "/us-east-1/route53/aws4_request" in auth

    def do_GET(self):
        if self.path.startswith("/ip/"):
            with open(os.path.join(DIR, "ip" + self.path[4:])) as f:
                return self._send(200, f.read())
        self._log(f"GET {self.path}")
        if self.path.startswith("/2013-04-01/hostedzonesbyname?") and self._signed():
            return self._send(200, ZONES)
        self._send(403, "<Error>unsigned or unknown</Error>")

    def do_POST(self):
        body = self.rfile.read(int(self.headers["Content-Length"])).decode()
        token = self.headers.get("X-Amz-Security-Token", "-")
        self._log(f"POST {self.path} token={token} " + body.replace("\n", ""))
        if self.path == "/2013-04-01/hostedzone/ZTEST/rrset" and self._signed():
            return self._send(200, CHANGE)
        self._send(403, "<Error>unsigned or unknown</Error>")

    def log_message(self, *args):
        pass


server = http.server.HTTPServer(("127.0.0.1", 0), Handler)
print(server.server_port, flush=True)
sys.stdout.close()
server.serve_forever()
