#!/usr/bin/env python3
#
# Self-contained reproducers of the field reports and fixed bugs (pty pair + fake RTU slave + gateway + MBAP clients):
#
#   tests/issues_test.py [--gw ./build/mbusgw-t2r] icrnl|late|replug|rawreplug|gone|flow|settings|all
#
#   icrnl	- the gateway's tty is left with ICRNL (a fresh port), the answers carry 0x0D octets: no CRC16ERR expected
#   late	- the slave answers a bit later than <iotmo>, two clients write and read back their own registers:
#		  no foreign data with the success status is expected
#   rawreplug	- the same for a RAW listener: no device - the client gets a FIN at once, a running session is closed
#   gone	- V.01-01ECO01: a client which closes while its request waits for a busy line (a dead unit ahead
#		  of it) is dropped - no line I/O, its <connlm> slot is free for the next client; a half-closed
#		  client (shutdown(SHUT_WR)) gets its answer on a free line, not after such a wait; <idletmo>
#		  still ends an idle session after an answer
#   flow	- V.01-01ECO04: <flow> NONE, RTS/CTS, XON/XOFF (RAW) - the termios of the gateway's tty (a pty has no CTS
#		  line: the handshake itself is not tested); a RAW client closed (a FIN) while an XOFF stops the pty
#		  frees it (RAWSTALL; a real UART takes a page into its driver first) and the next session goes out;
#		  DSR/DTR, an unknown value, a number give CFG-W-BADKWD/VTYPE and NONE (the default) is taken (V.01-04);
#		  RTS/CTS + rs485 and XON/XOFF under MODBUS are refused
#   scan	- V.01-04ECO09: <bind> and <chars> by $SCAN_FAO (StarLet 1.9.1), the real gateway's /CHECK on one settings file per
#		  value: the forms the old sscanf()/atoi() code took are taken with the same meaning (except the port with
#		  leading zeros, misread before), the bad ones are refused with the column; a sign and a tail after the
#		  last field were taken by the old code and are refused now on purpose
#   adu	- V.01-04ECO11: the MBAP requests out of the rules - a request of 2..5 octets to the time stamp unit is not
#		  answered with a time stamp (its <sa>/<qty> were the leftover of the previous request); a PDU of 254..256
#		  octets is refused (PDULONG, the connection is closed), 253 goes to the line; a client which sends
#		  requests and does not read the answers does not hold a session thread in send() and does not spin it;
#		  V.01-04ECO12: an answer to a read with another byte count fails at once (BCMISM, exception 4, no wait for
#		  iotmo), an exception answer to qty 0 is not taken for one; a short echo of a write is ECHOSHORT; SIGUSR1
#		  toggles the trace, SIGTERM ends it
#   devopen	- V.01-04ECO13: at the start only an absent device is retried (DEVABSENT, the TCP port works); a serial port
#		  without access rights (EACCES) or a file which is not a terminal (ENOTTY) stops its TCP port (TGTOPNERR), the
#		  other TCP port works; none started - NOLSNRUP and the exit; a busy port (TIOCEXCL) is retried and taken once free;
#		  V.01-04ECO14: a device which comes back at run time without the access rights is told once (DEVOPNERR, errno 13)
#		  and taken once they are fixed
#   settings	- V.01-03: a file with several mistakes - all are told with their lines (yaLIBCFG schema, CFG-E-...)
#		  and the file is refused (CFGREJECT); names regardless of case, comments
#   replug	- the device behind a symlink disappears (the pty master is closed) and comes back (a new pty): the busy
#		  and the idle cases, and the device absent at the start; exception 0x0A while it is away, normal answers after
#
# SPDX-License-Identifier: Apache-2.0
#
# MODIFICATION HISTORY:
#	02-NOV-2026	CLD	X.00-13ECO07: Initial revision.
#	02-NOV-2026	CLD	X.00-14ECO02: rawreplug - a RAW listener with an absent / unplugged / returned device.
#	17-NOV-2026	CLD	V.01-01ECO01: gone - a client gone while waiting for a busy line, half-close, idletmo.
#	22-NOV-2026	CLD	V.01-01ECO04: flow - the <flow> key of a serial.
#	22-NOV-2026	CLD	V.01-02ECO01: flow - the RAW client closes by itself (a FIN), no takeover before RAWSTALL.
#	22-NOV-2026	CLD	V.01-02ECO02: late - lategd = 100 msec by default (was the gateway default 50 - a 10 msec margin over the
#				lateness of the slave; a slow CI runner gave foreign_r 1, TheWorks 47-30).
#	22-NOV-2026	CLD	V.01-03: flow - the refused settings are told by the yaLIBCFG schema (CFG-E-..., CFGREJECT).
#	22-NOV-2026	CLD	V.01-03ECO01: settings - a leading zero is octal (yaLIBCFG X.01-03), 08 is BADNUM, the ! comment.
#	23-NOV-2026	CLD	V.01-04: a bad value of a setting with a default is a warning, the default is taken (yaLIBCFG
#				X.01-04, CFG$M_FALLBACK): flow - DSR/DTR, HW, 1 run with NONE; settings - soft (the defaults,
#				the good parts of <chars> kept, CHARSDEF, CFGDEFAULTS), bad (the errors refuse, the soft ones
#				are CFG-W and are not counted), mode (no default: refused).
#	29-NOV-2026	CLD	V.01-04ECO09: scan - the end-to-end group over <bind> and <chars> ($SCAN_FAO): 6 + 4 good, 15 + 17 refused values (42)
#				(the idea and the value list of an independent attempt, RRL's branch scanfao-4895; the texts are ours).
#	01-DEC-2026	CLD	V.01-04ECO11: adu - a short request to the time stamp unit, a PDU over 253 octets, a client which
#				does not read (the findings D2, D4, D3 of the review of V.01-04ECO07).
#	01-DEC-2026	CLD	V.01-04ECO12: adu - bc-short/bc-long (BCMISM), bc-qty0, echo-short (ECHOSHORT), sigusr1/sigterm (a regression guard of the sigaction()
#				handler, the mask and SA_RESTART are not tested); Slave
#				takes <bcd> (a byte count delta per unit) and <echo_short> (units answering a write by 4 octets).
#	02-DEC-2026	CLD	V.01-04ECO13: devopen - an absent / unusable serial port at the start (the finding D8 of the review).
#	03-DEC-2026	RRL	V.01-04ECO14: devopen/reacces - a device back without the access rights (TheWorks 49-62); the header of
#				flow: a bad value is a warning and the default is taken since V.01-04, not refused (TheWorks 49-73).
#	30-DEC-2026	CLD	V.01-06: macOS - adu/noread without /proc (no threads, no CPU time), flow/XON/XOFF without RAWSTALL
#				(a stopped tty takes the write), devopen/busy skipped (a pty there keeps no TIOCEXCL).
#
import argparse, os, pty, random, select, socket, struct, subprocess, sys, tempfile, termios, threading, time, tty

ap = argparse.ArgumentParser()
ap.add_argument('--gw', default='./build/mbusgw-t2r')
ap.add_argument('--port', type=int, default=5602)
ap.add_argument('--secs', type=int, default=30)
ap.add_argument('--lategd', type=int, default=100, help='late: <lategd> of the serial, msec (default 100: the 40 msec lateness of the slave + 60 msec)')
ap.add_argument('test', choices=['icrnl', 'late', 'replug', 'rawreplug', 'gone', 'flow', 'settings', 'scan', 'adu', 'devopen', 'all'])
a = ap.parse_args()
GW = os.path.abspath(a.gw)
TMP = tempfile.mkdtemp(prefix='t2r_issues_')


