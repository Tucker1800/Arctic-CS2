"""Run on Windows with Arctic open. Sends synthetic GSI fixtures, not game data."""
import json
import os
import socket
from pathlib import Path

token = (Path(os.environ['LOCALAPPDATA']) / 'ArcticCS2/gsi-token.txt').read_text().strip()
fixture = {'auth': {'token': token}, 'provider': {'appid': 730},
           'map': {'name': 'TEST FIXTURE'}, 'round': {'phase': 'live'},
           'player': {'name': 'GSI test fixture', 'state': {'health': 73, 'armor': 50}}}

def request(body, extra=b'', length=None):
    if isinstance(body, dict):
        body = json.dumps(body).encode()
    header = b'POST / HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Length: ' + str(len(body) if length is None else length).encode()
    with socket.create_connection(('127.0.0.1', 3000), timeout=4) as client:
        client.sendall(header + b'\r\n' + extra + b'\r\n' + body)
        return client.recv(1024).split(b'\r\n')[0]

assert b'200' in request(fixture)
fixture['auth']['token'] = 'invalid'
assert b'400' in request(fixture)
assert b'400' in request(b'{')
assert b'400' in request(b'{}', extra=b'Content-Length: 2\r\n')
assert b'400' in request(b'{}', extra=b'Transfer-Encoding: chunked\r\n')
assert b'400' in request(b'{}', length=262145)
print('Six HTTP integration checks passed. Confirm TEST FIXTURE in Visuals; it should expire after 15 seconds.')
