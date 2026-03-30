#!/usr/bin/env python3
"""
InkPanel OAuth2 Companion Helper
=================================
Performs the one-time OAuth2 authorization flow for:
  - Google Calendar (Authorization Code + refresh token)
  - Spotify Web API (PKCE Authorization Code + refresh token)

After completing the flow, this script outputs a JSON blob that you send
to the device via BLE using the CONFIG_WRITE characteristic.

Requirements:
  pip install requests

Usage:
  python3 auth_helper.py --service google  --client-id <id> --client-secret <secret>
  python3 auth_helper.py --service spotify --client-id <id>
"""

import argparse
import base64
import hashlib
import http.server
import json
import os
import secrets
import threading
import urllib.parse
import webbrowser

import requests

# ── Redirect URI (localhost callback server) ──────────────────────────────────
REDIRECT_URI = "http://localhost:8765/callback"
CALLBACK_PORT = 8765

# Received auth code via local HTTP server
_auth_code: str = ""
_server_done = threading.Event()


class _CallbackHandler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        global _auth_code
        parsed = urllib.parse.urlparse(self.path)
        params = urllib.parse.parse_qs(parsed.query)
        if "code" in params:
            _auth_code = params["code"][0]
            self.send_response(200)
            self.send_header("Content-Type", "text/html")
            self.end_headers()
            self.wfile.write(
                b"<h2>Authorization complete! You can close this tab.</h2>"
                b"<p>Return to the terminal to continue.</p>"
            )
        else:
            self.send_response(400)
            self.end_headers()
            self.wfile.write(b"<h2>Authorization failed.</h2>")
        _server_done.set()

    def log_message(self, *_):
        pass  # Suppress server logs


def _start_callback_server():
    server = http.server.HTTPServer(("localhost", CALLBACK_PORT), _CallbackHandler)
    t = threading.Thread(target=server.serve_forever)
    t.daemon = True
    t.start()
    return server


# ── Google Calendar OAuth2 ────────────────────────────────────────────────────

GOOGLE_AUTH_URL  = "https://accounts.google.com/o/oauth2/v2/auth"
GOOGLE_TOKEN_URL = "https://oauth2.googleapis.com/token"
GOOGLE_SCOPES    = "https://www.googleapis.com/auth/calendar.readonly"


def auth_google(client_id: str, client_secret: str) -> dict:
    global _auth_code
    _auth_code = ""
    _server_done.clear()

    params = {
        "client_id":     client_id,
        "redirect_uri":  REDIRECT_URI,
        "response_type": "code",
        "scope":         GOOGLE_SCOPES,
        "access_type":   "offline",
        "prompt":        "consent",
    }
    url = GOOGLE_AUTH_URL + "?" + urllib.parse.urlencode(params)

    server = _start_callback_server()
    print(f"\n[InkPanel] Opening browser for Google authorization...")
    webbrowser.open(url)

    _server_done.wait(timeout=120)
    server.shutdown()

    if not _auth_code:
        raise RuntimeError("Did not receive authorization code within 120 seconds.")

    # Exchange code for tokens
    resp = requests.post(GOOGLE_TOKEN_URL, data={
        "code":          _auth_code,
        "client_id":     client_id,
        "client_secret": client_secret,
        "redirect_uri":  REDIRECT_URI,
        "grant_type":    "authorization_code",
    })
    resp.raise_for_status()
    tokens = resp.json()

    return {
        "gcal_access":     tokens["access_token"],
        "gcal_refresh":    tokens["refresh_token"],
        "gcal_client_id":  client_id,
        "gcal_client_sec": client_secret,
    }


# ── Spotify PKCE OAuth2 ───────────────────────────────────────────────────────

SPOTIFY_AUTH_URL  = "https://accounts.spotify.com/authorize"
SPOTIFY_TOKEN_URL = "https://accounts.spotify.com/api/token"
SPOTIFY_SCOPES    = "user-read-currently-playing user-read-playback-state"


def _pkce_pair():
    verifier = secrets.token_urlsafe(64)
    digest = hashlib.sha256(verifier.encode()).digest()
    challenge = base64.urlsafe_b64encode(digest).rstrip(b"=").decode()
    return verifier, challenge


def auth_spotify(client_id: str) -> dict:
    global _auth_code
    _auth_code = ""
    _server_done.clear()

    verifier, challenge = _pkce_pair()
    state = secrets.token_hex(8)

    params = {
        "client_id":             client_id,
        "response_type":         "code",
        "redirect_uri":          REDIRECT_URI,
        "scope":                 SPOTIFY_SCOPES,
        "state":                 state,
        "code_challenge_method": "S256",
        "code_challenge":        challenge,
    }
    url = SPOTIFY_AUTH_URL + "?" + urllib.parse.urlencode(params)

    server = _start_callback_server()
    print(f"\n[InkPanel] Opening browser for Spotify authorization...")
    webbrowser.open(url)

    _server_done.wait(timeout=120)
    server.shutdown()

    if not _auth_code:
        raise RuntimeError("Did not receive authorization code within 120 seconds.")

    resp = requests.post(SPOTIFY_TOKEN_URL, data={
        "grant_type":    "authorization_code",
        "code":          _auth_code,
        "redirect_uri":  REDIRECT_URI,
        "client_id":     client_id,
        "code_verifier": verifier,
    }, headers={"Content-Type": "application/x-www-form-urlencoded"})
    resp.raise_for_status()
    tokens = resp.json()

    return {
        "sp_access":    tokens["access_token"],
        "sp_refresh":   tokens["refresh_token"],
        "sp_client_id": client_id,
    }


# ── CLI ────────────────────────────────────────────────────────────────────────

def main():
    parser = argparse.ArgumentParser(
        description="InkPanel OAuth2 companion helper",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog=__doc__,
    )
    parser.add_argument("--service",       required=True, choices=["google", "spotify"],
                        help="Which service to authorize")
    parser.add_argument("--client-id",     required=True, help="OAuth2 client ID")
    parser.add_argument("--client-secret", default="",
                        help="OAuth2 client secret (Google only)")
    args = parser.parse_args()

    try:
        if args.service == "google":
            if not args.client_secret:
                parser.error("--client-secret is required for Google")
            config = auth_google(args.client_id, args.client_secret)
        else:
            config = auth_spotify(args.client_id)
    except Exception as e:
        print(f"\n[ERROR] {e}")
        return 1

    blob = json.dumps(config, indent=2)
    print("\n" + "=" * 60)
    print("  Authorization successful!")
    print("  Send the following JSON to your InkPanel via BLE")
    print("  (CONFIG_WRITE characteristic):")
    print("=" * 60)
    print(blob)
    print("=" * 60)
    print("\nHint: use a BLE terminal app (e.g. nRF Connect) to write this")
    print("      to the InkPanel CONFIG characteristic while in BLE config mode.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