def crc16(d):
    crc = 0xFFFF
    for b in d:
        crc ^= b
        for _ in range(8):
            crc = (crc >> 1) ^ 0xA001 if crc & 1 else crc >> 1
    return crc


def rtu(pdu):
    c = crc16(pdu)
    return pdu + bytes([c & 0xFF, c >> 8])


class Line:
    """A pty pair: the gateway opens the slave side by name, the fake RTU device works on the master side."""

    def __init__(self, raw_slave=True):
        self.m, self.s = pty.openpty()
        tty.setraw(self.m)
        if raw_slave:
            tty.setraw(self.s)
        else:					# A fresh port: cooked, ICRNL is on
            at = termios.tcgetattr(self.s)
            at[0] |= termios.ICRNL
            termios.tcsetattr(self.s, termios.TCSANOW, at)
        self.name = os.ttyname(self.s)

    def close(self):
        if getattr(self, 'slave', None):	# A read() blocked in another thread keeps the master open: stop it first
            self.slave.stop = True
            self.slave.join()
        for fd in (self.m, self.s):
            try:
                os.close(fd)
            except OSError:
                pass


class Slave(threading.Thread):
    """A fake RTU device (unit 1): holding registers, FC 3, 6, 16; an optional answer delay; units in mute never answer."""

    def __init__(self, line, regs=None, delay=None, mute=(), bcd=None, echo_short=()):
        super().__init__(daemon=True)
        self.line, self.regs, self.delay, self.mute = line, dict(regs or {}), delay, set(mute)
        self.bcd, self.echo_short = dict(bcd or {}), set(echo_short)	# Registers more (+)/fewer (-) than asked; a short echo
        self.answered, self.stop = 0, False
        self.muted = threading.Event()		# Set when a frame to a mute unit has arrived
        line.slave = self
        self.start()

    def run(self):
        buf = b''
        while not self.stop:
            if not select.select([self.line.m], [], [], 0.05)[0]:
                continue
            try:
                d = os.read(self.line.m, 512)
            except OSError:
                return				# The master is closed - the device is "unplugged"
            buf += d
            while len(buf) >= 8:
                fc = buf[1]
                n = 9 + buf[6] if fc == 16 else 8
                if len(buf) < n:
                    break
                req, buf = buf[:n], buf[n:]
                if crc16(req[:-2]) != req[-2] | (req[-1] << 8):
                    buf = b''
                    continue
                if req[0] in self.mute:
                    self.muted.set()
                    continue			# A dead device
                if self.delay:
                    time.sleep(self.delay())
                unit, sa, qty = req[0], *struct.unpack('>HH', req[2:6])
                if fc == 3 and not qty:
                    pdu = bytes([unit, 0x83, 3])		# ILLEGAL DATA VALUE: the exception is 5 octets as a normal answer to qty 0
                elif fc == 3:
                    n = qty + self.bcd.get(unit, 0)
                    pdu = bytes([unit, 3, 2 * n]) + b''.join(struct.pack('>H', self.regs.get(sa + i, 0)) for i in range(n))
                elif fc == 6:
                    self.regs[sa] = qty
                    pdu = req[:4] if unit in self.echo_short else req[:6]
                elif fc == 16:
                    for i in range(qty):
                        self.regs[sa + i] = struct.unpack('>H', req[7 + 2 * i:9 + 2 * i])[0]
                    pdu = req[:6]
                else:
                    pdu = bytes([unit, fc | 0x80, 1])
                try:
                    os.write(self.line.m, rtu(pdu))
                except OSError:
                    return
                self.answered += 1


class Gateway:
    def __init__(self, device, port, iotmo=1000, extra='', lextra=''):
        self.conf = os.path.join(TMP, f'gw{port}.conf')
        self.log = os.path.join(TMP, f'gw{port}.log')
        open(self.conf, 'w').write(f'''listeners = ( {{ bind = "TCP:127.0.0.1:{port}"; {lextra or 'connlm = 8;'} target = "{device}"; }} );
serials = ( {{ device = "{device}"; chars = "115200, 8, N, 1"; iotmo = {iotmo}; rs485 = 0; {extra} }} );
''')
        self.p = subprocess.Popen([GW, '/settings=' + self.conf], stdout=open(self.log, 'w'), stderr=subprocess.STDOUT)
        time.sleep(0.5)

    def stop(self):
        self.p.terminate()
        try:
            self.p.wait(5)
        except subprocess.TimeoutExpired:
            self.p.kill()

    def count(self, code):
        return open(self.log, errors='replace').read().count(code)


class Client:
    def __init__(self, port):
        self.sk = socket.create_connection(('127.0.0.1', port), timeout=10)
        self.tid = 0

    def req(self, pdu):
        """Return (ok, pdu): ok = False and the exception code in pdu[2] for an exception answer."""
        self.tid = (self.tid + 1) & 0xFFFF
        self.sk.sendall(struct.pack('>HHH', self.tid, 0, len(pdu)) + pdu)
        hdr = self.recvn(7)
        tid, _, ln = struct.unpack('>HHH', hdr[:6])
        body = hdr[6:] + self.recvn(ln - 1)
        assert tid == self.tid, f'tid {tid} != {self.tid}'
        return not (body[1] & 0x80), body

    def recvn(self, n):
        d = b''
        while len(d) < n:
            c = self.sk.recv(n - len(d))
            if not c:
                raise ConnectionError('closed by the gateway')
            d += c
        return d

    def read(self, sa, qty=1):
        return self.req(bytes([1, 3]) + struct.pack('>HH', sa, qty))

    def write(self, sa, val):
        return self.req(bytes([1, 16]) + struct.pack('>HHB', sa, 1, 2) + struct.pack('>H', val))

    def close(self):
        self.sk.close()


def report(name, ok, text):
    print(f'{"PASS" if ok else "FAIL"}  {name}: {text}', flush=True)
    return ok


def t_icrnl():
    line = Line(raw_slave=False)
    Slave(line, regs={i: 0x0D0D for i in range(16)})
    gw = Gateway(line.name, a.port)
    c = Client(a.port)
    bad = sum(1 for _ in range(50) if not c.read(0, 8)[0])
    c.close(); gw.stop(); line.close()
    return report('icrnl', bad == 0 and gw.count('CRC16ERR') == 0, f'{bad} of 50 reads failed, CRC16ERR {gw.count("CRC16ERR")}')


def t_late():
    line = Line()
    Slave(line, delay=lambda: random.uniform(0.180, 0.240))		# iotmo 200: some answers are late by up to 40 msec
    # The guard window must cover the lateness with a margin: an answer to a read carries nothing of its request,
    # a late one after <lategd> is taken by the next read (foreign_r). The old gateway default (iotmo / 4 = 50) left
    # 10 msec - a shared CI runner (presumably holding the slave thread longer) failed once (V.01-02ECO01, arm64);
    # since V.01-02ECO02 the default is iotmo / 2 (100 here), it is given explicitly to keep the test independent of it.
    gw = Gateway(line.name, a.port + 1, iotmo=200, extra=f'lategd = {a.lategd};')
    stats = {'ok': 0, 'exc': 0, 'foreign_w': 0, 'foreign_r': 0}
    lk = threading.Lock()

    def worker(k):
        c = Client(a.port + 1)
        sa, hi = 0x2000 + 4 * k, 0x8000 * k				# Disjoint value ranges: the owner is in bit 15
        end = time.time() + a.secs
        while time.time() < end:
            v = hi | random.randrange(0x8000)
            ok, r = c.write(sa, v)
            with lk:
                if not ok:
                    stats['exc'] += 1
                elif struct.unpack('>H', r[2:4])[0] != sa:
                    stats['foreign_w'] += 1
                else:
                    stats['ok'] += 1
            ok, r = c.read(sa)
            with lk:
                if not ok:
                    stats['exc'] += 1
                elif (struct.unpack('>H', r[3:5])[0] & 0x8000) != hi:
                    stats['foreign_r'] += 1
                else:
                    stats['ok'] += 1
        c.close()

    th = [threading.Thread(target=worker, args=(k,)) for k in (0, 1)]
    [t.start() for t in th]
    [t.join() for t in th]
    gw.stop(); line.close()
    expect = stats['foreign_w'] + stats['foreign_r'] == 0 if a.lategd != 0 else stats['foreign_w'] == 0	# lategd 0: the echo check only
    return report('late', expect,
                  f'{stats}, NOANSWER {gw.count("NOANSWER")}, ECHOMISM {gw.count("ECHOMISM")}, LATEANS {gw.count("LATEANS")}')


