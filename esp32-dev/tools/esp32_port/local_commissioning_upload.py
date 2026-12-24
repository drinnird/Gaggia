#!/usr/bin/env python3
"""Acquisition-only USB provisioning. Requires pyserial and (identity) OpenSSL.
Never enables actuators; never sends credentials over the network.
"""
import argparse
import getpass
import hashlib
import json
import os
import pathlib
import struct
import subprocess
import tempfile
import time
import zlib


def identity(cert, key, password, ssid=b"", wifi=b""):
    if not (0 < len(cert) <= 4096 and 0 < len(key) <= 1024 and 15 <= len(password) <= 128 and b'\0' not in password):
        raise ValueError('Invalid DER lengths or owner passphrase length')
    salt = os.urandom(32)
    verifier = struct.pack('<II', 1, 600000) + salt + hashlib.pbkdf2_hmac('sha256', password, salt, 600000)
    result = bytearray(5299)
    if bool(ssid) != bool(wifi) or (ssid and not (1 <= len(ssid) <= 32 and 8 <= len(wifi) <= 63 and b'\0' not in ssid+wifi)):
        raise ValueError('Invalid Wi-Fi credentials')
    result[:4] = b'GCF\x01' if ssid else b'GCF\x02'
    result[4:6] = bytes((len(ssid), len(wifi)))
    result[12:12+len(ssid)] = ssid
    result[44:44+len(wifi)] = wifi
    struct.pack_into('<HH', result, 6, len(cert), len(key))
    result[107:107+len(cert)] = cert
    result[4203:4203+len(key)] = key
    result[5227:5299] = verifier
    return result


def ssl(*args, data=None):
    # Do not include OpenSSL diagnostic output in errors; key material stays local.
    try:
        return subprocess.run(['openssl', *args], input=data, capture_output=True, check=True, timeout=30).stdout
    except (OSError, subprocess.SubprocessError):
        raise ValueError('OpenSSL command failed; check installation and certificate/key format') from None


def validate_identity(cert, key):
    cert_pub = ssl('x509', '-inform', 'DER', '-pubkey', '-noout', data=cert)
    key_pub = ssl('pkey', '-inform', 'DER', '-pubout', data=key)
    if cert_pub != key_pub:
        raise ValueError('Certificate and private key do not match')
    details = ssl('pkey', '-pubin', '-text', '-noout', data=key_pub)
    if b'ASN1 OID: prime256v1' not in details:
        raise ValueError('The device requires an ECDSA P-256 key')
    # Require the actual DNS SAN (CN alone is not sufficient for modern browsers).
    san = ssl('x509', '-inform', 'DER', '-noout', '-ext', 'subjectAltName', data=cert)
    if b'DNS:gaggia.local' not in [x.strip() for x in san.splitlines()[-1].split(b',')]:
        raise ValueError('Certificate must contain the exact DNS SAN gaggia.local')
    ssl('x509', '-inform', 'DER', '-checkend', '0', '-noout', data=cert)
    return ssl('x509', '-inform', 'DER', '-outform', 'PEM', data=cert)


def generate_identity():
    # Unique per invocation; private key exists only in a private temporary dir
    # and the upload payload. No default password or shared certificate/key.
    with tempfile.TemporaryDirectory(prefix='gaggia-identity-') as tmp:
        root = pathlib.Path(tmp)
        pem = root / 'key.pem'; cert = root / 'cert.der'
        ssl('req', '-new', '-x509', '-newkey', 'ec', '-pkeyopt', 'ec_paramgen_curve:prime256v1',
            '-nodes', '-sha256', '-days', '365', '-subj', '/CN=gaggia.local',
            '-addext', 'subjectAltName=DNS:gaggia.local', '-addext', 'basicConstraints=critical,CA:FALSE',
            '-addext', 'keyUsage=critical,digitalSignature', '-addext', 'extendedKeyUsage=serverAuth',
            '-keyout', str(pem), '-outform', 'DER', '-out', str(cert))
        der = ssl('ec', '-in', str(pem), '-outform', 'DER')
        return cert.read_bytes(), der


