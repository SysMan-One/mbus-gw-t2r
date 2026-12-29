#!/usr/bin/env python3
"""Functional test of the MQTT channel (V.01-06): a local mosquitto broker, the gateway with a MODBUS RTU slave on a
pty, the commands of the control channel over MQTT (JSON), the same over mbus-ctl (TLV), the will of the client.

Usage: mqtt_func_test.py <build dir> <mosquitto root (usr/ with sbin/mosquitto, bin/mosquitto_pub|sub, lib/)>
Exit 0 - all checks are good.
"""
import json, os, pty, select, signal, socket, struct, subprocess, sys, tempfile, threading, time, tty

PORT_MQTT, PORT_TCP = 18830, 15503

def crc16(data):
    crc = 0xFFFF
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = (crc >> 1) ^ 0xA001 if crc & 1 else crc >> 1
    return struct.pack('<H', crc)

def slave(fd, stop):
    buf = b''
    while not stop.is_set():
        r, _, _ = select.select([fd], [], [], 0.005)
        if r:
            try:
                buf += os.read(fd, 512)
            except OSError:
                return
            continue
        if len(buf) >= 8 and crc16(buf[:-2]) == buf[-2:] and buf[1] == 3:
            n = struct.unpack('>H', buf[4:6])[0]
            body = bytes([buf[0], 3, 2 * n]) + b'\x00\x2a' * n
            os.write(fd, body + crc16(body))
        buf = b''

class Mqtt:
    def __init__(s, usr, env):
        s.usr, s.env, s.lines, s.lock = usr, env, [], threading.Lock()
        s.sub = subprocess.Popen([f'{usr}/bin/mosquitto_sub', '-p', str(PORT_MQTT), '-v', '-t', 't2r/#'],
                                 stdout=subprocess.PIPE, text=True, env=env)
        threading.Thread(target=s._read, daemon=True).start()
    def _read(s):
        for line in s.sub.stdout:
            with s.lock:
                s.lines.append(line.rstrip('\n'))
    def pub(s, topic, msg):
        subprocess.run([f'{s.usr}/bin/mosquitto_pub', '-p', str(PORT_MQTT), '-q', '1', '-t', topic, '-m', msg], env=s.env, check=True)
    def wait(s, topic, pred=lambda j: True, tmo=10):
        end = time.time() + tmo
        while time.time() < end:
            with s.lock:
                for i, l in enumerate(s.lines):
                    t, _, m = l.partition(' ')
                    if t == topic:
                        try:
                            j = json.loads(m)
                        except ValueError:
                            j = {'_bad_json': m}
                        if pred(j):
                            del s.lines[i]
                            return j
            time.sleep(0.05)
        return None
    def close(s):
        s.sub.terminate()