def t_replug():
    link = os.path.join(TMP, 'ttyRS485')
    res = True

    def plug():
        ln = Line()
        Slave(ln, regs={0: 0x1234})
        tmp = link + '.new'
        os.symlink(ln.name, tmp)
        os.replace(tmp, link)
        return ln

    def unplug(ln):
        ln.close()
        os.unlink(link)

    def until_ok(c, secs=5):
        t0 = time.time()
        codes = set()
        while time.time() - t0 < secs:
            ok, r = c.read(0)
            if ok:
                return time.time() - t0, codes
            codes.add(r[2])
            time.sleep(0.05)
        return None, codes

    # 1. Busy line: the device goes away under the polling, comes back
    ln = plug()
    gw = Gateway(link, a.port + 2)
    c = Client(a.port + 2)
    ok0 = c.read(0)[0]
    unplug(ln)
    codes = set()
    for _ in range(20):
        ok, r = c.read(0)
        codes.add(None if ok else r[2])
        time.sleep(0.05)
    ln = plug()
    t, _ = until_ok(c)
    res &= report('replug/busy', ok0 and codes == {0x0A} and t is not None,
                  f'answers while away {codes}, back after {t if t is None else round(t, 2)} s')

    # 2. Idle line: nobody talks to the device while it is away
    unplug(ln)
    time.sleep(3)							# The idle check must notice the hangup and close the old descriptor
    lost = gw.count('DEVLOST')
    ln = plug()
    time.sleep(2.5)
    t, codes = until_ok(c, 3)
    res &= report('replug/idle', lost >= 2 and t is not None and t < 0.5,
                  f'DEVLOST {lost} (2 expected by now), first request after the replug {t if t is None else round(t, 2)} s, {codes}')
    c.close(); gw.stop(); unplug(ln)

    # 3. The device is absent at the start: the listener is up anyway
    gw = Gateway(link, a.port + 3)
    try:
        c = Client(a.port + 3)
        ok, r = c.read(0)
        away = (not ok) and r[2] == 0x0A
        ln = plug()
        t, _ = until_ok(c)
        res &= report('replug/start', away and t is not None, f'0x0A while absent: {away}, back after {t if t is None else round(t, 2)} s')
        c.close(); unplug(ln)
    except OSError as e:
        res &= report('replug/start', False, f'no listener: {e}')
    gw.stop()
    return res


class Echo(threading.Thread):
    """A transparent device: every octet comes back."""

    def __init__(self, line):
        super().__init__(daemon=True)
        self.line, self.stop = line, False
        line.slave = self
        self.start()

    def run(self):
        while not self.stop:
            if select.select([self.line.m], [], [], 0.05)[0]:
                try:
                    os.write(self.line.m, os.read(self.line.m, 4096))
                except OSError:
                    return


def t_rawreplug():
    link = os.path.join(TMP, 'ttyRAW')
    res = True

    def plug():
        ln = Line()
        Echo(ln)
        os.symlink(ln.name, link + '.new')
        os.replace(link + '.new', link)
        return ln

    def unplug(ln):
        ln.close()
        os.unlink(link)

    def session(timeout=3):
        """Return the echo of a probe, b'' for a FIN without data."""
        sk = socket.create_connection(('127.0.0.1', a.port + 4), timeout=timeout)
        try:
            sk.sendall(b'probe\r\n')
            d = b''
            while len(d) < 7:
                c = sk.recv(64)
                if not c:
                    break
                d += c
            return d, sk
        except (socket.timeout, ConnectionResetError):
            return None, sk

    gw = Gateway(link, a.port + 4, lextra='mode = "RAW";')			# Absent at the start
    d, sk = session(); sk.close()
    res &= report('rawreplug/absent', d == b'', f'reply {d!r} (a FIN without data expected)')
    ln = plug()
    time.sleep(1.5)
    d, sk = session()
    res &= report('rawreplug/plugged', d == b'probe\r\n', f'reply {d!r}')
    unplug(ln)								# Under a running session
    sk.settimeout(3)
    try:
        c = sk.recv(64)
    except OSError as e:
        c = repr(e).encode()
    sk.close()
    time.sleep(0.5)
    res &= report('rawreplug/unplugged', c == b'' and gw.count('DEVLOST') == 1, f'session end {c!r}, DEVLOST {gw.count("DEVLOST")}')
    ln = plug()
    time.sleep(1.5)
    d, sk = session(); sk.close()
    res &= report('rawreplug/back', d == b'probe\r\n', f'reply {d!r}')
    gw.stop(); unplug(ln)
    return res


def t_gone():
    line = Line()
    sl = Slave(line, regs={0: 0x1234}, mute=(9,))
    port = a.port + 5
    gw = Gateway(line.name, port, iotmo=1500, extra='lategd = 300;', lextra='connlm = 2; idletmo = 3;')
    rd = lambda unit: bytes([unit, 3]) + struct.pack('>HH', 0, 1)
    mbap = lambda pdu: struct.pack('>HHH', 1, 0, len(pdu)) + pdu
    res = True

    def half():
        """Send a request, shutdown(SHUT_WR), read: the answer, b'' for a FIN, None if nothing came in 6 s."""
        sk = socket.create_connection(('127.0.0.1', port), timeout=6)
        try:
            sk.sendall(mbap(rd(1)))
            sk.shutdown(socket.SHUT_WR)
            return sk.recv(64)
        except socket.timeout:
            return None
        except OSError:
            return b''
        finally:
            sk.close()

    def holder():
        """A request to the dead unit 9 holds the line for iotmo + lategd; returns once the line is taken by it."""
        sl.muted.clear()
        c = Client(port)
        threading.Thread(target=lambda: (c.req(rd(9)), c.close()), daemon=True).start()
        if not sl.muted.wait(3):
            raise RuntimeError('the request to the dead unit has not reached the line')
        time.sleep(0.05)

    try:
        d = half()
        res &= report('gone/halfclose-free', d is not None and len(d) == 11 and d[7] == 3, f'answer {d.hex() if d else d}')

        time.sleep(0.5)
        holder()
        n0 = sl.answered
        b = socket.create_connection(('127.0.0.1', port), timeout=5)	# Takes the 2nd <connlm> slot, waits for the line
        b.sendall(mbap(rd(1)))
        time.sleep(0.8)							# More than one lock slice in the queue
        b.close()
        time.sleep(0.8)							# Its session notices it within a slice
        ok, nb = False, sl.answered - n0				# B's request must not have reached the line
        try:
            c = Client(port)						# Would be CONNLIMIT if B still held its slot
            try:
                ok = c.read(0)[0]
            finally:
                c.close()
        except (OSError, ConnectionError):
            pass
        time.sleep(0.3)
        res &= report('gone/queued-close', ok and nb == 0 and sl.answered - n0 == 1 and gw.count('CONNLIMIT') == 0,
                      f'next client ok {ok}, RTU answers {nb} before it and {sl.answered - n0} in all (0 and 1 expected), '
                      f'CONNLIMIT {gw.count("CONNLIMIT")}')

        time.sleep(2)
        holder()
        n0 = sl.answered
        d = half()
        time.sleep(2)							# The holder's hold is over: a request run late would show now
        res &= report('gone/halfclose-busy', d == b'' and sl.answered == n0,
                      f'reply {d.hex() if d else d} (a FIN expected), RTU answers {sl.answered - n0} (0 expected)')

        time.sleep(0.5)
        c = Client(port)
        try:
            c.read(0)
            t = time.monotonic()
            c.sk.settimeout(10)
            try:
                e = c.sk.recv(64)
            except OSError:
                e = None
            dt = time.monotonic() - t
        finally:
            c.close()
        res &= report('gone/idletmo', e == b'' and 2.5 < dt < 8, f'closed after {dt:.1f} s (idletmo 3, checked once a 3 s poll)')
    except (OSError, ConnectionError, RuntimeError, AssertionError) as x:
        res = report('gone', False, f'aborted: {x!r}')
    finally:
        gw.stop(); line.close()
    return res