def receipt(port, command, field, expected, timeout=20):
    if isinstance(expected, str): expected = (expected,)
    port.write(command + b'\n')
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        try:
            response = json.loads(port.readline())
        except (ValueError, UnicodeError):
            continue
        if isinstance(response, dict) and field in response:
            if response[field] not in expected:
                raise RuntimeError('Device rejected command: ' + str(response[field])[:80])
            return response
    raise TimeoutError('No local commissioning receipt')


def send(port, command, expected):
    return receipt(port, command, 'local_import', expected)['local_import']


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--port', required=True)
    sub = p.add_subparsers(dest='kind', required=True)
    sub.add_parser('fs-status')
    f = sub.add_parser('fs-init'); f.add_argument('--allow-erase-unmountable', action='store_true', required=True)
    i = sub.add_parser('identity'); i.add_argument('--cert-der', type=pathlib.Path); i.add_argument('--key-der', type=pathlib.Path)
    i.add_argument('--wifi-setup', action='store_true', help='Prompt locally for station Wi-Fi on operational first boot'); i.add_argument('--generate', action='store_true'); i.add_argument('--public-cert-out', type=pathlib.Path, required=True)
    d = sub.add_parser('delivery'); d.add_argument('bundle', type=pathlib.Path)
    a = p.parse_args()
    data = None; public = None
    if a.kind == 'identity':
        if a.generate == bool(a.cert_der or a.key_der) or (not a.generate and not (a.cert_der and a.key_der)):
            p.error('Choose --generate or both --cert-der and --key-der')
        if a.public_cert_out.exists(): p.error('Public certificate destination already exists')
        cert, key = generate_identity() if a.generate else (a.cert_der.read_bytes(), a.key_der.read_bytes())
        public = validate_identity(cert, key)
        password = getpass.getpass('New local web owner passphrase: ')
        if password != getpass.getpass('Confirm passphrase: '): raise SystemExit('Passphrases differ')
        ssid = input('Wi-Fi SSID: ').encode('utf-8') if a.wifi_setup else b''
        wifi = getpass.getpass('Wi-Fi password: ').encode('utf-8') if a.wifi_setup else b''
        data = identity(cert, key, password.encode('utf-8'), ssid, wifi)
        del wifi
        del password, key
        start = b'LOCAL IDENTITY'
        # Save the public cert before sending the private key, so a successful
        # upload followed by a lost USB receipt does not lose the trust anchor.
        with a.public_cert_out.open('xb') as out: out.write(public)
        print('Public certificate SHA-256:', hashlib.sha256(cert).hexdigest())
        print('Self-signed certificate: verify fingerprint before trusting it locally.')
    elif a.kind == 'delivery':
        data = bytearray(a.bundle.read_bytes())
        if len(data) < 12 or len(data) > 98604 or data[:4] != b'GDI1' or zlib.crc32(data[:-4]) != struct.unpack_from('<I',data,len(data)-4)[0]: raise SystemExit('Invalid delivery bundle')
        start = b'LOCAL DELIVERY ' + str(len(data)).encode()
    try:
        import serial
        with serial.Serial(a.port,115200,timeout=1,write_timeout=5) as port:
            time.sleep(2)
            port.reset_input_buffer()
            if a.kind == 'fs-status':
                print(send(port,b'LOCAL FS STATUS',('filesystem_ready','filesystem_unavailable'))); return
            if a.kind == 'fs-init':
                print('This can erase an unmountable filesystem, including previously saved data. Mountable filesystems are preserved.')
                if input('Type ERASE UNMOUNTABLE to continue: ') != 'ERASE UNMOUNTABLE': raise SystemExit('Cancelled')
                print(send(port,b'LOCAL FS INIT ERASE',('filesystem_ready','filesystem_initialized'))); return
            send(port,start,'ready')
            for j in range(0,len(data),72): send(port,b'LOCAL DATA '+data[j:j+72].hex().encode(),'chunk')
            send(port,b'LOCAL COMMIT','imported_not_qualified')
            if a.kind == 'identity' and a.wifi_setup: send(port,b'LOCAL REBOOT','rebooting')
        print('Local data imported and verified by device; not machine qualification.')
    finally:
        if data is not None: data[:] = b'\0'*len(data)
if __name__ == '__main__': main()