def main():
    build, usr = sys.argv[1], sys.argv[2]
    env = dict(os.environ, LD_LIBRARY_PATH=f'{usr}/lib/x86_64-linux-gnu')
    d = tempfile.mkdtemp(prefix='t2rmqtt-', dir=os.environ.get('TMPDIR'))
    fails = []
    def check(name, ok, info=''):
        print(('OK   ' if ok else 'FAIL ') + name + ('' if ok else f'  {info}'))
        if not ok:
            fails.append(name)

    open(f'{d}/mosq.conf', 'w').write(f'listener {PORT_MQTT} 127.0.0.1\nallow_anonymous true\n')
    broker = subprocess.Popen([f'{usr}/sbin/mosquitto', '-c', f'{d}/mosq.conf'], env=env,
                              stdout=open(f'{d}/mosq.log', 'w'), stderr=subprocess.STDOUT)
    time.sleep(0.5)

    mfd, sfd = pty.openpty(); tty.setraw(mfd); sname = os.ttyname(sfd)
    stop = threading.Event(); threading.Thread(target=slave, args=(mfd, stop), daemon=True).start()
    open(f'{d}/settings.conf', 'w').write(f'''workers = 2;
mqtt = {{ uri = "mqtt://127.0.0.1:{PORT_MQTT}"; id = "gw1"; prefix = "t2r"; status = 2; }};
listeners = ( {{ bind = "TCP:127.0.0.1:{PORT_TCP}"; connlm = 4; target = "{sname}"; }} );
serials = ( {{ device = "{sname}"; chars = "9600, 8, N, 1"; iotmo = 500; }} );
''')
    m = Mqtt(usr, env)
    time.sleep(0.3)
    gw = subprocess.Popen([f'{build}/mbusgw-t2r', f'/settings={d}/settings.conf', f'/control={d}/ctl.sock'],
                          stdout=open(f'{d}/gw.log', 'w'), stderr=subprocess.STDOUT, env=env)
    try:
        j = m.wait('t2r/gw1/status', lambda j: j.get('state') == 'online')
        check('status online (retained)', j is not None, j)

        m.pub('t2r/gw1/cmd', '{"cmd":"show gateway","req":"a1"}')
        j = m.wait('t2r/gw1/reply', lambda j: j.get('req') == 'a1')
        g = (j or {}).get('records', [{}])[0]
        check('SHOW GATEWAY', j and j['ok'] and g.get('rec') == 'gateway' and g.get('ident') == 'V.01-06', j)

        m.pub('t2r/all/cmd', '{"cmd":"SHOW_LINES","req":"a2"}')
        j = m.wait('t2r/gw1/reply', lambda j: j.get('req') == 'a2')
        l = (j or {}).get('records', [{}])[0]
        check('SHOW LINES via t2r/all/cmd', j and j['ok'] and l.get('device') == sname and l.get('baud') == 9600
              and l.get('parity') == 'N', j)

        c = socket.create_connection(('127.0.0.1', PORT_TCP))
        c.sendall(struct.pack('>HHHBBHH', 7, 0, 6, 1, 3, 0, 1))
        r = c.recv(64)
        check('MODBUS request through the pool', r[7:] == bytes([3, 2, 0, 0x2a]), r.hex())

        m.pub('t2r/gw1/cmd', '{"cmd":"show connections","req":"a3"}')
        j = m.wait('t2r/gw1/reply', lambda j: j.get('req') == 'a3')
        recs = [r for r in (j or {}).get('records', []) if r.get('rec') == 'connection']
        check('SHOW CONNECTIONS', j and j['ok'] and len(recs) == 1 and recs[0].get('addr') == '127.0.0.1'
              and recs[0].get('nreq') == 1, j)
        cid = recs[0].get('id') if recs else 0

        m.pub('t2r/gw1/cmd', json.dumps({'cmd': 'reset connections', 'req': 'a4', 'id': cid}))
        j = m.wait('t2r/gw1/reply', lambda j: j.get('req') == 'a4')
        check('RESET CONNECTIONS id', j and j['ok'] and j.get('count') == 1, j)
        c.settimeout(3)
        try:
            gone = c.recv(64) == b''
        except OSError:
            gone = False
        check('the client is dropped', gone)
        c.close()

        m.pub('t2r/gw1/cmd', '{"cmd":"send break","req":"a5","line":0,"brkmsec":100}')
        j = m.wait('t2r/gw1/reply', lambda j: j.get('req') == 'a5')
        r0 = (j or {}).get('records', [{}])
        check('SEND BREAK line 0', j and j['ok'] and r0 and r0[0].get('rec') == 'result' and r0[0].get('device') == sname
              and r0[0].get('brkmsec') == 100, j)

        m.pub('t2r/gw1/cmd', '{"cmd":"format disk","req":"a6"}')
        j = m.wait('t2r/gw1/reply', lambda j: j.get('req') == 'a6')
        check('unknown command -> reason', j and not j['ok'] and 'unknown command' in j.get('reason', ''), j)

        m.pub('t2r/gw1/cmd', '{"cmd":"reset connections","req":"a7","addr":"10.0.0.300"}')
        j = m.wait('t2r/gw1/reply', lambda j: j.get('req') == 'a7')
        check('bad address -> reason', j and not j['ok'] and 'bad address' in j.get('reason', ''), j)

        m.pub('t2r/gw1/cmd', '{"cmd":"reset connections","req":"a7b","port":70000,"addr":"127.0.0.1"}')
        j = m.wait('t2r/gw1/reply', lambda j: j.get('req') == 'a7b')
        check('port out of range -> reason', j and not j['ok'] and 'out of range' in j.get('reason', ''), j)

        m.pub('t2r/gw1/cmd', '[1,2,3]')
        j = m.wait('t2r/gw1/reply', lambda j: j.get('req') == '')
        check('not an object -> reason', j and not j['ok'], j)

        j = m.wait('t2r/gw1/state', lambda j: j.get('cmd') == 'SHOW GATEWAY', tmo=6)
        check('periodic state', j is not None and j['ok'], j)

        r = subprocess.run([f'{build}/mbus-ctl', 'show', 'gateway', f'/socket={d}/ctl.sock'], capture_output=True, text=True, timeout=10)
        check('mbus-ctl (TLV) still works', r.returncode == 0 and 'V.01-06' in r.stdout, r.stdout[-300:] + r.stderr[-300:])

        m.pub('t2r/gw1/cmd', '{"cmd":"show gateway","req":"b1","' + '\\\\' * 420 + '":1}')
        j = m.wait('t2r/gw1/reply', lambda j: j.get('req') == 'b1')
        check('long escaped reason -> valid JSON', j is not None and '_bad_json' not in j and not j['ok'], str(j)[:200])

        idle = socket.create_connection(('127.0.0.1', PORT_TCP))
        idle.sendall(struct.pack('>HHHBBHH', 9, 0, 6, 1, 3, 0, 1)); idle.recv(64)
        t0 = time.time()
        m.pub('t2r/gw1/cmd', '{"cmd":"restart gateway","req":"a8"}')
        j = m.wait('t2r/gw1/reply', lambda j: j.get('req') == 'a8', tmo=15)
        check('RESTART GATEWAY answered', j and j['ok'], j)
        j = m.wait('t2r/gw1/status', lambda j: j.get('state') == 'online', tmo=30)
        check('online again after the restart', j is not None)
        check('restart with an idle client is quick', time.time() - t0 < 10, f'{time.time() - t0:.1f} s')
        idle.settimeout(3)
        try:
            gone = idle.recv(64) == b''
        except OSError:
            gone = True
        check('the idle client is dropped by the restart', gone)
        idle.close()
        m.pub('t2r/gw1/cmd', '{"cmd":"show gateway","req":"a9"}')
        j = m.wait('t2r/gw1/reply', lambda j: j.get('req') == 'a9', tmo=10)
        check('commands after the restart', j and j['ok'], j)

        # The broker goes away for 6 s (status = 2: 3 periods): the gateway reconnects by itself, the state of the
        # outage is not queued - no burst of /state at the reconnect
        broker.terminate(); broker.wait(5); m.close(); time.sleep(6)
        broker = subprocess.Popen([f'{usr}/sbin/mosquitto', '-c', f'{d}/mosq.conf'], env=env,
                                  stdout=open(f'{d}/mosq2.log', 'w'), stderr=subprocess.STDOUT)
        time.sleep(0.5); m = Mqtt(usr, env)
        j = m.wait('t2r/gw1/status', lambda j: j.get('state') == 'online', tmo=40)
        check('reconnect after a broker outage', j is not None)
        time.sleep(1.5)
        with m.lock:
            burst = sum(1 for l in m.lines if l.startswith('t2r/gw1/state '))
        check('no queued state burst after the outage', burst <= 2, f'{burst} state messages in 1.5 s')
        m.pub('t2r/gw1/cmd', '{"cmd":"show lines","req":"c1"}')
        j = m.wait('t2r/gw1/reply', lambda j: j.get('req') == 'c1')
        check('commands after the reconnect', j and j['ok'], j)

        gw.send_signal(signal.SIGKILL); gw.wait(5)
        j = m.wait('t2r/gw1/status', lambda j: j.get('state') == 'offline', tmo=60)
        check('will: offline after a crash', j is not None)
    finally:
        if gw.poll() is None:
            gw.terminate(); gw.wait(5)
        m.close(); broker.terminate(); stop.set()
        print('logs:', d)
    print(f'{len(fails)} failed')
    return 1 if fails else 0

if __name__ == '__main__':
    sys.exit(main())