def t_flow():
    """<flow>: the termios of the gateway's tty (read through the slave fd the test holds), the refused settings (/CHECK)."""
    res = True
    for flow, mode, want_c, want_i in (('NONE', 'MODBUS', 0, 0), ('rts/cts', 'MODBUS', termios.CRTSCTS, 0),
                                       ('XON/XOFF', 'RAW', 0, termios.IXON | termios.IXOFF)):
        line = Line()
        at = termios.tcgetattr(line.s)			# An inherited flow control of the other kind must be cleared
        at[2] |= termios.CRTSCTS
        at[0] |= termios.IXON | termios.IXOFF | termios.IXANY
        termios.tcsetattr(line.s, termios.TCSANOW, at)
        if mode == 'MODBUS':
            Slave(line, regs={0: 0x1113})		# XON/XOFF octets in the answer: fine without IXON
        lx = 'mode = "RAW"; connlm = 1;' if mode == 'RAW' else ''
        gw = Gateway(line.name, a.port, extra=f'flow = "{flow}";', lextra=lx)
        try:
            time.sleep(0.5)
            at = termios.tcgetattr(line.s)
            c_ok = (at[2] & termios.CRTSCTS) == want_c
            i_ok = (at[0] & (termios.IXON | termios.IXOFF | termios.IXANY)) == want_i
            x_ok = flow != 'XON/XOFF' or (at[6][termios.VSTART] == b'\x11' and at[6][termios.VSTOP] == b'\x13')
            d_ok = gw.count('Flow: ' + flow.upper()) == 1
            io = True
            if mode == 'RAW':				# The device sends XOFF, the client goes, the next one must get through
                c = socket.create_connection(('127.0.0.1', a.port), timeout=5)
                time.sleep(0.3)
                os.write(line.m, b'\x13')
                time.sleep(0.3)
                c.sendall(b'stuck')
                time.sleep(0.3)
                c.close()				# A plain close (a FIN), no takeover: RAWSTALL must come by itself
                t = time.monotonic() + 18		# iotmo + 10 s + 1 + 2048 octets at 115200 (1 s)
                while gw.count('RAWSTALL') == 0 and time.monotonic() < t:
                    time.sleep(0.5)
                stall = gw.count('RAWSTALL') == 1 and gw.count('RAWKICK') == 0
                c = socket.create_connection(('127.0.0.1', a.port), timeout=5)
                time.sleep(0.3)
                c.sendall(b'probe')
                got, t = b'', time.monotonic() + 5
                while b'probe' not in got and time.monotonic() < t:
                    if select.select([line.m], [], [], 0.2)[0]:
                        got += os.read(line.m, 256)
                c.close()
                # macOS: a tty stopped by an XOFF takes these 5 octets into its queue (Linux: EAGAIN, the data waits
                # in the session) - no RAWSTALL there; the next session's TCOOFF/TCOON lets them (the gone client's
                # octets, Linux drops them) and the probe out. The stall path itself is not reached on macOS here.
                io = b'probe' in got and (stall or sys.platform == 'darwin')
            if mode == 'MODBUS':
                c = Client(a.port)
                ok, pdu = c.read(0)
                c.close()
                io = ok and pdu[3:5] == b'\x11\x13'
            res &= report(f'flow/{flow}', c_ok and i_ok and x_ok and d_ok and io and gw.count('FLOWNOTSET') == 0,
                          f'CRTSCTS {c_ok}, IXON/IXOFF/IXANY {i_ok}, VSTART/VSTOP {x_ok}, DEVADDED {d_ok}, I/O {io}')
        except (OSError, ConnectionError, AssertionError) as x:
            res &= report(f'flow/{flow}', False, f'aborted: {x!r}')
        finally:
            gw.stop(); line.close()

    for name, ser, code in (('dsr', 'flow = "DSR/DTR";', 'CFG-W-BADKWD'),	# V.01-04: a bad <flow> - NONE is taken
                            ('bogus', 'flow = "HW";', 'CFG-W-BADKWD'),
                            ('number', 'flow = 1;', 'CFG-W-VTYPE')):
        conf = os.path.join(TMP, f'flow_{name}.conf')
        open(conf, 'w').write(f'''listeners = ( {{ bind = "TCP:127.0.0.1:{a.port}"; target = "/dev/null"; }} );
serials = ( {{ device = "/dev/null"; chars = "9600, 8, N, 1"; {ser} }} );
''')
        p = subprocess.run([GW, '/settings=' + conf, '/check', '/control=NONE'], capture_output=True, text=True, timeout=10)
        out = p.stdout + p.stderr
        res &= report(f'flow/default-{name}', p.returncode == 0 and code in out and 'the default is taken' in out and 'Flow: NONE' in out
                      and 'CFGDEFAULTS' in out and 'CHECKOK' in out, f'exit {p.returncode}, {code} {code in out}, Flow: NONE {"Flow: NONE" in out}')

    for name, ser, lsn, code in (('rs485', 'flow = "RTS/CTS"; rs485 = 1;', '', 'RS-485 mode drives RTS'),
                                 ('xonmodbus', 'flow = "XON/XOFF";', '', 'a MODBUS listener needs NONE or RTS/CTS')):
        conf = os.path.join(TMP, f'flow_{name}.conf')
        open(conf, 'w').write(f'''listeners = ( {{ bind = "TCP:127.0.0.1:{a.port}"; {lsn} target = "/dev/null"; }} );
serials = ( {{ device = "/dev/null"; chars = "9600, 8, N, 1"; {ser} }} );
''')
        p = subprocess.run([GW, '/settings=' + conf, '/check', '/control=NONE'], capture_output=True, text=True, timeout=10)
        out = p.stdout + p.stderr
        if name == 'rs485' and 'SERNORS485' in out:	# A build without HAVE_TIOCRS485: rs485 is ignored, RTS/CTS is fine
            res &= report('flow/refused-rs485', p.returncode == 0, f'no RS485 support in this build, exit {p.returncode}')
            continue
        res &= report(f'flow/refused-{name}', p.returncode != 0 and code in out and 'CFGREJECT' in out, f'exit {p.returncode}, {code} {code in out}')
    return res


