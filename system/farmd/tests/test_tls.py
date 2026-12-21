# SPDX-License-Identifier: BSD-2-Clause
"""TLS and mutual TLS with throwaway certificates generated in a temp dir (skipped if openssl is unavailable)."""
import os, shutil, ssl, subprocess, tempfile, threading, unittest
import testutil
from testutil import make_cfg
from farmd import auth, client, server, service


def selfsigned(d, name, san=None):
    key, crt = os.path.join(d, name + ".key"), os.path.join(d, name + ".crt")
    cmd = ["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", key, "-out", crt, "-days", "2",
           "-subj", "/CN=" + name]
    if san:
        cmd += ["-addext", "subjectAltName=" + san]
    subprocess.run(cmd, check=True, capture_output=True)
    return key, crt


@unittest.skipUnless(shutil.which("openssl"), "openssl not installed")
class TlsTests(unittest.TestCase):
    def setUp(self):
        self.td = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.td, True)
        self.skey, self.scrt = selfsigned(self.td, "server", "IP:127.0.0.1")
        self.ckey, self.ccrt = selfsigned(self.td, "clientcert")
        self.tf = os.path.join(self.td, "tokens.json")
        self.tok = auth.create_token(self.tf, "a", ["submit"])

    def run_server(self, client_ca=None):
        cfg = make_cfg(os.path.join(self.td, "s"), tls={"cert": self.scrt, "key": self.skey, "client_ca": client_ca})
        farm = service.Farm(cfg, util_fn=testutil.Util())
        srvs = server.make_servers(cfg, farm, auth.Tokens(self.tf))
        threading.Thread(target=srvs[0].serve_forever, kwargs={"poll_interval": 0.05}, daemon=True).start()
        self.addCleanup(lambda: (srvs[0].shutdown(), srvs[0].server_close(), farm.shutdown()))
        return "https://127.0.0.1:%d" % srvs[0].server_address[1]

    def test_tls_with_pinned_ca_and_token(self):
        url = self.run_server()
        self.assertEqual(client.Client(url, token=self.tok, ca_file=self.scrt).status()["accepting"], "run")
        with self.assertRaises(ssl.SSLError):
            client.Client(url, token=self.tok).health()              # system CAs do not know this server

    def test_mutual_tls_requires_client_certificate_and_token(self):
        url = self.run_server(client_ca=self.ccrt)
        ok = client.Client(url, token=self.tok, ca_file=self.scrt, cert_file=self.ccrt, key_file=self.ckey)
        self.assertEqual(ok.status()["accepting"], "run")
        with self.assertRaises((ssl.SSLError, OSError)):
            client.Client(url, token=self.tok, ca_file=self.scrt).health()      # no client certificate
        with self.assertRaises(client.FarmError):
            client.Client(url, token="wrong", ca_file=self.scrt, cert_file=self.ccrt, key_file=self.ckey).status()


if __name__ == "__main__":
    unittest.main()
