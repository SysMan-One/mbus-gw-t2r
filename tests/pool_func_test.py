#!/usr/bin/env python3
"""Functional test of the request pool (V.01-06): a MODBUS RTU slave on a pty, the gateway with a small pool,
many concurrent MODBUS TCP clients, a request sent by pieces, a client which goes away mid-request.

Usage: pool_func_test.py <gateway binary> [--workers N] [--clients N] [--requests N]
Exit 0 - every answer is right.
"""
import argparse, os, pty, select, socket, struct, subprocess, sys, tempfile, threading, time, tty

def crc16(data):
    crc = 0xFFFF
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = (crc >> 1) ^ 0xA001 if crc & 1 else crc >> 1
    return struct.pack('<H', crc)

REGS = {a: 1000 + a for a in range(200)}

def slave(fd, stop):
    buf = b''
    while not stop.is_set():
        r, _, _ = select.select([fd], [], [], 0.005)
        if r:
            buf += os.read(fd, 512)
            continue
        if not buf:
            continue
        f, buf = buf, b''
        if len(f) < 8 or crc16(f[:-2]) != f[-2:] or f[0] != 1:
            continue
        fc = f[1]
        if fc in (3, 4):
            a, n = struct.unpack('>HH', f[2:6])
            body = bytes([1, fc, 2 * n]) + b''.join(struct.pack('>H', REGS.get(x, 0)) for x in range(a, a + n))
        elif fc == 6:
            a, v = struct.unpack('>HH', f[2:6]); REGS[a] = v; body = f[:6]
        else:
            body = bytes([1, fc | 0x80, 1])
        time.sleep(0.002)
        os.write(fd, body + crc16(body))

def xfer(s, tid, pdu, pieces=False):
    adu = struct.pack('>HHHB', tid, 0, len(pdu) + 1, 1) + pdu
    if pieces:
        for b in adu:
            s.sendall(bytes([b])); time.sleep(0.01)
    else:
        s.sendall(adu)
    hdr = b''
    while len(hdr) < 7:
        d = s.recv(7 - len(hdr))
        if not d:
            raise RuntimeError('closed')
        hdr += d
    rtid, _, ln, _ = struct.unpack('>HHHB', hdr)
    body = b''
    while len(body) < ln - 1:
        body += s.recv(ln - 1 - len(body))
    if rtid != tid:
        raise RuntimeError(f'tid {rtid} != {tid}')
    return body

def client(port, cid, nreq, errs):
    try:
        s = socket.create_connection(('127.0.0.1', port), timeout=20)
        for i in range(nreq):
            addr = (cid * 7 + i) % 190
            r = xfer(s, (cid << 8 | i) & 0xFFFF, struct.pack('>BHH', 3, addr, 2), pieces=(i == 0 and cid == 0))
            want = bytes([3, 4]) + struct.pack('>HH', REGS[addr], REGS[addr + 1])
            if r != want:
                errs.append(f'client {cid} req {i}: {r.hex()} != {want.hex()}')
        s.close()
    except Exception as e:
        errs.append(f'client {cid}: {e!r}')

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('gateway')
    ap.add_argument('--workers', type=int, default=2)
    ap.add_argument('--clients', type=int, default=8)
    ap.add_argument('--requests', type=int, default=25)
    ap.add_argument('--port', type=int, default=15502)
    a = ap.parse_args()

    mfd, sfd = pty.openpty()
    tty.setraw(mfd)
    sname = os.ttyname(sfd)
    stop = threading.Event()
    threading.Thread(target=slave, args=(mfd, stop), daemon=True).start()

    d = tempfile.mkdtemp(prefix='t2rpool-', dir=os.environ.get('TMPDIR'))
    conf = os.path.join(d, 'settings.conf')
    open(conf, 'w').write(f'''workers = {a.workers};
listeners = ( {{ bind = "TCP:127.0.0.1:{a.port}"; connlm = {a.clients + 2}; idletmo = 30; target = "{sname}"; }} );
serials = ( {{ device = "{sname}"; chars = "115200, 8, N, 1"; iotmo = 1000; }} );
''')
    log = open(os.path.join(d, 'gw.log'), 'w')
    gw = subprocess.Popen([a.gateway, f'/settings={conf}', '/control=NONE'], stdout=log, stderr=subprocess.STDOUT)
    try:
        for _ in range(50):
            try:
                socket.create_connection(('127.0.0.1', a.port), timeout=1).close(); break
            except OSError:
                time.sleep(0.1)
        # a client which goes away in the middle of a request: the session must end, the pool must live on
        s = socket.create_connection(('127.0.0.1', a.port)); s.sendall(b'\x00\x01\x00\x00\x00'); s.close()

        errs = []
        t0 = time.time()
        th = [threading.Thread(target=client, args=(a.port, c, a.requests, errs)) for c in range(a.clients)]
        [t.start() for t in th]; [t.join(60) for t in th]
        dt = time.time() - t0
        n = a.clients * a.requests
        print(f'{n} requests by {a.clients} clients, {a.workers} workers: {dt:.2f} s, {len(errs)} errors')
        for e in errs[:10]:
            print('  ', e)
        return 1 if errs or gw.poll() is not None else 0
    finally:
        gw.terminate(); gw.wait(10); stop.set()
        log.close()
        print('log:', os.path.join(d, 'gw.log'))

if __name__ == '__main__':
    sys.exit(main())