def t_settings():
    """V.01-03: the settings are checked by the yaLIBCFG schema - every problem at once, with the line, and the file is refused."""
    bad = '''listeners = (
  { bind = "TCP:127.0.0.1:5999"; target = "/dev/ttyQ9"; },                  # line 2: an undefined target
  { bind = "UDP:127.0.0.1:5998"; target = "/dev/null"; conlm = 4; }       # line 3: UDP, a typo (conlm)
);
serials = (
  { device = "/dev/null"; chars = "9600, 9, N, 1"; iotmo = 0; },            # line 6: data bits, iotmo
  { device = "/dev/null"; chars = "9600, 8, X, 1"; }                        # line 7: a duplicate device, parity
);
'''
    good = '''# comments stay comments
Listeners = ( { BIND = "TCP:127.0.0.1:5997"; Target = "/dev/null"; Mode = "raw"; } );
SERIALS = ( { Device = "/dev/null"; Chars = "115200,8,e,1"; Flow = "rts/cts"; lategd = 0; ts_enabled = 1; ts_base_reg0 = 0135; } );  ! a DCL comment
'''
    res = True
    case = '''listeners = ( { bind = "TCP:127.0.0.1:5996"; target = "/DEV/null"; } );
serials = ( { device = "/dev/null"; chars = "9600,8,N,1"; }, { device = "/DEV/NULL"; chars = "9600,8,N,1"; } );
'''
    octal = good.replace('0135', '08')					# Not an octal number: BADNUM
    soft = f'''listeners = ( {{ bind = "TCP:127.0.0.1:5995"; target = "/dev/null"; connlm = 0; idletmo = "x"; }} );
serials = ( {{ device = "/dev/null"; chars = "19201, 7, X, 2"; flow = "HW"; iotmo = 0; rs485 = 3; ts_enabled = 1; ts_unit = 999; }} );
'''
    mode = 'listeners = ( { bind = "TCP:127.0.0.1:5994"; target = "/dev/null"; mode = "BOGUS"; } );\nserials = ( { device = "/dev/null"; chars = 9600; } );\n'
    ctype = 'listeners = ( { bind = "TCP:127.0.0.1:5993"; target = "/dev/null"; mode = "RAW"; connlm = 0; } );\nserials = ( { device = "/dev/null"; chars = 9600; flow = "RTS/CTS"; rs485 = 2; } );\n'
    for name, text in (('bad', bad), ('good', good), ('case', case), ('octal', octal), ('soft', soft), ('mode', mode), ('ctype', ctype)):
        conf = os.path.join(TMP, f'settings_{name}.conf')
        open(conf, 'w').write(text)
        p = subprocess.run([GW, '/settings=' + conf, '/check', '/control=NONE'], capture_output=True, text=True, timeout=10)
        out = p.stdout + p.stderr
        if name == 'octal':
            res &= report('settings/octal', p.returncode != 0 and 'CFG-E-BADNUM' in out and 'CFGREJECT' in out, f'exit {p.returncode}, BADNUM {"CFG-E-BADNUM" in out}')
            continue
        if name == 'case':					# Two devices told apart by the case only: a target could not choose
            res &= report('settings/case', p.returncode != 0 and 'differ by the case only' in out and 'CFGREJECT' in out,
                          f'exit {p.returncode}, refused {"differ by the case only" in out}')
            continue
        if name == 'soft':					# Every bad value has a default: the gateway runs with it
            want = ['CFG-W-RANGE, out of range: listeners.[0].connlm = 0', 'listeners.[0].idletmo: an integer expected',
                    'speed 19201 is not a line rate', 'flow = "HW"', 'iotmo = 0', 'rs485 = 3', 'ts_unit = 999',
                    'CFGDEFAULTS, Settings', ': 7 value(s) not usable', '"19201,7,X,2" is not usable: speed, parity --- taken: 19200, 7, E, 2',
                    'Chars: <19200, 7, E, 2>, Flow: NONE, Answer tmo: 1000 msec', 'Unit: 135', 'Connection limit: 32, Idle tmo: 60 sec', 'CHECKOK']
            miss = [w for w in want if w not in out]
            res &= report('settings/soft', p.returncode == 0 and not miss and 'CFG-E-' not in out, f'exit {p.returncode}, missing {miss or "none"}')
            continue
        if name == 'ctype':					# <chars> of another type: all four defaults; a bad rs485 is 0 for the cross check too
            ok = (p.returncode == 0 and 'CFG-W-VTYPE' in out and '<chars> "" is not usable: speed, data bits, parity, stop bits --- taken: 19200, 8, E, 1' in out
                  and 'rs485 = 2' in out and 'CFG-E-' not in out and 'Connection limit: 1,' in out and 'CHECKOK' in out)
            res &= report('settings/ctype', ok, f'exit {p.returncode}, CFG-E {"CFG-E-" in out}')
            continue
        if name == 'mode':					# No default for <mode>: refused; a soft one beside it is not counted
            res &= report('settings/mode', p.returncode != 0 and 'CFG-E-BADKWD' in out and 'CFG-W-VTYPE' in out and ': 1 problem(s)' in out,
                          f'exit {p.returncode}, BADKWD {"CFG-E-BADKWD" in out}, 1 problem {": 1 problem(s)" in out}')
            continue
        if name == 'good':
            res &= report('settings/good', p.returncode == 0 and 'CHECKOK' in out and 'Base register: 93]' in out,	# 0135 is octal
                          f'exit {p.returncode}, CHECKOK {"CHECKOK" in out}, octal 0135 = 93 {"Base register: 93]" in out}')
            continue
        want = [('target', 'is not a <device> of <serials>', 'line 2'), ('udp', 'UDP is not implemented', 'line 3'),
                ('typo', 'CFG-E-UNKNOWN', 'conlm'), ('databits', 'data bits 9 is out of range', 'line 6'),
                ('iotmo', 'CFG-W-RANGE', 'iotmo'), ('dupdevice', 'CFG-E-DUPKEY', 'line 7'), ('parity', "parity 'X' is unknown", 'line 7'),
                ('soft-databits', 'CFG-W-CHECK', 'data bits 9'), ('count', ': 4 problem(s)', 'CFGREJECT')]
        lines = out.splitlines()
        miss = [w for w, a, b in want if not any(a in l and b in l for l in lines)]
        res &= report('settings/bad', p.returncode != 0 and not miss and 'CFGREJECT' in out and 'DEVADDED' not in out,
                      f'exit {p.returncode}, missing {miss or "none"}, CFGREJECT {"CFGREJECT" in out}')
    return res


def t_scan():
    """V.01-04ECO08: <bind> (an error, the file is refused) and <chars> (a warning, the defaults) by $SCAN_FAO; the real /CHECK, one file per case."""
    def check(name, bind, chars):
        conf = os.path.join(TMP, f'scan_{name}.conf')
        open(conf, 'w').write(f'listeners = ( {{ bind = "{bind}"; target = "/dev/null"; }} );\n'
                              f'serials = ( {{ device = "/dev/null"; chars = "{chars}"; }} );\n')
        p = subprocess.run([GW, '/settings=' + conf, '/check', '/control=NONE'], capture_output=True, text=True, timeout=10)
        return p.returncode, p.stdout + p.stderr

    res = True
    # What the old sscanf()/atoi() code took stays taken, with its meaning (lower case "tcp:", a leading zero of the stop bits).
    # Two ports with leading zeros were MISREAD or refused by the old code (%7[0-9] cut the digits) and are fixed on purpose.
    good_bind = [('TCP:127.0.0.1:5502', 'TCP:127.0.0.1:5502'), ('tcp:0.0.0.0:5502', 'TCP:0.0.0.0:5502'),
                 ('TCP:10.1.2.3:1', 'TCP:10.1.2.3:1'), ('TCP:255.255.255.255:65535', 'TCP:255.255.255.255:65535'),
                 ('TCP:0.0.0.0:00000502', 'TCP:0.0.0.0:502'),	# MISREAD by the old %7[0-9]: 00000502 was 50
                 ('TCP:0.0.0.0:000000000000000000000000502', 'TCP:0.0.0.0:502')]	# the old code refused it (port 0)
    for i, (bind, net) in enumerate(good_bind):
        rc, out = check(f'gbind{i}', bind, '9600,8,N,1')
        res &= report(f'scan/bind-good {bind}', rc == 0 and f'Net: <{net}>' in out and 'CHECKOK' in out and 'CFG-' not in out,
                      f'exit {rc}, Net: <{net}> {f"Net: <{net}>" in out}')
    bad_bind = [('TCP:0.0.0.0:502xyz', 'column 16 of the value: junk at the end'), ('TUP:0.0.0.0:502', 'column 2 of the value: unexpected character'),
                ('TCP:0.0.0.0:0', 'port 0 is out of range 1..65535'), ('TCP:0.0.0.0:65536', 'port 65536 is out of range 1..65535'),
                ('TCP:0.0.0.0:99999999999999999999', 'column 13 of the value: number too large'),
                ('TCP:0.0.0.0:+502', 'column 13 of the value: malformed field'),
                ('TCP:0.0.0.0:', 'column 13 of the value: too short'), ('TCP:0.0.0.0', 'column 12 of the value: too short'),
                ('TCP:10.0.0.010:502', 'column 12 of the value: malformed field'), ('TCP:10.0.0.256:502', 'column 12 of the value: malformed field'),
                ('TCP:10.0.0:502', 'column 11 of the value: malformed field'), ('TCPX:0.0.0.0:502', 'column 4 of the value: unexpected character'),
                ('UDP:0.0.0.0:502', 'UDP is not implemented'), ('udp:0.0.0.0:502', 'UDP is not implemented'),
                ('UDP:', 'UDP is not implemented')]
    for i, (bind, why) in enumerate(bad_bind):
        rc, out = check(f'bbind{i}', bind, '9600,8,N,1')
        ok = rc != 0 and any('CFG-E-CHECK' in l and 'listeners.[0].bind' in l and why in l for l in out.splitlines()) and 'CFGREJECT' in out
        res &= report(f'scan/bind-bad {bind}', ok, f'exit {rc}, "{why}" {why in out}')
    good_chars = [('9600,8,N,1', '9600, 8, N, 1'), ('115200, 8, e, 2', '115200, 8, E, 2'), ('19200,08,O,1', '19200, 8, O, 1'),
                  ('0019200,7,n,02', '19200, 7, N, 2')]
    for i, (chars, want) in enumerate(good_chars):
        rc, out = check(f'gchars{i}', 'TCP:127.0.0.1:5502', chars)
        res &= report(f'scan/chars-good {chars}', rc == 0 and f'Chars: <{want}>' in out and 'CFG-' not in out and 'CHARSDEF' not in out,
                      f'exit {rc}, Chars: <{want}> {f"Chars: <{want}>" in out}')
    bad_chars = [('4294976896,8,N,1', 'column 1 of the value: number too large'),	# the old %d took it as 9600
                 ('99999999999999999999,8,N,1', 'column 1 of the value: number too large'), ('4000001,8,N,1', 'speed 4000001 is out of range'),
                 ('9600,256,N,1', 'data bits 256 is out of range 5..8'), ('9600,9,N,1', 'data bits 9 is out of range'),
                 ('9600,8,N,256', 'stop bits 256 is out of range 1..2'), ('9600,8,N,3', 'stop bits 3 is out of range'),
                 ('9600,8,N,1junk', 'column 11 of the value: junk at the end'), ('9600,8,N,1,', 'column 11 of the value: junk at the end'),
                 ('+9600,8,N,1', 'column 1 of the value: malformed field'), ('-9600,8,N,1', 'column 1 of the value: malformed field'),
                 ('9600,8,NN,1', 'column 9 of the value: unexpected character'), ('9600,8,,1', 'column 9 of the value: unexpected character'),
                 ('9600,8,X,1', "parity 'X' is unknown"), ('9600,8,N', 'column 9 of the value: too short'),
                 ('9600;8;N;1', 'column 5 of the value: unexpected character'), ('19201,8,N,1', 'speed 19201 is not a line rate')]
    for i, (chars, why) in enumerate(bad_chars):
        rc, out = check(f'bchars{i}', 'TCP:127.0.0.1:5502', chars)
        ok = rc == 0 and any('CFG-W-CHECK' in l and 'serials.[device="/dev/null"].chars' in l and why in l for l in out.splitlines()) and 'CHARSDEF' in out and 'CHECKOK' in out
        res &= report(f'scan/chars-bad {chars}', ok, f'exit {rc}, "{why}" {why in out}')
    return res


def gw_threads(pid):
    """[(tid, wchan, syscall nr)] of the gateway's threads; the nr is -1 for a running thread."""
    out = []
    for tid in os.listdir(f'/proc/{pid}/task'):
        try:
            w = open(f'/proc/{pid}/task/{tid}/wchan').read()
            sc = open(f'/proc/{pid}/task/{tid}/syscall').read().split()
            out.append((tid, w, int(sc[0]) if sc and sc[0] != 'running' else -1))
        except (OSError, ValueError):
            pass
    return out


def gw_cpu(pid):
    st = open(f'/proc/{pid}/stat').read().rsplit(')', 1)[1].split()
    return (int(st[11]) + int(st[12])) / os.sysconf('SC_CLK_TCK')		# utime + stime, seconds


def t_adu():
    import platform
    sendto = {'x86_64': 44, 'aarch64': 206, 'armv7l': 290, 'riscv64': 206}.get(platform.machine(), -2)
    line = Line()
    Slave(line, regs={0: 0x1234}, mute=(9,))
    port = a.port + 9
    gw = Gateway(line.name, port, iotmo=300, extra='ts_enabled = 1; ts_unit = 7; ts_fncode = 3; ts_base_reg0 = 4096;',
                 lextra='connlm = 2; idletmo = 30;')
    mbap = lambda tid, body: struct.pack('>HHH', tid, 0, len(body)) + body
    res = True

    def ask(body, tid=1, sk=None):
        """Send one MBAP request; the answer body (unit + PDU), b'' if the gateway closed the connection, None on a timeout."""
        own = sk is None
        sk = sk or socket.create_connection(('127.0.0.1', port), timeout=3)
        try:
            sk.sendall(mbap(tid, body))
            hdr = b''
            while len(hdr) < 6:
                c = sk.recv(6 - len(hdr))
                if not c:
                    return b''
                hdr += c
            ln = struct.unpack('>H', hdr[4:6])[0]
            d = b''
            while len(d) < ln:
                c = sk.recv(ln - len(d))
                if not c:
                    return b''
                d += c
            return d
        except socket.timeout:
            return None
        except ConnectionError:
            return b''
        finally:
            if own:
                sk.close()

    try:
        # D2: the whole request to the time stamp unit is answered by the gateway itself (bc 8: 4 registers) ...
        sk = socket.create_connection(('127.0.0.1', port), timeout=3)
        d = ask(bytes([7, 3]) + struct.pack('>HH', 4096, 4), 1, sk)
        ok_ts = d is not None and len(d) == 11 and d[:3] == bytes([7, 3, 8])
        # ... the same unit + fncode with no <sa>/<qty> in the same session: the leftover of the request above
        # must not make it a time stamp request; it goes to the line, nobody answers - an exception (0x04)
        d2 = ask(bytes([7, 3]), 2, sk)
        sk.close()
        res &= report('adu/ts-short', ok_ts and d2 is not None and len(d2) == 3 and d2[1] == 0x83,
                      f'whole request {d.hex() if d else d} (07 03 08 ... expected), 2 octets {d2.hex() if d2 else d2} (an exception 07 83 .. expected)')

        # D4: a PDU of 253 octets goes to the line (unit 9 is mute - an exception, 0x04), 254..256 are refused
        n0 = gw.count('PDULONG')
        d = ask(bytes([9, 0x41]) + bytes(252))
        res &= report('adu/pdu-253', d is not None and len(d) == 3 and d[1] == 0xC1, f'answer {d.hex() if d else d} (an exception 09 c1 .. expected)')
        for n in (254, 255, 256):
            d = ask(bytes([9, 0x41]) + bytes(n - 1))
            res &= report(f'adu/pdu-{n}', d == b'' and gw.count('PDULONG') == n0 + 1,
                          f'answer {d.hex() if d else d} (closed expected), PDULONG {gw.count("PDULONG") - n0} (1 expected)')
            n0 = gw.count('PDULONG')

    except (OSError, ConnectionError, AssertionError) as x:
        res = report('adu', False, f'aborted: {x!r}')
    finally:
        gw.stop(); line.close()

    # D3: a client sends requests (FC3 125 registers: 255-octet answers) and never reads. A line of its own: the frames
    # of 253 octets above leave the fake slave out of step, the requests would wait for <iotmo> instead of filling the window
    line = Line()
    sl = Slave(line, regs={0: 0x1234})
    port += 1
    gw = Gateway(line.name, port, lextra='connlm = 2; idletmo = 30;')
    try:
        sk = socket.create_connection(('127.0.0.1', port), timeout=3)
        sk.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4096)
        sk.setblocking(False)
        req = b''.join(mbap(i & 0xFFFF, bytes([1, 3]) + struct.pack('>HH', 0, 125)) for i in range(64))
        sent, n, t0, tail = 0, -1, time.monotonic(), req
        while time.monotonic() - t0 < 60 and n != sl.answered:		# Until the gateway stops serving the client
            n = sl.answered
            end = time.monotonic() + 1.5
            while time.monotonic() < end:
                try:
                    k = sk.send(tail)				# A partial send: the rest first, never a request cut in two
                    sent += k
                    tail = tail[k:] or req
                except BlockingIOError:
                    time.sleep(0.05)
        stalled = n == sl.answered
        proc = os.path.isdir(f'/proc/{gw.p.pid}/task')		# The threads' states and the CPU time: Linux's /proc only
        th = gw_threads(gw.p.pid) if proc else [None] * 3		# not counted without /proc
        bad = gw.count('BADPROTO') + gw.count('NETPOLLEV') + gw.count('PDUSHORT')	# Not ended by itself (our close() later is a reset)
        in_send = [t for t in th if t and ('sk_stream_wait_memory' in t[1] or t[2] == sendto)]
        if proc:
            c0 = gw_cpu(gw.p.pid); time.sleep(3); dc = gw_cpu(gw.p.pid) - c0
        else:
            dc = 0.0
        other = ask(bytes([1, 3]) + struct.pack('>HH', 0, 1))
        sk.close()
        # macOS grows the socket buffers by itself (SO_RCVBUF 4096 is no limit there): the client may still be served
        # after 60 s - what counts is the other client of the line and no thread held in send()
        res &= report('adu/noread', (stalled or sys.platform == 'darwin') and len(th) >= 3 and not bad and not in_send and dc < 0.5 and other is not None and other[:5] == bytes([1, 3, 2, 0x12, 0x34]),
                      f'{"" if proc else "(no /proc: threads and CPU not checked) "}'
                      f'stalled {stalled}, {len(th)} threads seen (3+ expected: /proc readable), BADPROTO/NETPOLLEV/PDUSHORT {bad}, '
                      f'{sent} octets of requests taken, {sl.answered} served, threads in send(): {len(in_send)} (0 expected), CPU {dc:.2f} s in 3 s, '
                      f'another client {other.hex() if other else other}')
    except (OSError, ConnectionError, AssertionError) as x:
        res = report('adu', False, f'aborted: {x!r}')
    finally:
        gw.stop(); line.close()

    # An answer to a read with another byte count (unit 5: one register less, unit 6: one more), a short echo of a write
    # (unit 4); SIGUSR1/SIGTERM of the sigaction() handler
    line = Line()
    sl = Slave(line, regs={i: 0x1100 + i for i in range(8)}, bcd={5: -1, 6: +1}, echo_short=(4,))
    port += 1
    gw = Gateway(line.name, port, lextra='connlm = 2; idletmo = 30;')
    try:
        # A count of 3 or 5 registers to a read of 4: the data of another request - an exception at once, never a success
        for unit, kind in ((5, 'short'), (6, 'long')):
            t = time.monotonic()
            d = ask(bytes([unit, 3]) + struct.pack('>HH', 0, 4))
            dt = time.monotonic() - t
            res &= report(f'adu/bc-{kind}', d is not None and d == bytes([unit, 0x83, 4])
                          and dt < 0.85 and gw.count('FRAMETMO') == 0 and gw.count('CRC16ERR') == 0,
                          f'answer {d.hex() if d else d} ({unit:02x} 83 04 expected) in {dt:.2f} s (< 0.85: the flush of lategd 500, '
                          f'no wait for iotmo 1000), '
                          f'BCMISM {gw.count("BCMISM")}, FRAMETMO {gw.count("FRAMETMO")}, CRC16ERR {gw.count("CRC16ERR")}')
        res &= report('adu/bc-told', gw.count('BCMISM') == 2, f'BCMISM {gw.count("BCMISM")} (2 expected)')
        d = ask(bytes([1, 3]) + struct.pack('>HH', 0, 4))		# The line is clean after them
        res &= report('adu/bc-after', d is not None and d[:3] == bytes([1, 3, 8]), f'answer {d.hex() if d else d} (01 03 08 ... expected)')

        # qty 0: the normal answer would be 5 octets as the exception is - its code must not be taken for a byte count
        t = time.monotonic()
        d = ask(bytes([1, 3]) + struct.pack('>HH', 0, 0))
        dt = time.monotonic() - t
        res &= report('adu/bc-qty0', d == bytes([1, 0x83, 3]) and dt < 0.5 and gw.count('BCMISM') == 2 and gw.count('FRAMETMO') == 0,
                      f'answer {d.hex() if d else d} (01 83 03 expected) in {dt:.2f} s, BCMISM {gw.count("BCMISM") - 2} (0 expected), '
                      f'FRAMETMO {gw.count("FRAMETMO")}')

        d = ask(bytes([4, 6]) + struct.pack('>HH', 1, 0x55))
        res &= report('adu/echo-short', d == bytes([4, 0x86, 4]) and gw.count('ECHOSHORT') == 1
                      and gw.count('ECHOMISM') == 0, f'answer {d.hex() if d else d} (an exception 04 86 .. expected), '
                      f'ECHOSHORT {gw.count("ECHOSHORT")}, ECHOMISM {gw.count("ECHOMISM")}')

        for _ in range(2):
            gw.p.send_signal(__import__('signal').SIGUSR1)
            time.sleep(0.3)
        log = open(gw.log, errors='replace').read()
        res &= report('adu/sigusr1', 'Set /TRACE=ON' in log and 'Set /TRACE=OFF' in log and gw.p.poll() is None,
                      f'ON {"Set /TRACE=ON" in log}, OFF {"Set /TRACE=OFF" in log}, running {gw.p.poll() is None}')
        t = time.monotonic()
        gw.p.terminate()
        try:
            rc = gw.p.wait(5)
        except subprocess.TimeoutExpired:
            rc = None
        res &= report('adu/sigterm', rc is not None and gw.count('EXITST') == 1, f'exit {rc} in {time.monotonic() - t:.1f} s, EXITST {gw.count("EXITST")}')
    except (OSError, ConnectionError, AssertionError) as x:
        res = report('adu', False, f'aborted: {x!r}')
    finally:
        gw.stop(); line.close()
    return res


def t_devopen():
    res = True
    port = a.port + 20
    procs = []

    def start(name, serials):
        """Start the gateway with one listener per device on port, port+1, ...; wait for it to be up or gone."""
        conf, log = os.path.join(TMP, f'devopen_{name}.conf'), os.path.join(TMP, f'devopen_{name}.log')
        ls = ', '.join(f'{{ bind = "TCP:127.0.0.1:{port + i}"; connlm = 2; target = "{d}"; }}' for i, d in enumerate(serials))
        ss = ', '.join(f'{{ device = "{d}"; chars = "115200, 8, N, 1"; iotmo = 300; rs485 = 0; }}' for d in serials)
        open(conf, 'w').write(f'listeners = ( {ls} );\nserials = ( {ss} );\n')
        p = subprocess.Popen([GW, '/settings=' + conf, '/control=NONE'], stdout=open(log, 'w'), stderr=subprocess.STDOUT)
        procs.append(p)
        end = time.monotonic() + 10
        while time.monotonic() < end and p.poll() is None:
            t = open(log, errors='replace').read()
            if t.count('LSNRRDY') + t.count('TGTOPNERR') >= len(serials):
                break
            time.sleep(0.1)
        if p.poll() is None and 'LSNRRDY' not in open(log, errors='replace').read():
            try:
                p.wait(5)					# None started: it exits (NOLSNRUP)
            except subprocess.TimeoutExpired:
                pass
        return p, log

    def finish(p):
        if p.poll() is None:
            p.terminate()
            try:
                p.wait(5)
            except subprocess.TimeoutExpired:
                p.kill()
                p.wait()
        return p.returncode

    def can_connect(i):
        try:
            socket.create_connection(('127.0.0.1', port + i), timeout=2).close()
            return True
        except OSError:
            return False

    def read_one(i):
        try:
            c = Client(port + i)
            try:
                return c.read(0)
            finally:
                c.close()
        except (OSError, ConnectionError):
            return None

    notty = os.path.join(TMP, 'not-a-tty')
    open(notty, 'w').close()
    good, noacc, busy, back = Line(), Line(), Line(), Line()
    Slave(good, regs={0: 0x4242})
    Slave(busy, regs={0: 0x4343})
    Slave(back, regs={0: 0x4444})
    os.chmod(noacc.name, 0)
    cases = [('enotty', notty, 'errno: 25')]
    if os.geteuid():							# root opens a mode 000 node and a TIOCEXCL port anyway
        cases.append(('eacces', noacc.name, 'errno: 13'))
    try:
        for name, dev, err in cases:
            p, log = start(name, [dev])
            rc = p.poll()
            t = open(log, errors='replace').read()
            res &= report(f'devopen/{name}', rc is not None and rc != 0 and err in t and 'TGTOPNERR' in t and 'NOLSNRUP' in t
                          and 'DEVABSENT' not in t, f'exit {rc} (a failure expected), "{err}" {err in t}, TGTOPNERR {"TGTOPNERR" in t}, '
                          f'NOLSNRUP {"NOLSNRUP" in t}, DEVABSENT {"DEVABSENT" in t} (no)')
            finish(p)

        p, log = start('mixed', [good.name, cases[-1][1]])
        d, ok1 = read_one(0), can_connect(1)
        t = open(log, errors='replace').read()
        res &= report('devopen/mixed', p.poll() is None and d is not None and d[0] and d[1][3:5] == b'\x42\x42' and not ok1
                      and t.count('TGTOPNERR') == 1 and t.count('LSNRRDY') == 1,
                      f'running {p.poll() is None}, good port answer {d}, bad port connects {ok1} (no), '
                      f'TGTOPNERR {t.count("TGTOPNERR")} (1), LSNRRDY {t.count("LSNRRDY")} (1)')
        finish(p)

        p, log = start('absent', [os.path.join(TMP, 'no-such-tty')])
        ok0 = can_connect(0)
        t = open(log, errors='replace').read()
        res &= report('devopen/absent', p.poll() is None and ok0 and 'DEVABSENT' in t and 'TGTOPNERR' not in t,
                      f'running {p.poll() is None}, port connects {ok0}, DEVABSENT {"DEVABSENT" in t}, TGTOPNERR {"TGTOPNERR" in t} (no)')
        finish(p)

        if sys.platform == 'darwin':				# A pty of macOS opens in spite of TIOCEXCL: nothing to test
            print('SKIP  devopen/busy: a macOS pty does not keep TIOCEXCL')
        elif os.geteuid():						# Busy (another holder's TIOCEXCL, EBUSY): retried, taken once free
            import fcntl
            fcntl.ioctl(busy.s, termios.TIOCEXCL)
            p, log = start('busy', [busy.name])
            t0 = open(log, errors='replace').read()
            fcntl.ioctl(busy.s, termios.TIOCNXCL)
            end, d = time.monotonic() + 5, None
            while time.monotonic() < end and 'DEVREADY' not in open(log, errors='replace').read():
                time.sleep(0.1)
            d = read_one(0)
            res &= report('devopen/busy', p.poll() is None and 'errno: 16' in t0 and 'DEVABSENT' in t0 and 'TGTOPNERR' not in t0
                          and d is not None and d[0] and d[1][3:5] == b'\x43\x43',
                          f'at the start: errno 16 {"errno: 16" in t0}, DEVABSENT {"DEVABSENT" in t0}, TGTOPNERR {"TGTOPNERR" in t0} (no); '
                          f'after the release: answer {d}')
            finish(p)

        if os.geteuid():						# V.01-04ECO14: back without the access rights - told once, taken once fixed
            link = os.path.join(TMP, 'devopen-back')
            os.chmod(back.name, 0)
            p, log = start('reacces', [link])			# Absent at the start: DEVABSENT
            os.symlink(back.name, link)
            time.sleep(3.5)					# Some reopen attempts (one per second) on EACCES
            t1 = open(log, errors='replace').read()
            e13 = sum(1 for ln in t1.splitlines() if 'DEVOPNERR' in ln and 'errno: 13' in ln)
            os.chmod(back.name, 0o600)
            end = time.monotonic() + 5
            while time.monotonic() < end and 'DEVREADY' not in open(log, errors='replace').read():
                time.sleep(0.1)
            d = read_one(0)
            res &= report('devopen/reacces', p.poll() is None and 'DEVABSENT' in t1 and e13 == 1 and 'TGTOPNERR' not in t1
                          and d is not None and d[0] and d[1][3:5] == b'\x44\x44',
                          f'DEVABSENT {"DEVABSENT" in t1}, DEVOPNERR errno 13 told {e13} time(s) (1), TGTOPNERR {"TGTOPNERR" in t1} (no); '
                          f'after the chmod: answer {d}')
            finish(p)
    finally:
        for p in procs:
            finish(p)
        good.close(); noacc.close(); busy.close(); back.close()
    return res


tests = {'icrnl': t_icrnl, 'late': t_late, 'replug': t_replug, 'rawreplug': t_rawreplug, 'gone': t_gone, 'flow': t_flow, 'settings': t_settings, 'scan': t_scan, 'adu': t_adu, 'devopen': t_devopen}
rc = all([tests[t]() for t in (tests if a.test == 'all' else [a.test])])
print(f'logs in {TMP}')
sys.exit(0 if rc else 1)
