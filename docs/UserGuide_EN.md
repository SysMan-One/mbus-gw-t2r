# mbusgw-t2r --- User Guide (English)

*A MODBUS TCP to RTU gateway. This guide is written for a beginner: every step is spelled out,
nothing is assumed. The Russian version of this guide is in `UserGuide_RU.md`.*

---

## 1. What this program does

You have a device (an electricity meter, a temperature controller, a PLC...) which talks
**MODBUS RTU** over a serial line (RS-485 or RS-232). And you have a program on your computer
or network (a SCADA, a script, `mbpoll`...) which talks **MODBUS TCP** over the network.

The gateway sits between them and translates:

```
 [Your TCP client] --- TCP/IP network ---> [mbusgw-t2r] --- serial line ---> [Your RTU device]
      (SCADA,                              (this program)   (RS-485/RS-232)   (meter, PLC, ...)
       mbpoll, ...)
```

- Several TCP clients may connect at the same time --- the gateway queues them so that only one
  request at a time goes to the serial line (an RTU line physically cannot do two at once).
  Every serial line has its own queue: a slow or dead line delays only its own clients.
- Several devices may sit on one RS-485 line --- they are told apart by the *slave address*
  inside the MODBUS request; the gateway does not need to know their addresses at all.
- You may also control the gateway from afar through an MQTT broker (optional, see 3.6 and 4.4).
- The gateway runs on the ESP32 board WT32-ETH01 too. It is a separate project,
  `mbusgw-t2r-esp32`; this guide is about the Linux version.

### What changed in V.01-06

- **How the requests are served.** Before V.01-06 every TCP client had its own thread. Now a
  small pool of network threads serves all the clients (the `workers` setting, see 3.5), and
  every serial line has one thread and one queue of its own. The requests of one line run
  one after another, in the order of arrival. A client which goes away while its request
  waits in the queue is dropped from the queue (see 3.5). The messages and the
  settings of the RAW and TELNET modes are the same as before.
- **The MQTT control channel** (new, optional): the same commands as `mbus-ctl`, but over an
  MQTT broker, for many gateways at once (see 3.6 and 4.4). `mbus-ctl` works as before.
- **New messages:** `POOLSTART`, `POOLERR`, `MQTTSTART`, `MQTTCONN`, `MQTTDISC`, `MQTTERR`,
  `MQTTCMD`, `MQTTOFF`, `MQTTURI` (see 7.1). `SESSFAIL` now happens for RAW and TELNET clients only.
- An old settings file works without any change.

## 2. Before you start --- the checklist

1. The gateway is installed (see `README.md`, section *Installation*). The package installs:
   - the program itself: `/usr/sbin/mbusgw-t2r`
   - the settings file: `/etc/mbusgw-t2r/modbus-t2r_settings.conf`
   A manual CMake installation uses `/usr/local/sbin/` and `/usr/local/etc/mbusgw-t2r/` instead.
2. You know **which serial port** your device is connected to. On Linux it is a file like
   `/dev/ttyS0`, `/dev/ttyUSB0` or `/dev/ttyXRUSB0`. If unsure, plug the USB adapter out and
   in and run `dmesg | tail` --- the port name will be printed.
3. You know the **line parameters** of your device: speed (baud rate), data bits, parity and
   stop bits. They are in the device's manual. The most common set is `9600, 8, N, 1`.
4. Your user can open the port. The simplest check: `ls -l /dev/ttyUSB0` --- if the group is
   `dialout`, add yourself to it: `sudo usermod -a -G dialout $USER` (re-login afterwards),
   or simply run the gateway with `sudo`.

## 3. The settings file, line by line

The settings file has two sections: `serials` (the serial lines) and `listeners` (the TCP
ports). Two more parts are optional: the `workers` setting (3.5) and the `mqtt` group (3.6).
Open it in any editor:

```
$ sudo nano /etc/mbusgw-t2r/modbus-t2r_settings.conf
```

A minimal working example:

```
serials = (
	{	device = "/dev/ttyUSB0";
		chars  = "9600, 8, N, 1";
		iotmo  = 1000;
	}
);

listeners = (
	{	bind   = "TCP:0.0.0.0:502";
		target = "/dev/ttyUSB0";
		connlm = 8;
	}
);
```

Read it as: *"open the port /dev/ttyUSB0 at 9600-8-N-1, wait for an answer up to 1000 ms;
listen for TCP clients on every network interface, port 502, and forward them to that port"*.

### 3.1. The `serials` section --- one record per serial port

| Key | Required? | What it means | Allowed values |
|-----|-----------|---------------|----------------|
| `device` | **yes** | The serial port file | e.g. `/dev/ttyUSB0` |
| `chars` | **yes** | The line parameters: `speed, data bits, parity, stop bits` | speed: a real line rate of the serial driver, 50..4000000 (see *Bad values and defaults* below); data bits 5..8; parity `N` (none), `E` (even), `O` (odd); stop bits 1..2 |
| `iotmo` | no | How long to wait for the device's answer, in **milliseconds**. Default: 1000. Take it **with a margin** over the slowest device on the line: an answer which comes later than `iotmo` is lost | 1..3600000 |
| `lategd` | no | After a failed request (no answer, a broken answer) the gateway listens to the line for this many **milliseconds** more and throws away what comes (`%T2R-W-LATEANS`): a late answer must not go to the next request: an answer to a read carries nothing of its request, so a device which answers later than `iotmo` + `lategd` can give one client the data of another. Take `lategd` with a margin over how late your devices can be. It costs time only after a failure: a request to a dead device takes `iotmo` + `lategd`. Default: `iotmo` / 2, but not less than 100; `0` --- only the 3.5 character pause, as before X.00-13ECO08 | 0..60000 |
| `rs485` | no | `1` --- ask the kernel to drive the RS-485 direction control (only for ports that support it) | `0` or `1` |
| `flow` | no | The flow control of the line. `"NONE"` --- no flow control. `"RTS/CTS"` --- the hardware handshake: the gateway sends only while the device holds CTS on; it needs the RTS and CTS wires in the cable; not together with `rs485 = 1`. `"XON/XOFF"` --- the device stops and starts the gateway with the XOFF (0x13) and XON (0x11) characters; **only for a RAW listener**: MODBUS RTU frames carry these octets, so a MODBUS listener on such a port is an error. Not case-sensitive; another value or a number (also `"DSR/DTR"`: Linux has no such flow control; for a device with the DTR/DSR handshake rewire the cable, see "A device with the DTR/DSR handshake" below) is an error. Default: `"NONE"` | `"NONE"`, `"RTS/CTS"`, `"XON/XOFF"` |
| `ts_enabled` | no | `1` --- enable the built-in Time Stamp pseudo device (see section 6) | `0` or `1` |
| `ts_unit` | no | The slave address the pseudo device answers on | 0..255, default 135 |
| `ts_fncode` | no | The function code it answers to | 1..127, default 3 |
| `ts_base_reg0` | no | The first register number of the time stamp | 0..65535, default 8135 |

The whole settings file is checked **before anything is applied**. The gateway finds the
problems at once and prints each of them with the setting path, the file, the line and the column,
for example:

```
%CFG-E-CHECK, listeners.[0]: <target> "/dev/ttyQ9" is not a <device> of <serials>, settings.conf line 2 column 3
%CFG-E-CHECK, listeners.[1].bind: UDP is not implemented, use TCP, settings.conf line 3 column 5
%CFG-E-UNKNOWN, unknown setting: listeners.[1].conlm, settings.conf line 3 column 56
%CFG-E-DUPKEY, duplicate key: serials.[device="/dev/null"], the same as line 6, settings.conf line 7 column 3
%T2R-E-CFGREJECT, Settings <settings.conf> are refused: 4 problem(s), see the CFG messages above --- nothing is applied
```

If there is at least one **error**, the **whole file is refused**: nothing is applied and the gateway
does not start (`/check` exits with a failure; `restart gateway` of `mbus-ctl` is refused and the
gateway goes on as it is). Fix every line shown and try again. A check which compares several settings (a `target` against `serials`, two RAW listeners on one line, XON/XOFF under MODBUS) is made when those settings themselves are right, so such a problem may show up only after the first ones are fixed.

**This has changed in V.01-03 and V.01-04.** Before V.01-03, a wrong record was skipped with a `%T2R-E-...` message and the gateway went on with the rest of the file. In V.01-03 any problem refused the whole file. Since V.01-04 only an **error** refuses the file: a bad value of a setting which has a default is only a warning (see *Bad values and defaults* below). A file which worked before may still be refused after an upgrade (for example because of a setting the gateway does not know): check it with `mbusgw-t2r /settings=<file> /check` before you restart the gateway.

#### Bad values and defaults

Many settings have a default. If the value of such a setting is bad (out of its range, a wrong word, a wrong type), the gateway does **not** refuse the file. It prints a **warning** and uses the default. The warning is a `%CFG-W-...` message with the file, the line and the column; it ends with `- the default is taken`. After them you see `%T2R-W-CFGDEFAULTS` with the number of such values. The gateway starts.

**Settings with a default** (a bad value is only a warning):

- `serials`: `chars` (part by part, see below), `flow` (default `NONE`), `iotmo` (default 1000 msec), `lategd` (default `iotmo` / 2, at least 100), `rs485` (default 0), `ts_enabled`, `ts_unit` (default 135), `ts_fncode` (default 3), `ts_base_reg0` (default 8135), `desc`;
- `listeners`: `connlm` (default 32; RAW: 1), `idletmo` (default 60 s; RAW: the maximum), `iotmo`, `takeover` (default 1).

**Errors** (there is no sensible default, so the whole file is still refused): a bad `device` of a serial; a bad `bind`, `target` or `mode` of a listener; a setting which the gateway does not know (a typo); a missing required setting (`listeners`, `serials`, `chars`, `bind`, `target`, `device`); a duplicate `device`; the cross checks (RTS/CTS with `rs485 = 1`; an XON/XOFF line under a MODBUS listener; the rules of a RAW listener; two devices which differ only by capital and small letters); a syntax error.

**`chars` part by part.** `chars` must be in the file (a missing `chars` is an error), but its four parts are checked one by one: speed, data bits, parity, stop bits. What is good stays. Each bad part gets its default: speed 19200, data bits 8, parity `E`, stop bits 1 (the default of the MODBUS over Serial Line specification). `%T2R-W-CHARSDEF` tells which parts were bad and what was taken.

The speed must be a real line rate of the serial driver: 50, 75, 110, ... 1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200, 230400 ... 4000000. Before V.01-04 any number from 50 to 4000000 was taken, and a non-standard one was silently replaced by 9600 when the port was opened (`BADSPEED`). Now, for example, 19201 is a warning and 19200 is taken.

The check of a file with bad values prints, for example:

```
%CFG-W-CHECK, serials.[device="/dev/null"].chars: speed 19201 is not a line rate of the serial driver (1200, 9600, 19200, 115200 ...) - the default is taken, /tmp/soft.conf line 2 column 37
%CFG-W-BADKWD, not an allowed value: serials.[device="/dev/null"].flow = "HW", allowed: NONE, XON/XOFF, RTS/CTS - the default is taken, /tmp/soft.conf line 2 column 63
%CFG-W-RANGE, out of range: serials.[device="/dev/null"].iotmo = 0, allowed 1..3600000 - the default is taken, /tmp/soft.conf line 2 column 76
%T2R-W-CFGDEFAULTS, Settings </tmp/soft.conf>: 3 value(s) not usable, see the CFG-W messages above --- the defaults are taken
%T2R-W-CHARSDEF, [serial #00:</dev/null>] <chars> "19201,8,X,1" is not usable: speed, parity --- taken: 19200, 8, E, 1
%T2R-I-DEVADDED, Added device #00 [</dev/null>, Chars: <19200, 8, E, 1>, Flow: NONE, Answer tmo: 1000 msec, Inter RTU PDU: 2002 usec] --- added
%T2R-S-CHECKOK, Settings </tmp/soft.conf> --- are good: 1 serial(s), 1 listener(s)
```

**Be careful.** A default may be wrong for your line: with the default speed the gateway may not talk to your devices at all. So look for `CFG-W` and `CFGDEFAULTS` in the log, and run `mbusgw-t2r /settings=<file> /check` after every edit of the file. `/check` exits with 0 when there are only warnings.

**Numbers.** Since V.01-03ECO01 a number with a leading zero is **octal**, as libconfig 1.6 and newer read it: `ts_base_reg0 = 0135;` is 93, not 135, and `08` or `09` is an error (`%CFG-E-BADNUM`). Write numbers without leading zeros (`135`). After an upgrade a file which worked before keeps working but may **change its meaning without a word**: before V.01-03ECO01 `0135` was 135. Look for `= 0` followed by a digit in your files. Hexadecimal is `0x87` or `%X87`; `%D`, `%B` and `%O` give decimal, binary and octal. Besides `#`, `//` and `/* */`, an exclamation mark `!` starts a comment to the end of the line, as in DCL.

In the setting path, `listeners.[0]` is the first record of the section (the records count from
zero, in the order they appear in the file); `serials.[device="/dev/null"]` is the record with this
device. What the check also catches:

- a setting which the gateway does not know is an error --- a typo never passes. The names of the
  settings are not case-sensitive;
- two `serials` records with the same `device` are an error (`DUPKEY`), and so are two whose `device` differs by capital and small letters only (`CHECK`): a `target` could not tell them apart;
- at most 128 `serials` records and 128 `listeners` records;
- the `target` of a listener must be a `device` of `serials`. The sample file
  `modbus-t2r_settings.conf` has its two listeners of `/dev/ttyS1` and `/dev/ttyS0` commented out for
  this reason: add the `serials` records for them first, then remove the comment marks.

The allowed values are in the tables of this chapter. The messages are explained in section 7.2.

**USB adapters: unplugging is fine.** Since X.00-13ECO09 the gateway lives through a replug of a
USB-to-serial adapter (or a hub reset):

- the gateway notices that the adapter has gone (`%T2R-E-DEVLOST`) --- also when nobody is
  polling --- and closes the port at once;
- it tries to open the port again by its name every second; while the adapter is away, the
  clients get the exception **10** (`GATEWAY_PATH_UNAVAILABLE`), not 4;
- when the adapter is back, `%T2R-S-DEVREADY` is printed and the work goes on; no restart is needed;
- if the adapter is not there when the gateway starts, its TCP port is opened anyway
  (`%T2R-W-DEVABSENT`), and the port starts to work when the adapter appears.

**Use a permanent name.** The kernel gives the numbers `ttyUSB0`, `ttyUSB1`, ... in the order the
adapters appear, so after a replug the same adapter may get another number. Put a permanent
name into `device` (and into `target` of the listener) instead:

- the name by the USB socket: `ls -l /dev/serial/by-path/` --- for example
  `/dev/serial/by-path/platform-xhci-hcd.0-usb-0:1.1:1.0-port0` (for a 4-port FT4232H the
  ports differ by the `:1.0`, `:1.1`, `:1.2`, `:1.3` part);
- or your own name made by a udev rule, for example `/dev/rs485-1`:
  `SUBSYSTEM=="tty", ENV{ID_PATH}=="platform-xhci-hcd.0-usb-0:1.1:1.0", SYMLINK+="rs485-1"`
  in `/etc/udev/rules.d/99-rs485.rules` (see `udevadm info /dev/ttyUSB0` for the values).

**A device with the DTR/DSR handshake.** Some devices do not use RTS/CTS: they turn their DTR on
when they can take data, and send only while their DSR is on. Linux cannot do this kind of flow
control (its serial drivers know only RTS/CTS and XON/XOFF), so the gateway cannot do it either.
Rewire the cable instead, and set `flow = "RTS/CTS"`: then the adapter and its driver do the work.
This is mostly for a RAW listener (3.3). A MODBUS device is usually on RS-485, which has no such wires:
there `flow = "NONE"`.

```
  The gateway (USB adapter, DE-9)          The device (DE-9, like a PC)
    TxD  3  -------------------------->  2  RxD
    RxD  2  <--------------------------  3  TxD
    RTS  7  -------------------------->  6  DSR   the gateway can take data
    CTS  8  <--------------------------  4  DTR   the device can take data
    GND  5  ---------------------------  5  GND
```

| The gateway side | The device side | What it means |
|---|---|---|
| CTS (pin 8, an input) | DTR (pin 4, an output) | The device can take data: the gateway sends only while it is on |
| RTS (pin 7, an output) | DSR (pin 6, an input) | The gateway can take data: the adapter turns it off when its buffer is full, and the device waits |
| TxD, RxD, GND | RxD, TxD, GND | The data and the ground, as in any cable |

- The pin numbers are for a DE-9 plug like the one of a PC, on both ends: so the cable has two DE-9
  sockets (female). If the device has another socket, go by the names of the signals in its manual.
- DTR, DSR and DCD of the gateway side are not connected: the gateway does not use them.
  If the device also wants its DCD or CTS on, see its manual.
- A common null-modem cable joins DTR to DSR (and DCD), and RTS to CTS. With such a cable and
  `flow = "RTS/CTS"` the device cannot stop the gateway when it is busy (data is lost), or, if the
  device keeps its RTS off, the gateway never sends (`TXDRAINTMO`). Make the cable above, or put an
  adapter which swaps the wires.
- The adapter must have the RTS and CTS wires (a three-wire TxD, RxD, GND adapter cannot do it); if its
  driver does not take RTS/CTS, the gateway prints `FLOWNOTSET`. Not together with `rs485 = 1`.
- In the messages and in chapter 7, CTS is the DTR of the device: "CTS is off" means that the device
  holds its DTR off.

### 3.2. The `listeners` section --- one record per TCP port

| Key | Required? | What it means | Allowed values |
|-----|-----------|---------------|----------------|
| `bind` | **yes** | Where to listen: `TCP:<IP address>:<port>` | port 1..65535; `0.0.0.0` = all interfaces; UDP is not supported |
| `target` | **yes** | Which serial port to forward to --- must match a `device` from `serials` (capital and small letters are not told apart); if there is none, the whole file is refused | |
| `connlm` | no | How many TCP clients may be connected to this port **at the same time**; one more is disconnected at once (`CONNLIMIT`). Default: 32 | 1..512 |
| `idletmo` | no | A client which sends nothing for this many **seconds** is disconnected (`IDLETMO`). Default: 60 | 1..86400 |
| `mode` | no | What the listener does: `"MODBUS"` is the MODBUS TCP to RTU gateway, `"RAW"` is a transparent stream of octets (see 3.3), `"TELNET"` is the same for the `telnet` program, with BREAK (see 3.4). Capital or small letters --- it does not matter. Any other word is an error. Default: `"MODBUS"` | `"MODBUS"`, `"RAW"`, `"TELNET"` |
| `takeover` | no | **Only for `RAW` and `TELNET`.** `1`: a new client kicks the current client out (`RAWKICK`). `0`: a new client is rejected while another one is connected (`RAWBUSY`). In the `MODBUS` mode this key is an error. Default: 1 | 0..1 |
| `iotmo` | no | Reserved, not used yet | |

In the `RAW` and `TELNET` modes two defaults are different: `connlm` may only be 1, and `idletmo` is 86400 (not 60).

Notes for the very beginning:

- Port **502** is the standard MODBUS TCP port, but on Linux ports below 1024 need root.
  If you do not want to run as root, use e.g. `5502` and point your client there.
- Several `MODBUS` listeners may share one `target` --- the gateway will serialize their requests.
  A `RAW` or `TELNET` listener needs its serial port for itself (see 3.3).

### 3.3. The RAW (transparent) mode

In the `MODBUS` mode the gateway understands MODBUS. In the `RAW` mode it does **not**. It just
carries octets from the TCP client to the serial line and from the serial line to the client. It
changes nothing. This is a "virtual COM port over the network".

Typical use: a Windows PC has a program for some old device. The program wants a COM port. You
install a COM-over-TCP program on the PC (it makes a virtual COM port and connects it to the
gateway by TCP). The program thinks it works with a real COM port. The device can speak **any**
serial protocol, not only MODBUS.

```
 [Program on the PC] --- virtual COM --- TCP ---> [mbusgw-t2r, mode RAW] --- serial line ---> [Device]
```

A settings example:

```
listeners = (
	{ bind = "TCP:0.0.0.0:4001"; mode = "RAW"; target = "/dev/ttyUSB1"; }
);
serials = (
	{ device = "/dev/ttyUSB1"; chars = "19200, 8, E, 1"; flow = "NONE"; iotmo = 1000; }
);
```

The rules of the RAW mode:

- **One client at a time.** `connlm` may only be 1.
- **A new client takes over** (`takeover = 1`, the default). The old connection is closed, the new
  one gets the line. The log says `RAWKICK`. With `takeover = 0` the old client stays and the
  new one is refused (`RAWBUSY`).
- **The serial port is only for this listener.** No other listener, MODBUS or RAW, may use the
  same `target` (an error; the order of the records does not matter). MODBUS listeners may still share a port among themselves.
- **The speed and the parity are taken from the gateway.** They come from the `serials` record.
  If the program on the PC sets another speed on its virtual COM port, this is **not** passed to the line.
  Set the right `chars` in the `serials` record.
- **A long silence is normal.** The default `idletmo` is 86400 seconds (one day). The gateway
  closes a client only after that. But a client which is dead (the PC crashed, the cable was
  cut) is found by the TCP keepalive and dropped in about 1 minute (30 seconds of silence, then 3 probes, 10 seconds apart).
- **No Time Stamp.** The `ts_*` pseudo device (chapter 6) does not work in the RAW mode.
- On a start of a session the old octets in the serial port buffers are thrown away.
- **No serial port --- no session.** If the USB adapter is absent or has been unplugged
  (`DEVABSENT`, `DEVLOST`, section 3.1), a new client is disconnected at once, without any data,
  and a running session is closed. When the adapter is back, the client simply connects again.

**A Linux program as the client.** The pseudo-serial driver `serial2net` (NaPi Lab, X.00-08ECO1 and
newer) creates `/dev/ser2net00`, `/dev/ser2net01` and so on and carries everything written there to a TCP peer as it is.
Point the peer to a RAW listener (`p_ser2net_peer="127.0.0.1:4001"`), and any program which wants a
serial device (`mbpoll -m rtu`, `minicom`, `pyserial`) works with the remote line as with a local
port. The speed is still taken from the `serials` record of the gateway. Tested: 1 MiB each way in
blocks with CRC32 (no loss), four ports at once with `mbpoll`, 115200.

**BREAK.** A BREAK is not an octet, it is a state of the line, so a RAW stream of octets cannot
carry it. If your device needs a BREAK, there are two ways: a listener in the `TELNET` mode (3.4),
or the command `mbus-ctl send break` (4.3). The second one works for a RAW listener and for a
MODBUS port too.

### 3.4. The TELNET mode: consoles of Cisco, VAX and other equipment

The `TELNET` mode is the RAW mode for the `telnet` program. All the RAW rules (3.3) hold here too:
one client, the takeover, the port is for this listener only, the speed comes from `serials`, a day
of silence. The differences:

- The gateway talks to the client in the Telnet protocol. It offers the "one character at a time"
  mode and binary data by itself. The device does the echo, not `telnet`.
- **BREAK.** In `telnet` press `Ctrl+]`, then type `send brk`. The gateway first sends to the line
  everything you typed before it, then holds a BREAK for 300 ms. The log shows `BRKSENT`.
- The octet `0xFF` goes through both ways without a loss.
- A plain "COM over TCP" program does not need this mode. It does not speak Telnet: use `RAW` for it.

This way a machine with several USB adapters becomes a console server. The console port of a Cisco
router or switch, the console of a VAX or an Alpha (OPA0:), the console of any server or modem goes
to a listener of its own. The administrator opens it from anywhere in the network:

```
listeners = (
	{ bind = "TCP:0.0.0.0:4001"; mode = "TELNET"; target = "/dev/ttyUSB1"; },
	{ bind = "TCP:0.0.0.0:4002"; mode = "TELNET"; target = "/dev/ttyUSB2"; }
);
serials = (
	{ device = "/dev/ttyUSB1"; chars = "9600, 8, N, 1"; flow = "NONE"; },
	{ device = "/dev/ttyUSB2"; chars = "9600, 8, N, 1"; flow = "NONE"; }
);
```

```
$ telnet gateway 4001
```

One gateway serves up to 128 serial ports, and there can be any number of gateways in the network.
The number of consoles is limited only by the number of adapters. A console usually wants
`chars = "9600, 8, N, 1"` and `flow = "NONE"`.

What to know about the BREAK:

- **The adapter must be able to send a BREAK.** FTDI, CP210x and PL2303 can. If the driver cannot
  (a pseudo terminal cannot, a cheap adapter may not), the kernel does nothing and tells no error.
  The log still shows `BRKSENT`. Check your adapter on the bench before you go to the site.
- **The line must be free.** If the device holds CTS off or has sent an XOFF, the data does not
  leave. Then the gateway waits 2 seconds and does not send the BREAK (`BRKNODRAIN`).
- **VAX.** A BREAK halts a VAX only if the console allows it (the Halt/Break enable switch).
  Otherwise the BREAK does nothing.
- **Cisco.** The password recovery needs a BREAK in the first seconds of the boot. Connect in
  advance and send `send brk` as soon as the boot messages appear.

The consoles of Cisco and VAX have not been tried with the gateway. The Telnet protocol and the
order of the data around a BREAK have been tested on a pseudo terminal.

A note for all the modes: the serial input is "binary-clean" since X.00-14. The port does not change
CR into LF and does not cut the 8th bit any more. Before, an octet `0x0D` could arrive as
`0x0A` on a port with the default settings.

### 3.5. The `workers` setting --- the network threads

`workers` is a single number at the top level of the file, next to `serials` and `listeners`:

```
workers = 2;
```

| Key | Required? | What it means | Allowed values |
|-----|-----------|---------------|----------------|
| `workers` | no | How many network threads serve the MODBUS clients. Default: 2. A value out of the range is a warning (`%CFG-W-RANGE`): the default is taken | 1..64 |

How the gateway serves the MODBUS requests (listeners in the `MODBUS` mode):

1. One **dispatcher** thread watches all the TCP ports and all the connected clients.
2. When a client sends something, one of the `workers` network threads reads it. It does
   only the network work and never waits for a serial line.
3. A whole request goes to the **queue of its serial line**. Every line used by a `MODBUS`
   listener has one thread and one queue of its own. The thread takes the requests one by
   one, in the order of arrival (first in, first out), sends each to the line, waits for the
   answer and gives it back to the client.
4. A **slow or dead line** delays only its own clients. The clients of the other lines are
   served as usual.
5. A client may go away while its request waits in the queue. Then its request is dropped, the line is not used for it, and its place
   under `connlm` is free again. The dispatcher sweeps the queues every 0.5 second, so this happens before the turn comes:
   an RST or a hangup is seen within half a second; a FIN once the request has waited 0.5 second in the queue
   (so within about a second).

Notes:

- The default `2` is enough for most cases. Raise it if you have many clients on many lines
  and see that the answers come late while the serial lines are free.
- The threads of the gateway: `workers`, one per serial line of the `MODBUS` listeners, the dispatcher
  and some more. The `RAW` and `TELNET` clients keep one thread each, as before.
- At the start the gateway prints `POOLSTART` (how many workers and lines). If a worker
  thread cannot be started you see `POOLERR`; the gateway goes on with the workers it has.

### 3.6. The `mqtt` group --- control through an MQTT broker (optional)

If you have many gateways, you do not want to log in to every one of them. The gateway can
connect to an **MQTT broker** (for example `mosquitto`) and take the same commands as
`mbus-ctl` from there, as small JSON messages (see 4.4). Without the `mqtt` group the
channel is off, and nothing changes.

```
mqtt = {
	uri       = "mqtt://192.168.1.5:1883";
	id        = "gw-boiler-room";
	prefix    = "t2r";
	user      = "gateway";
	password  = "secret";
	keepalive = 30;
	status    = 60;
};
```

| Key | Required? | What it means | Allowed values |
|-----|-----------|---------------|----------------|
| `uri` | **yes** | The broker: `mqtt://<host>[:<port>]`. The port is 1883 if you do not write it. The Linux version has no TLS: `mqtts://` and any other scheme give `MQTTURI` | |
| `id` | no | The name of this gateway in the topics and the MQTT client name. Default: the host name of the computer. It must be different for every gateway | 1..64 characters |
| `prefix` | no | The first part of all the topics. Default: `t2r` | 1..64 characters |
| `user`, `password` | no | The login for the broker, if it asks | |
| `keepalive` | no | The MQTT keepalive, in seconds. Default: 30 | 5..3600 |
| `status` | no | How often (in seconds) the gateway publishes its state (`SHOW GATEWAY`) to the `state` topic. `0` --- never. Default: 60 | 0..86400 |

Rules:

- `prefix` and `id` may not contain `/`, `+` or `#` (they are single parts of a topic). If
  they do, you see `MQTTERR` and the gateway works without MQTT.
- The broker does not have to be up at the start: the gateway connects when the broker
  appears and connects again by itself when the connection is lost. While the broker is
  unreachable the gateway does not queue the state publications: they are skipped until it is
  connected again.
- The password stays in the settings file in clear text. Give the file the rights `0600`.
  The connection to the broker is **not encrypted** (no TLS): use it only in a network you
  trust. Everybody who can publish to the `cmd` topic can reset the clients and restart the
  gateway, so set a password and the access rules (ACL) on the broker.
- A broker is needed somewhere in the network, for example `sudo apt install mosquitto`.
- Your gateway must be built with MQTT (see 3.7). Otherwise you see `MQTTOFF` and the group is ignored.

### 3.7. Building the gateway with MQTT

**The ready-made packages of 1.6.0 (`.deb`, `.rpm`, OpenWrt) are built with MQTT** and need the library **libmosquitto** at run time. The `.deb` needs `libmosquitto1`: `apt` installs it by itself on Debian and Ubuntu (the `.deb` for `mips`, big-endian, is for an embedded rootfs without Debian packages: provide `libmosquitto.so.1` there by hand). The `.rpm` needs `libmosquitto.so.1`: on Fedora it is the package `mosquitto`; on Rocky and Alma 9 run `dnf install epel-release` first and take `mosquitto` from EPEL; on RHEL 9 enable CodeReady Builder and install `epel-release` from the EPEL site (see the EPEL documentation); on openSUSE the library package is `libmosquitto1`. The OpenWrt package needs `libmosquitto`, a name which `libmosquitto-nossl` and `libmosquitto-ssl` provide, and `apk` does not choose between them: install one of them first (see 4.2).

The rest of this section is for those who build the gateway from the sources (the README, *Installation*). To build it with MQTT you need `libmosquitto-dev`; the binary then needs `libmosquitto1` at run time (a build without MQTT needs nothing beyond libc). The MQTT
channel uses the library **libmosquitto**:

```
$ sudo apt install libmosquitto-dev      # to build (Debian, Ubuntu)
$ sudo apt install libmosquitto1         # to run
```

The CMake option `T2R_MQTT` says what to do:

| `-DT2R_MQTT=` | Meaning |
|---------------|---------|
| `AUTO` (default) | MQTT is built in if the library is found, otherwise it is left out |
| `ON` | MQTT is required: CMake stops with an error if the library is not found |
| `OFF` | MQTT is not built in |

A gateway built without MQTT still **checks** the `mqtt` group (an `mqtt` group without `uri` refuses the
whole file), then prints `MQTTOFF` and goes on without it.

## 4. Running the gateway

By hand, in a terminal (the messages go straight to the screen):

```
$ /usr/sbin/mbusgw-t2r /settings=/etc/mbusgw-t2r/modbus-t2r_settings.conf
```

Useful options:

| Option | Meaning |
|--------|---------|
| `/settings=<file>` | The settings file (see above) |
| `/trace` | Verbose tracing: every request and answer is dumped in hex. Priceless for the first run |
| `/logfile=<file>` | Write the log to a file instead of the screen |
| `/logsize=<octets>` | Rotate the log file when it grows above this size |
| `/control=<file>` | The socket file for `mbus-ctl` (section 4.3), `NONE` --- none |
| `/check` | Only check the settings file and exit (section 4.3) |

A healthy start looks like this (shortened):

```
%T2R-I-REVISNF, Rev: T2R X.00-06/aarch64(built at ...) (REV: 00.06.00)
%T2R-I-DEVADDED, Added device #00 [</dev/ttyUSB0>, Chars: <9600, 8, N, 1>, ...] --- added
%T2R-I-LSNADDED, Added listener #00 [Target: </dev/ttyUSB0>, Net: <TCP:0.0.0.0:502>, ...] --- added
%T2R-S-DEVREADY, Device </dev/ttyUSB0> [9600 baud, answer tmo: 1000 msec, t3.5: 4010 usec] --- is ready
%T2R-S-LSNRRDY, [#3] Listener 0.0.0.0:502 [Target: </dev/ttyUSB0>] --- is ready
```

Two lines matter most: **DEVREADY** (the port is open) and **LSNRRDY** (the TCP port is
listening). If you see both --- the gateway is up.

To stop it: press `Ctrl+C` once and wait a second. To toggle the tracing of a *running*
gateway without a restart: `kill -USR1 <pid>`.

### 4.1. The first test with mbpoll

`mbpoll` is a small free MODBUS client (`sudo apt install mbpoll`). Read 3 holding registers
from the device with slave address 1:

```
$ mbpoll -a 1 -r 1 -c 3 -1 127.0.0.1 -p 502
```

If numbers come back --- everything works, end to end.

### 4.2. On OpenWrt

On an OpenWrt router install the package for your board from the Releases page (the
architecture is the `DISTRIB_ARCH` line of `/etc/openwrt_release`): `.ipk` for OpenWrt 24.10,
`.apk` for OpenWrt 25.12. The package needs the library `libmosquitto`: first install `libmosquitto-nossl` (or `libmosquitto-ssl`) from the feeds, so the router needs a network for it. Then the package:

```
# opkg update && opkg install libmosquitto-nossl
# apk update && apk add libmosquitto-nossl
# opkg install ./mbusgw-t2r_1.6.0-*_mipsel_24kc.ipk
# apk add --allow-untrusted ./mbusgw-t2r_1.6.0-*_mipsel_24kc.apk
```

The files are at other places than on Debian: the program is `/usr/sbin/mbusgw-t2r`, the
settings file is `/etc/mbusgw-t2r/modbus-t2r_settings.conf`. The service is switched off after the
install. Tune the settings file, then switch the service on and start it:

```
# uci set mbusgw-t2r.main.enabled=1 && uci commit mbusgw-t2r
# /etc/init.d/mbusgw-t2r start
# logread -e mbusgw-t2r
```

The last command shows the messages of the gateway (they go to the system log). The USB
serial adapter needs its kernel module: `kmod-usb-serial-ftdi`, `kmod-usb-serial-ch341` or
`kmod-usb-serial-cp210x`, by the chip of the adapter.

### 4.3. Watching and controlling a running gateway: mbus-ctl

`mbus-ctl` is a small program next to the gateway (`/usr/sbin/mbus-ctl` in the packages,
`/usr/local/sbin/mbus-ctl` after a manual install). It asks the running gateway what it is doing, and it can disconnect a
client or restart the gateway. It talks to the gateway through a socket **file** on the same
computer, `/var/run/mbusgw-t2r.sock`. Nothing is opened to the network. Only root and the group of
the gateway may use the file (rights `0660`), so type `sudo` in front of it.

| Command | What you get |
|---------|--------------|
| `mbus-ctl show connections` | Who is connected to which TCP port, since when, how many requests, answers, errors and octets |
| `mbus-ctl show connections /continuous` | The same, redrawn every 2 seconds until `Ctrl+C` (`/continuous=5` --- every 5 seconds) |
| `mbus-ctl show lines` | The serial ports: the device, the speed, the timeouts, `OPEN` or `ABSENT`, how many clients use it |
| `mbus-ctl show gateway` | The version, the PID, how long it is up, the settings file, the TCP ports |
| `mbus-ctl reset connection 7` | Disconnect the client with `Id` 7 (from `show connections`) |
| `mbus-ctl reset connection 10.0.0.7` | Disconnect all the clients from this address (`10.0.0.7:44770` --- just one) |
| `mbus-ctl reset connection /all` | Disconnect all the clients |
| `mbus-ctl restart gateway` | Check the settings file and restart the gateway with it |
| `mbus-ctl send break ttyUSB1` | Send a BREAK to the line `/dev/ttyUSB1` (300 ms; `/duration=1000` --- 1 second, 100 to 5000) |
| `mbus-ctl send break 0` | The same for the line number 0 of `show lines` |
| `mbus-ctl help` | The list of the commands |

You may shorten the words: `sho conn /cont`, `sho lin`, `sho gw`, `reset conn 7`, `restart gw`, `send br 0`.
`SERIALS` is the same as `LINES`, `GW` is the same as `GATEWAY`. Only `res` is too short: it can be
`RESET` or `RESTART`.

```
$ sudo mbus-ctl sho conn
Connections of the MODBUS gateway at 07-NOV-2026 00:07:44

Listener #0  0.0.0.0:502  MODBUS -> /dev/ttyUSB0  UP, 2 of 8 connection(s), accepted 2, rejected 0
      Id   Sd  Client                 Connected             Duration    Requests   Answers  Errors    Bytes in   Bytes out
       1    8  10.0.0.7:44770         07-NOV-2026 00:07:44  00:00:00           7         7       0          84          91
       2    9  10.0.0.9:44772         07-NOV-2026 00:07:44  00:00:00           3         3       0          36          33

Total: 2 connection(s)
```

`Id` is the number of the connection for `reset`. `Sd` is the number in `[#8]` of the log lines of
this client. `Errors` are the answers with a MODBUS exception plus the requests which broke the
connection. For a RAW port the columns are `To line` and `From line`.

**send break** sends a BREAK to a serial line. A console behind a RAW listener needs it: its client
cannot send a BREAK (see 3.3, 3.4). Give the line by the last part of the device name (`ttyUSB1`)
or by its number in `show lines`. Put a full name in double quotes (`'"/dev/ttyUSB1"'`): `mbus-ctl`
takes a word which starts with `/` for an option. If a client is connected to the line, its session
sends the BREAK: first the data of the client, then the BREAK, then the session goes on. If a
MODBUS exchange holds the line, the gateway waits for it up to 3 seconds. The answer:
`%T2R-S-CTLBRKSENT, A BREAK of 300 msec has been sent to </dev/ttyUSB1>`. The duration is
rounded up to 100 ms.

**restart gateway** step by step:

1. The gateway checks the settings file in a separate process (`mbusgw-t2r /settings=<file> /check`).
2. If the file has an error (a warning is not an error), nothing is restarted. You see the problems, for example
   `%CFG-E-SYNTAX, ...` and then `%T2R-E-CFGREJECT, ... are refused` (section 7.2); the gateway works
   on with the old settings. Fix the file and try again.
3. If the file is good, the gateway disconnects the clients, closes the ports and starts itself
   again with the same command line. The PID stays the same: systemd and procd see nothing.
4. `mbus-ctl` waits until the gateway answers again and prints `%T2R-S-CTLBACK`. It takes 3--15
   seconds. The clients connect again by themselves.

With systemd, `sudo systemctl reload mbusgw-t2r` does the same. After an upgrade of the package
use `systemctl restart` (the .deb does it for you): `restart gateway` starts the program file
which is running now.

Two more options of the gateway:

| Option | Meaning |
|--------|---------|
| `/control=<file>` | Another socket file (two gateways on one computer need two files); then `mbus-ctl ... /socket=<file>` |
| `/control=NONE` | No control channel at all |
| `/check` | Only check the settings file and exit: `%T2R-S-CHECKOK` and exit status 0 --- the file is good (the status is 0 also when there are only warnings, `%CFG-W-...`) |

The gateway and `mbus-ctl` talk a small binary protocol (TLV records, see README.md). You cannot
type to the gateway's local socket by hand: always use `mbus-ctl` (or, for many gateways, MQTT, see 4.4).

### 4.4. Control through MQTT

This works only if the `mqtt` group is set (3.6). The commands are the same as of
`mbus-ctl`: `SHOW GATEWAY`, `SHOW LINES`, `SHOW CONNECTIONS`, `RESET CONNECTIONS`,
`RESTART GATEWAY`, `SEND BREAK`. `mbus-ctl` over the local socket works exactly as before; you can use both.

**The topics.** `<prefix>` and `<id>` are the settings of the `mqtt` group (by default `t2r`
and the host name):

| Topic | Who publishes | Payload | Retained |
|---|---|---|---|
| `<prefix>/<id>/cmd` | you | A command for this gateway: a JSON object (see the attributes below) | no |
| `<prefix>/all/cmd` | you | The same command for **all** the gateways with this prefix | no |
| `<prefix>/<id>/reply` | the gateway | The answer to a command: a JSON object, `req` of the command in it | no |
| `<prefix>/<id>/status` | the gateway | `{"state":"online"}` when it is up. `{"state":"offline"}` when it has stopped: if the gateway dies, the broker publishes this by itself (the "will") | yes: a new subscriber gets the last one at once |
| `<prefix>/<id>/state` | the gateway | The answer of `show gateway` (`"req":"state"`), every `status` seconds; not published if `status` is 0 or the broker is away | yes |

Everything goes with QoS 1, both the publications of the gateway and its subscriptions. Do not publish a command with the retain flag: the broker would hand it to the gateway again after every reconnect.

**A command** is a flat JSON object of at most 1024 octets with the keys `cmd`, `req` and the arguments of the command; a longer one is dropped (`MQTTERR`, and no answer). **The answer** is a JSON object with the keys `req`, `cmd`, `sts`, `ok`, `records` and, when there are, `count`, `cut`, `reason`. Every key, every record and every value code is in the reference *The attributes of the MQTT commands and answers* at the end of this section.

**Examples** with `mosquitto_pub` and `mosquitto_sub` (the package `mosquitto-clients`). The
broker is `broker`; the gateway has `id = "gw1"`. If the broker wants a login, add
`-u <user> -P <password>`. Start the watcher in the second terminal first:

```
$ mosquitto_sub -h broker -t 't2r/gw1/reply' -v
```

The version, the uptime, the listeners:

```
$ mosquitto_pub -h broker -t t2r/gw1/cmd \
    -m '{"cmd":"show gateway","req":"1"}'
```

The answer in the first terminal (shortened):

```
t2r/gw1/reply {"req":"1","cmd":"SHOW GATEWAY","sts":1,"ok":true,
               "records":[{"rec":"gateway","ident":"V.01-06",...}]}
```

The TCP clients (note the `id` of a client):

```
$ mosquitto_pub -h broker -t t2r/gw1/cmd \
    -m '{"cmd":"show connections","req":"2"}'
```

Disconnect the client with `id` 5, or all the clients of an address, or everybody:

```
$ mosquitto_pub -h broker -t t2r/gw1/cmd \
    -m '{"cmd":"reset connections","req":"3","id":5}'
$ mosquitto_pub -h broker -t t2r/gw1/cmd \
    -m '{"cmd":"reset connections","req":"3","addr":"192.168.1.20"}'
$ mosquitto_pub -h broker -t t2r/gw1/cmd \
    -m '{"cmd":"reset connections","req":"3","all":1}'
```

Send a BREAK of 300 ms to the serial line number 0 (or give `"device":"ttyUSB1"`):

```
$ mosquitto_pub -h broker -t t2r/gw1/cmd \
    -m '{"cmd":"send break","req":"4","line":0,"brkmsec":300}'
```

A command for the whole fleet: every gateway with the prefix `t2r` answers to **its own** `reply` topic
(`+` means "any gateway"):

```
$ mosquitto_sub -h broker -t 't2r/+/reply' -v &
$ mosquitto_pub -h broker -t t2r/all/cmd \
    -m '{"cmd":"show_lines","req":"fleet1"}'
```

Who is alive now (the retained `status` of every gateway comes at once, later --- every change)
and the last state of one gateway:

```
$ mosquitto_sub -h broker -t 't2r/+/status' -v
$ mosquitto_sub -h broker -t 't2r/gw1/state' -C 1
```

`RESTART GATEWAY` works through MQTT too: the settings file is checked first. A bad file gives an
answer with `"ok":false` and `check` records, and nothing restarts. With a good file the answer is
sent, and then the gateway restarts. After the restart the gateway shows `online` again.

The log shows `MQTTSTART`, `MQTTCONN` (connected) and, at the restart by MQTT, `MQTTCMD`.

#### The attributes of the MQTT commands and answers

This is the full list of the keys the gateway reads in a command and writes into an answer. The names are exactly as in the JSON. Numbers are plain decimal numbers, texts are in double quotes.

**The command.**

- A command is a flat JSON object (no objects or arrays inside) of at most 1024 octets. A value is a text in double quotes, a number, `true` (it means 1), `false` or `null` (both mean 0).
- The names of the keys may be written in any case (`CMD`, `Cmd`).
- A key the gateway does not know (`unknown argument <x>`), a number where a text is needed or a text where a number is needed (`<id> must be a number`), a bad address (`bad address <10.0.0.300>`): the command is not run, the answer says why. A key which the gateway knows but the command does not use is ignored.
- The numbers are checked: a negative number, or one which does not fit (`port` over 65535; `id`, `line`, `brkmsec`, `all` over 4294967295), is refused with `<port> 70000 is out of range`, and the command is not run. The command then checks the meaning: `port` 1..65535, `id` not 0, `line` must exist, `brkmsec` 100..5000.

What every command takes and what it puts into the `records` of the answer:

| Command | Arguments | Records of the answer |
|---|---|---|
| `show gateway` | none | `gateway`, then one `listener` for every listener |
| `show lines` | none | one `line` for every serial line |
| `show connections` | none | one `listener` for every listener, then one `connection` for every TCP client |
| `reset connections` | one of `all`, `id`, `addr` (with `port`) | one `reset` for every client disconnected; the key `count` |
| `restart gateway` | none | one `check` for every warning or error line of the settings check (none for a clean file); with `ok` true the gateway restarts after the answer |
| `send break` | `device` or `line`; `brkmsec` | one `result`: what has been sent |

The arguments:

| Key | Type | Command | Meaning |
|---|---|---|---|
| `cmd` | text | all | The command: `show gateway`, `show lines`, `show connections`, `reset connections`, `restart gateway`, `send break`. Any case; `_` may stand for a space (`show_lines`). Without it: `no "cmd" in the request` |
| `req` | text or number | all | Any text (up to 63 octets) or number. The gateway writes it back into the answer as the text, so you can match the answer to your command. `"`, `\` and the control characters in it become `_` |
| `id` | number | `reset connections` | The number of one connection: the `id` of a `connection` record. Not 0 |
| `addr` | text `"a.b.c.d"` | `reset connections` | The address of the clients to disconnect: all the connections from it (a bad address: `bad address <...>`) |
| `port` | number 1..65535 | `reset connections` | Used with `addr` only: disconnect just the client of this address with this port |
| `all` | number | `reset connections` | Not 0 (or `true`): disconnect all the clients. 0 is the same as no `all` |
| `line` | number | `send break` | The number of the serial line: the `line` of a `line` record, from 0 |
| `device` | text | `send break` | The serial line by its device: as in the settings (`"/dev/ttyUSB1"`) or the last part of it (`"ttyUSB1"`). If it fits more than one line, the answer says so: give the whole name or `line`. Wins over `line` |
| `brkmsec` | number 100..5000 | `send break` | The length of the BREAK in milliseconds. Default: 300. It is rounded up to a multiple of 100 |

`reset connections` takes the first selector it finds, in this order: `all`, `id`, `addr`; without any of them the answer is `which connection? Give an id, an address, address:port or ALL`.

**The answer** is always a JSON object. The keys come in this order:

| Key | Type | When | Meaning |
|---|---|---|---|
| `req` | text | always | Your `req` as text; an empty text if there was none |
| `cmd` | text | always | The command which has been run, in capitals with a space: `SHOW LINES`. `?` if no command has been run: an unknown command, a bad argument, a bad request |
| `sts` | number | always | The status of the command: an odd number is a success (1), an even one is a failure (2) |
| `ok` | true or false | always | `true` when `sts` is odd |
| `records` | list | always | The records, the same data as `mbus-ctl` shows. May be empty. Every record is an object whose first key is `rec`: `gateway`, `listener`, `line`, `connection`, `reset`, `check` or `result` |
| `count` | number | `reset connections`, success | How many clients have been disconnected |
| `cut` | `true` | only if it happened | The answer did not fit (about 16 KB): the records after this point are left out (whole records only) |
| `reason` | text | only if `ok` is false | Why the command has failed, for a human: do not parse it |

The usual reasons: `unknown command <x>`, `unknown argument <x>`, `no "cmd" in the request`, `not a flat JSON object`, `no connection matches <id or address>`, `no serial line <x>, see SHOW LINES`, `duration N msec is out of 100..5000`, `device <x> is absent`, `the settings check has failed, the gateway goes on as it is` (with the `check` records).

**The records.** Every record is an object; the first key is `rec`, the other fields follow in the order of the tables below. A number is never negative. Time is in seconds since the Epoch (01-JAN-1970 00:00:00 UTC): `date -d @1798559352`. An address is a text `"a.b.c.d"`.

`rec` = `gateway` (`show gateway`, one record):

| Field | Type | Unit | Meaning |
|---|---|---|---|
| `ident` | text |  | The version of the gateway, `V.01-06` |
| `rev` | text |  | The revision of the code, `01.06.00` |
| `arch` | text |  | The architecture the gateway is built for, `x86_64` |
| `pid` | number |  | The process id |
| `started` | number | seconds since the Epoch | When the gateway started |
| `now` | number | seconds since the Epoch | The time of the answer; `now` - `started` is the uptime |
| `settings` | text |  | The settings file |
| `control` | text |  | The socket file of `mbus-ctl`; an empty text with `/control=NONE` |
| `lines` | number | pieces | The serial lines |
| `listeners` | number | pieces | The listeners (TCP ports) |
| `up` | number | pieces | The listeners which listen now |
| `connections` | number | pieces | The TCP clients connected now (all the modes) |

`rec` = `listener` (`show gateway` and `show connections`, one for every listener, in the order of the settings):

| Field | Type | Unit | Meaning |
|---|---|---|---|
| `lsn` | number |  | The number of the listener, from 0 |
| `addr` | text |  | The address it listens on (`0.0.0.0` --- any) |
| `port` | number |  | The TCP port |
| `mode` | number | code | 0 `MODBUS`, 1 `RAW`, 2 `TELNET` |
| `target` | text |  | The serial device of the listener |
| `state` | number | code | 0 `DOWN` (no listening socket), 1 `UP` (listens) |
| `connlm` | number | clients | The most clients at the same time (`connlm`) |
| `idletmo` | number | seconds | The idle time after which a silent client is disconnected (`idletmo`) |
| `sessions` | number | clients | The clients connected now |
| `accepted` | number | connections | Accepted since the start |
| `rejected` | number | connections | Refused since the start: over `connlm` |

`rec` = `line` (`show lines`, one for every serial line, in the order of the settings):

| Field | Type | Unit | Meaning |
|---|---|---|---|
| `line` | number |  | The number of the line, from 0 (the `line` argument of `send break`) |
| `device` | text |  | The serial device |
| `baud` | number | bit/s | The speed |
| `databits` | number | bits | Data bits, 5..8 |
| `parity` | text |  | `"N"` none, `"E"` even, `"O"` odd |
| `stopbits` | number | bits | Stop bits, 1 or 2 |
| `iotmo` | number | milliseconds | The time to wait for the answer of a device (`iotmo`) |
| `lategd` | number | milliseconds | How long the line is listened to after a failed request (`lategd`) |
| `rs485` | number | 0 or 1 | 1: the kernel drives the RS-485 direction (`rs485`) |
| `addts` | number | 0 or 1 | 1: the Time Stamp pseudo device is on, a time stamp is added to the answers (`ts_enabled`, chapter 6) |
| `state` | number | code | 2 `CLOSED` (no listener has opened the line), 3 `ABSENT` (the device is absent or lost), 4 `OPEN` |
| `listeners` | number | pieces | How many listeners use this line |
| `sessions` | number | clients | The clients connected to this line now |

`rec` = `connection` (`show connections`, one for every TCP client):

| Field | Type | Unit | Meaning |
|---|---|---|---|
| `id` | number |  | The number of the connection (the `id` argument of `reset connections`; `Id` in `mbus-ctl`) |
| `sd` | number |  | The socket number (`[#8]` in the log lines of this client) |
| `lsn` | number |  | The listener the client is connected to |
| `mode` | number | code | The mode of that listener: 0 `MODBUS`, 1 `RAW`, 2 `TELNET` |
| `addr` | text |  | The address of the client |
| `port` | number |  | The TCP port of the client |
| `since` | number | seconds since the Epoch | When the client has connected |
| `reset` | number | 0 or 1 | 1: the connection is being disconnected by `reset connections` |
| `nreq` | number | requests | MODBUS requests received. Always 0 for `RAW` and `TELNET` |
| `nans` | number | answers | MODBUS answers sent. Always 0 for `RAW` and `TELNET` |
| `nerr` | number | pieces | The answers with a MODBUS exception plus the requests which broke the connection. Always 0 for `RAW` and `TELNET` |
| `nrx` | number | octets | Octets received from the client (`RAW`, `TELNET`: those which went to the line) |
| `ntx` | number | octets | Octets sent to the client (`RAW`, `TELNET`: those which came from the line) |

`rec` = `reset` (`reset connections`, one for every client disconnected):

| Field | Type | Unit | Meaning |
|---|---|---|---|
| `id` | number |  | The number of the connection |
| `addr` | text |  | The address of the client |
| `port` | number |  | The TCP port of the client |

`rec` = `check` (`restart gateway`, one for every warning or error line of the settings check):

| Field | Type | Unit | Meaning |
|---|---|---|---|
| `text` | text |  | The log line as the gateway prints it: the time, the process id, `[module\routine:line]` and the message with `-W-`, `-E-` or `-F-` (`%CFG-E-SYNTAX, ...`, `%T2R-E-CFGREJECT, ...`; see 7.1 and 7.2) |

`rec` = `result` (`send break`, one record):

| Field | Type | Unit | Meaning |
|---|---|---|---|
| `device` | text |  | The serial device the BREAK has been sent to |
| `brkmsec` | number | milliseconds | The length of the BREAK which has been sent: the asked one rounded up to a multiple of 100 |
| `relay` | number | 0 or 1 | 1: the BREAK was sent by the RAW or TELNET session of the line (after the data of the client); 0: by the gateway itself |

The value codes in one place:

| Field | Value | Meaning |
|---|---|---|
| `mode` (`listener`, `connection`) | 0 / 1 / 2 | `MODBUS` / `RAW` / `TELNET` |
| `state` (`listener`) | 0 / 1 | `DOWN` / `UP` |
| `state` (`line`) | 2 / 3 / 4 | `CLOSED` / `ABSENT` / `OPEN` |
| `parity` (`line`) | `"N"` / `"E"` / `"O"` | none / even / odd |
| `rs485`, `addts`, `reset`, `relay` | 0 / 1 | no / yes |

The answers as they come (the real text is one line; it is wrapped here). A line:

```
{"req":"1","cmd":"SHOW LINES","sts":1,"ok":true,"records":[
  {"rec":"line","line":0,"device":"/dev/ttyUSB0","baud":9600,
   "databits":8,"parity":"E","stopbits":1,"iotmo":300,"lategd":150,
   "rs485":0,"addts":0,"state":4,"listeners":1,"sessions":0}]}
```

A client disconnected, and a refusal:

```
{"req":"2","cmd":"RESET CONNECTIONS","sts":1,"ok":true,"records":[
  {"rec":"reset","id":2,"addr":"127.0.0.1","port":52480}],"count":1}
{"req":"3","cmd":"RESET CONNECTIONS","sts":2,"ok":false,"records":[],
 "reason":"no connection matches <127.0.0.1:1>"}
```

## 5. Reading the log

Every important event is printed as a line with a **message code**:

```
%T2R-E-CRC16ERR, [#4:</dev/ttyUSB0>] RTU CRC16 check error (received: 0x1234, calculated: 0xABCD)
 ^   ^  ^
 |   |  +-- the code: look it up in the table of section 7
 |   +----- severity: S=success, I=info, W=warning, E=error, F=fatal
 +--------- the facility (always T2R for this program)
```

`[#4:</dev/ttyUSB0>]` means: file descriptor #4, the serial port in question.

## 6. The Time Stamp pseudo device

The gateway can answer *by itself* --- without touching the line --- to a read request sent
to a special slave address. The answer is the current time of the gateway's host. This lets a
SCADA read precise time over plain MODBUS.

With `ts_enabled = 1; ts_unit = 135; ts_fncode = 4; ts_base_reg0 = 135;` a request "read N
input registers starting at 135 from slave 135" returns:

| Registers requested | You get |
|---------------------|---------|
| 4 | seconds of the UNIX epoch, 64 bits, the most significant 16-bit word first: R0=bits 63..48, R1=47..32, R2=31..16, R3=15..0 |
| 8 | + nanoseconds, packed the same way into R4..R7 |
| 9 | + R8 = the local timezone offset, in **signed minutes** (e.g. Moscow = +180) |

Assemble the seconds as `(R0<<48)|(R1<<32)|(R2<<16)|R3`.

Any other register count in a TS request is answered with the MODBUS exception
`ILLEGAL_DATA_ADDRESS` --- this is on purpose.

## 7. Troubleshooting --- symptom, cause, action

**The golden rule: run with `/trace` and read the log. The gateway always says what it
dislikes.**

| You see | What it means | What to do |
|---------|---------------|------------|
| A TCP client hangs for seconds (or for good) in the middle of an exchange, on a NaPi board (Rockchip GMAC, stmmac); `ss -tni` shows the send queue full and `backoff:` growing | The network card of the board computed a wrong TCP checksum for a frame: the peer drops it and every retransmission (`nstat -az TcpInCsumErrors` grows on the RECEIVING side, on a stmmac board also `ethtool -S end0 \| grep mmc_rx_tcp_err`) | the `.deb`/`.rpm` from 1.5.2 on install the rule themselves (`/usr/lib/udev/rules.d/98-mbusgw-t2r-gmac-txcsum.rules`, applied at once) - `ethtool` must be there; otherwise install `98-napi-gmac-txcsum.rules` (in the docs directory) into `/etc/udev/rules.d/` and reboot, or now: `sudo ethtool -K end0 tx off`. To keep the checksum of the card: `sudo ln -s /dev/null /etc/udev/rules.d/98-mbusgw-t2r-gmac-txcsum.rules` and remove a copy of `98-napi-gmac-txcsum.rules` from `/etc/udev/rules.d/` |
| `%T2R-E-DEVOPNERR, Cannot open the device </dev/ttyUSB0>, errno: 2` | errno 2 = the file does not exist: the adapter is unplugged or the name is wrong | `dmesg \| tail` after plugging the adapter; fix `device` in the settings. Since X.00-13ECO09 the TCP port is opened anyway (`DEVABSENT`), the device is tried every second |
| `%T2R-E-DEVLOST, [...] tcflush(), errno: 5 --- the device is lost, it will be reopened every 1000 msec` (or `writev()`, `read()`, `hangup`) | The USB adapter has gone: unplugged, a hub reset, a power dip; the clients get the exception 10 | nothing, if it comes back: `DEVREADY` follows. If not: `dmesg \| tail`; check the cable and the power; if it came back under another `ttyUSB` number, use a permanent name (section 3.1) |
| `%T2R-W-DEVABSENT, Device <...> is absent --- it will be opened every 1000 msec ...` | At the start the serial port was not there or was busy (the line above says why); its TCP port works and answers the exception 10 | plug in the adapter --- `DEVREADY` follows; or fix `device` in the settings |
| The client gets the exception `0x0A` (10) | The serial port of this TCP port is absent or lost (see `DEVLOST`, `DEVABSENT`) | see `DEVLOST` above |
| the same, `errno: 13` | Permission denied | run with `sudo` or add yourself to the `dialout` group. Since V.01-04ECO13 this TCP port is not opened (`TGTOPNERR`); if no TCP port is opened at all, the gateway exits (`NOLSNRUP`) --- under systemd or procd it is started again every 5 seconds and comes up once the rights are fixed. An adapter which comes back at run time without the rights is told once (since V.01-04ECO14), its TCP port stays and the adapter is tried every second: fix the rights (a udev rule), `DEVREADY` follows |
| `%T2R-E-CFGREJECT, Settings <...> are refused: N problem(s), ...` | The settings file has errors (the warnings are not counted). Nothing is applied: the gateway does not start (`/check` fails; `restart gateway` is refused and the gateway goes on as it is) | read the `%CFG-E-...` lines above it: each names the setting, the file, the line and the column. Fix all of them, check with `mbusgw-t2r /settings=<file> /check` (see 7.2). After an upgrade to V.01-03 a file which worked before may be refused: for example a listener whose `target` is not in `serials`, or a setting the gateway does not know |
| `%T2R-W-CFGDEFAULTS, Settings <...>: N value(s) not usable ...` and `%T2R-W-CHARSDEF, ...` | A value of a setting which has a default is bad. The gateway has started, but with the default, and the default may not fit your line (for example, the speed: the devices do not answer) | read the `%CFG-W-...` lines above, correct the file, check it with `mbusgw-t2r /settings=<file> /check` (see *Bad values and defaults* in 3.1) |
| the same, `errno: 16` | The port is busy: another program holds it | find it: `sudo fuser /dev/ttyUSB0`; stop it |
| `%T2R-E-NOANSWER, [...] Did not get an answer in 1000 msec` | The request went out, nothing came back | 1) wrong slave address in the client's request; 2) wrong wiring (swap A/B of RS-485); 3) wrong speed/parity --- re-check `chars`; 4) the device is simply off |
| `%T2R-E-CRC16ERR, [...] (received: X, calculated: Y)` | Octets arrive, but damaged | 1) `chars` does not match the device (most common!); 2) line noise --- check the grounding, the termination resistors, the cable length; 3) two masters on one line |
| `CRC16ERR` on a part of the requests after a reboot or a replug of the adapter; it goes away after any other program (`stty raw`, pyserial) has opened the port | A gateway older than X.00-13ECO07 kept the CR-to-NL translation (`icrnl`) of a fresh port: an octet 0x0D in the answer became 0x0A | update to X.00-13ECO07 or newer; for an older gateway: `ExecStartPre=/bin/stty -F /dev/ttyUSB0 raw` (one per port) in the unit |
| `%T2R-E-BADFRAME, [...] !UL octets, allowed [5..256]` | Something arrived, but it is not a sane MODBUS frame | usually the same causes as CRC16ERR; with 400+ octets of garbage --- a foreign, non-MODBUS device on the line |
| `%T2R-W-FRAMETMO, [...] Frame is not completed in ...` | The answer started but never finished in time | a very slow or hanging device; raise `iotmo`; check the cable |
| `CRC16ERR`, `BADFRAME` or `FRAMETMO` now and then, on a USB adapter (FTDI) only; a direct `mbpoll` on the same port is fine | The FTDI adapter gives the answer by pieces, once in 16 msec (its `latency_timer`). Since X.00-10 the gateway waits for the whole answer of the usual functions (01-06, 15, 16, 23), but the other functions are still cut | set `latency_timer` to 1 msec --- it also makes every answer faster: `sudo cp /usr/share/doc/mbusgw-t2r/99-ftdi-latency.rules /etc/udev/rules.d/`, then `sudo udevadm control --reload && sudo udevadm trigger --subsystem-match=usb-serial`; check: `cat /sys/bus/usb-serial/devices/ttyUSB0/latency_timer` must print `1` |
| `%T2R-W-LATEANS, [...] N octets have arrived after the failed exchange (a late answer?) --- dropped` after `NOANSWER` | The device answered, but later than `iotmo`; the answer has been thrown away | raise `iotmo` of this serial port: take it with a margin over the slowest device on the line |
| `%T2R-W-ECHOMISM, [...] Echo of the write request: address A, value/quantity V (REQ: ...) --- mismatch` | The answer to a write (functions 5, 6, 15, 16) is not the echo of this request: usually a late answer to an earlier request; the client gets exception 4 | raise `iotmo` (see LATEANS); if it happens with a fast device --- two masters on one line; if it happens on **every** write to one device --- the device does not echo the request as the MODBUS specification wants (e.g. returns the stored, clamped value): the write is done, but reported as failed --- tell us the device model |
| `%T2R-W-BCMISM, [...] The answer counts N octets of data, the request asks for M --- not for this request (a late answer?)` | The answer to a read (functions 1-4, 23) carries another count of registers or coils than the request asks for: the request gets exception 4 (since V.01-04ECO12) | now and then --- usually a late answer to an earlier request: raise `iotmo` (see LATEANS); on **every** read from one device --- the device does not answer as the MODBUS specification wants (older releases passed such a short answer after a FRAMETMO): tell us the device model |
| `%T2R-W-EXCRPT, [...] Report exception 4 (SERVER_DEVICE_FAILURE) ...` | The gateway told the TCP client "the serial side failed" | look at the *previous* log line --- it names the real reason (NOANSWER, CRC16ERR, ...) |
| `%T2R-W-CONNLIMIT, [...] --- the listener has reached its connection limit (N) --- the connection is rejected` | The port already has `connlm` clients connected | if they are all real clients, raise `connlm` of this listener; otherwise find who keeps the connections open: `ss -tn` |
| `%T2R-W-IDLETMO, [...] No activity for the past N seconds (idletmo) --- close the connection` | A client has sent nothing for `idletmo` seconds | normal for a client which polls rarely --- it reconnects; to keep the connection, raise `idletmo` of this listener |
| `%T2R-W-RAWBUSY, [...] --- the raw listener is busy and <takeover> is off --- the connection is rejected` | A client is already connected to the RAW port and `takeover = 0` | normal. Disconnect the first client, or set `takeover = 1` |
| The log shows `BRKSENT`, but the console does not react to the BREAK | The adapter cannot send a BREAK (the kernel tells nothing); on a VAX the halt by BREAK is off by its switch | take an FTDI, CP210x or PL2303 adapter; on a VAX turn Halt/Break enable on (3.4) |
| A client shows strange characters like `ÿû` right after the connect | The client is not `telnet` but a "COM over TCP" program or `nc` connected to a `TELNET` listener | such programs need `mode = "RAW"` |
| `%T2R-E-TXDRAINTMO, [...] --- the request has not been transmitted in N msec` | The USB adapter took the request but did not send it out; the request gets exception 4 | the adapter or its USB link hangs: `dmesg \| tail`; replug the adapter or reboot the board. Since X.00-13ECO01 the line is not blocked by it: the next request tries again |
| `TXDRAINTMO` on a port with `flow = "RTS/CTS"` | The device (or the cable) holds CTS off, so the gateway may not send | check that the cable has the RTS and CTS wires and that the device uses the RTS/CTS handshake (a device with DTR/DSR needs the cable of 3.1); if it does not, set `flow = "NONE"`. On a RAW listener the data from the client just does not go out; if the client goes, its last data may be dropped by `RAWSTALL`, or (USB) when the next client comes and CTS is still off; a client which comes at once may wait for that up to `iotmo`, 5 seconds at most (the data of the clients which come before the end of that wait is not dropped, it goes out in turn). While CTS is off a MODBUS request waits for it up to `iotmo`, then it is not sent at all (`CTSOFF`, exception 4). If CTS goes off in the middle, the rest of the request is discarded; a USB adapter of the usb-serial kind is closed and opened again for that (tried on FTDI) |
| `%T2R-E-DEVLOCKERR` / `DEVBUSY` on every request of one port, the other ports are fine | Another request holds the line and does not end | update to X.00-13ECO01 or newer (an older gateway can hang forever in the serial driver). Before the restart, save what the stuck thread does: `for t in /proc/$(pidof mbusgw-t2r)/task/*; do echo $t $(cat $t/wchan); done` |
| `%T2R-E-SESSFAIL, [...] --- cannot start a session thread, pthread_create()->11` | Too many **RAW or TELNET** clients at once: each of them takes a thread (the MODBUS clients do not: see 3.5), and systemd limits the service (`TasksMax`, 578 on a small board) | find who keeps so many connections open (`ss -tn`); if they are all real, raise the limit: `TasksMax=2048` in the `[Service]` section of the unit, then `systemctl daemon-reload` |
| The clients of one serial port wait long or time out, the other ports are fine | The requests of one line run one after another; this line is slow or dead (the device does not answer: look for `NOANSWER`, `FRAMETMO`, `DEVLOST` in the log), so the requests wait in its queue. The other lines are not affected (since V.01-06) | fix the device or the cable; a client which gives up is dropped from the queue by itself. Fewer clients on this line help too |
| `%T2R-E-POOLERR, Worker #1 of the request pool --- cannot be started, pthread_create()->11` | The system has refused a new thread: a limit of threads or the memory | the gateway goes on with the other workers (if none starts, it does not start at all). Lower `workers`, close other programs, raise the limit (`TasksMax` of the systemd unit, `ulimit -u`) |
| `%T2R-W-MQTTDISC, MQTT: disconnected from <mqtt://...> (...) --- reconnecting` once | The connection to the broker was lost; the gateway connects again by itself | nothing; the `status` topic shows `online` again |
| the same `MQTTDISC` again and again, or no `MQTTCONN` at all | The broker is down or cannot be reached | check `uri`, the network and the firewall (the port 1883), the log of the broker (`journalctl -u mosquitto`); try `mosquitto_sub -h <host> -t '#'` from the same computer. The MODBUS service works meanwhile |
| `%T2R-E-MQTTERR, MQTT: connect()->5 (...)` | The broker has refused the gateway (5 = not authorised, 4 = bad user or password, 2 = the client name is not accepted) | check `user`, `password` and the access rules of the broker; `id` must be different for every gateway (two gateways with one `id` throw each other out) |
| `%T2R-E-MQTTERR, MQTT: command()-><length> (too long, dropped)` | A command is longer than 1024 octets; it is not run and not answered | send a shorter command |
| `%T2R-E-MQTTERR, MQTT: t2r$mqtt_start()->22 (<prefix> and <id> may not have '/', '+', '#')` | A wrong character in `prefix` or `id` | remove `/`, `+`, `#`; restart the gateway. It works without MQTT meanwhile |
| `%T2R-E-MQTTURI, MQTT: <...> --- not mqtt://host[:port]` | `uri` is wrong: `mqtts://` (no TLS in the Linux version), no host, a bad port | write `mqtt://host` or `mqtt://host:1883` |
| `%T2R-W-MQTTOFF, MQTT is not built in --- the <mqtt> settings are ignored` | The `mqtt` group is in the file, but this gateway was built without libmosquitto | install a gateway with MQTT, or build it so (see 3.7); or remove the `mqtt` group |
| A command to `.../cmd` gets no answer | Wrong topic or `id`; the command is not a flat JSON object; the gateway is not connected (see `status`); the command is longer than 1024 octets | watch `t2r/#` with `mosquitto_sub -v`; a bad JSON gets an answer with `"ok":false` and a `reason`, no answer at all means the gateway has not got it |
| `%T2R-E-LSNRERR, Listener 0.0.0.0:502 --- bind() error, errno: 98` | errno 98 = the TCP port is already taken | another gateway instance is running, or another program owns the port: `sudo ss -tlnp \| grep 502` |
| the same, `errno: 13` | Ports below 1024 need root | run with `sudo`, or use a port >= 1024 (e.g. 5502) |
| The client connects but every answer is an exception `0x04` | See EXCRPT above | the trouble is on the serial side; `/trace` and read backwards |
| Everything looks fine, but the data is wrong/shifted | Byte order confusion on the client side | MODBUS registers are big-endian 16-bit words; check how your client assembles 32/64-bit values |

### 7.1. The message codes reference

| Code | Severity | When it appears |
|------|----------|-----------------|
| `REVISNF` | I | At start: the program version. Quote it when asking for help |
| `DEVREADY` | S | The serial port is open and configured; shows the actual baud, the answer timeout and the t3.5 interval |
| `LSNRRDY` | S | The TCP port is listening; shows the address, the port and the target device |
| `NETCONN` | S | A TCP client has connected; shows its address:port and the listener |
| `NETDISCN` | S | A TCP client has disconnected; shows its address:port |
| `DEVOPNERR` | E | The serial port cannot be opened; `errno` says why (2 = no such file, 13 = permissions, 16 = busy) |
| `LSNRERR` | E | `bind()`/`listen()` failed for a TCP port; `errno` says why (98 = taken, 13 = privileges) |
| `NOANSWER` | E | The device did not answer within the `iotmo` timeout |
| `FRAMETMO` | W | The answer began but was not completed within the timeout |
| `BADFRAME` | E | The received frame length is outside the sane [5..256] range |
| `CRC16ERR` | E | The checksum of the received frame does not match; both values are shown |
| `EXCRPT` | W | A MODBUS exception is being returned to the TCP client; the code and its name are shown |
| `EXITST` | I | The gateway exits; shows the exit flag and the final status |
| `SYSERR` | E | A system call failed; its name, the return value and errno are shown. Quote the line when asking for help |
| `NETSYSERR` | E | A system call on a TCP connection failed (recv, send, poll, accept); the connection is closed |
| `NETSYSWRN` | W | A socket option cannot be set; the gateway keeps working |
| `TTYSYSERR` | E | A system call on the serial port failed (poll, read); the request gets exception 4 |
| `TTYSYSWRN` | W | A minor serial port call failed (tcflush, poll/read while flushing); the gateway keeps working |
| `DEVSYSERR` | E | A serial port setup call failed (tcgetattr, tcsetattr, cfsetspeed, mutex); the port is not used |
| `DEVSYSWRN` | W | Waiting for the serial line took too long (pthread_mutex_timedlock); the gateway tries again |
| `PEERCLOSE` | I | The TCP client has closed the connection --- the normal end of a session. Since V.01-01ECO01 also: a client has closed while its request waited for a busy line (e.g. behind a NOANSWER) --- the request is dropped, the line is not used for it, the `connlm` place of the client is free within 0.5 s; a half-closed client (`shutdown(SHUT_WR)`, `nc -N`) gets its answer on a free line, but not after such a wait |
| `ALLSENT` | W | Nothing left to send on a TCP connection --- harmless |
| `BADPROTO` | E | A TCP request has a non-zero MBAP protocol id: the client does not speak MODBUS TCP; the connection is closed |
| `PDUSHORT` | E | A TCP request is too short to be a MODBUS request; the connection is closed |
| `PDULONG` | E | A TCP request has a MODBUS PDU longer than 253 octets (the MBAP length field is above 254): it does not fit into an RTU frame of 256 octets; the connection is closed. Since V.01-04ECO11 (was 256) |
| `IDLETMO` | W | A TCP client has been silent for `idletmo` seconds (60 by default); the connection is closed |
| `NETRDTMO` | E | A TCP client started a request but did not finish it in time; the connection is closed |
| `NETWRTMO` | E | A TCP client does not read its answers: an answer has not gone in 300 seconds; the connection is closed. Since V.01-04ECO11 (before, such a client held its connection for ever) |
| `REQFAIL` | W | A request is answered with a MODBUS exception; the previous lines say why |
| `NETPOLLEV` | W | A TCP connection broke: the client reset it (e.g. the polling program was restarted); the connection is closed |
| `SESSFAIL` | E | No thread for a new RAW or TELNET client (a MODBUS client needs no thread of its own since V.01-06): too many connections at once (see Troubleshooting); the client is dropped |
| `LSNRABRT` | W | A TCP listener is stopped --- normal at the gateway exit |
| `TGTOPNERR` | E | A TCP port is not opened because its serial port cannot be used: no access rights (errno 1, 13), not a serial port (`tcgetattr()`, errno 25), a wrong path (errno 20, 21, 36, 40); the previous line says why. Any other failure --- an absent (errno 2, 5, 6, 19) or busy (errno 16) device, an adapter still starting --- does not stop the TCP port (see `DEVABSENT`); before V.01-04ECO13 no open failure did |
| `NOLSNRUP` | E | Not a single TCP port could be opened; the gateway stops |
| `NOROOM` | E | An answer does not fit into the buffer --- an internal error, please report it |
| `MBAPLEN` | E | The MBAP length field does not match the received data; the request is rejected |
| `REQSHORT` | E | Not issued since V.01-04ECO12 (its only issuer, an unused converter, is removed); the number is kept |
| `SERNORS485` | W | rs485 = 1 is set, but this build has no RS485 support; the option is ignored |
| `DEVADDED` | I | A serials record is accepted; the line parameters are shown |
| `TSENABLED` | I | The Time Stamp pseudo device is on for this port |
| `TSDISABLED` | I | The Time Stamp pseudo device is off for this port (the default) |
| `LSNADDED` | I | A listeners record is accepted; the address, the port, the target, the limits and the mode are shown (the text ends with `, Mode: MODBUS`, `, Mode: RAW` or `, Mode: RAW (takeover)`) |
| `CFGREJECT` | E | The settings file is refused because of errors: they are in the `%CFG-E-...` lines above it (the warnings are not counted), nothing is applied and the gateway does not start (see 7.2) |
| `CFGDEFAULTS` | W | N values of the settings file are not usable: see the `%CFG-W-...` lines above it. The gateway starts, the defaults are taken. Read the lines, correct the file and run `/check` again (see *Bad values and defaults* in 3.1) |
| `CHARSDEF` | W | A part of `<chars>` (speed, data bits, parity, stop bits) is not usable; the default is taken for it (speed 19200, data bits 8, parity E, stop bits 1). Correct `<chars>` |
| `SIGERR` | E | A signal handler cannot be set --- an internal error, please report it |
| `CFGERR` | E | The configuration cannot be processed; the previous lines say why |
| `CFGABORT` | F | The gateway stops because of the configuration errors above |
| `DEVLOCKERR` | E | The serial line stayed busy for 39 seconds (another request holds it); the request gets exception 4 |
| `TXNODATA` | W | An empty request was not sent --- harmless |
| `XMITERR` | E | The request cannot be written to the serial port; the request gets exception 4 |
| `XMITSHORT` | E | Only a part of the request has been written to the serial port |
| `RXBUFFULL` | W | The device sent more than 256 octets; the rest is dropped |
| `RXNODATA` | E | The answer started but no octet was collected |
| `RESPMISM` | W | The answer came from another slave or for another function: two masters or two devices with one address |
| `BADSPEED` | W | The speed is not a standard one; 9600 is used. Since V.01-04 the check of the settings does not let such a speed in: see `CHARSDEF` |
| `NOTTTY` | W | The device is not a serial port |
| `RS485OFF` | W | The RS485 mode cannot be switched on for this port; the port works without it |
| `RS485ON` | S | The RS485 mode is on for this port |
| `RAWSTALL` | W | A RAW client has gone, and the serial port has sent nothing of its last data for `iotmo` + 10 seconds + the time to send 2 KB at its speed (CTS is off, or the device has sent XOFF); the data is dropped, the port is free for the next client |
| `FLOWNOTSET` | W | The serial driver did not take the `flow` setting (some USB adapters have no RTS/CTS); the port works without the flow control |
| `DEVINIERR` | E | The serial port cannot be set up; the previous line says why |
| `DEVINIT` | I | The serial port is set up |
| `DEVCLSERR` | E | The serial port cannot be closed |
| `DEVNOTINI` | W | Closing a serial port which was never opened --- harmless |
| `DEVBUSY` | E | The serial line cannot be taken for a request; the request gets exception 4 |
| `CONNLIMIT` | W | A new TCP client is disconnected at once: the port already has `connlm` clients |
| `TXDRAINTMO` | E | The request was not sent out by the serial adapter in time; it is dropped, the request gets exception 4 |
| `CTSOFF` | E | The port has `flow = "RTS/CTS"` and the device has held CTS off for `iotmo`: the request is not sent, it gets exception 4 |
| `TXNOPURGE` | W | The data which was not sent cannot be discarded (no flow control, the gateway does not run as root, another program has the port open, or the driver cannot do it: the message tells which): it may still go to the line when the device is ready |
| `ECHOMISM` | W | The answer to a write request is not its echo (another address or value); the request gets exception 4 |
| `ECHOSHORT` | W | The answer to a write request is too short to be its echo (fewer than 4 octets after the function code: address and value); the request gets exception 4; a FRAMETMO comes before it (the gateway has waited `iotmo` for the rest of the echo). Since V.01-04ECO12 (was ECHOMISM with random numbers) |
| `BCMISM` | W | The device has answered a read with another byte count than the request asks for (more or fewer registers or coils); usually a late answer to an earlier request (see LATEANS, raise `iotmo`); the request gets exception 4 at once, the line is flushed. Since V.01-04ECO12 (was FRAMETMO after `iotmo` and a short answer passed as a success, or CRC16ERR) |
| `DEVLOST` | E | The serial port has gone (an USB adapter unplugged); it is closed and opened again every second, the requests get exception 10 meanwhile |
| `DEVABSENT` | W | The serial port is not there at the start (no such file, the adapter has gone), is busy or is still starting; the TCP port works anyway, the serial port is opened every second. No access rights, not a serial port or a wrong path stop the TCP port (`TGTOPNERR`) |
| `LATEANS` | W | After a failed request something came from the line within `lategd` --- a late answer; it is dropped |
| `LATEPRETX` | W | Something came from the line just before a request was sent --- a late answer to an earlier request; it is dropped |
| `RAWSTART` | I | A RAW session has started: the client address and the serial port are shown. Nothing to do. |
| `RAWSTOP` | I | A RAW session has ended; shows how many octets went to the line and how many came from the line. Nothing to do --- the numbers help to see if the data flowed at all |
| `RAWKICK` | W | A new client took the RAW port over (`takeover = 1`): the old connection is shut down. If this happens by itself again and again, two programs fight for one port --- stop one of them, or set `takeover = 0` |
| `RAWBUSY` | W | A new client is refused: the RAW port is busy and `takeover = 0`. Wait until the first client leaves, or set `takeover = 1` |
| `CTLREADY` | S | The control channel for `mbus-ctl` is open; the socket file is shown |
| `CTLOFF` | I | The control channel is switched off by `/control=NONE`; `mbus-ctl` cannot reach this gateway |
| `CTLBUSY` | W | Another running gateway already uses this socket file; this one works without the control channel. Give each gateway its own `/control=<file>` |
| `CTLERR` | W | The socket file cannot be made (the call and errno are shown: 2 = no such directory, 13 = no rights, 88 = the path is not a socket); the gateway works without the control channel |
| `CTLSYSWRN` | W | A system call of the control channel failed; the gateway keeps working |
| `CTLRESET` | I | The operator has disconnected this client (`mbus-ctl reset connection`). Nothing to do. |
| `CTLRESTART` | I | The operator has asked to restart (`mbus-ctl restart gateway`), the settings file is good; the gateway restarts |
| `CTLCHKFAIL` | E | `restart gateway` is refused: the settings file has errors (`mbus-ctl` shows them). The gateway works on with the old settings. Fix the file and try again |
| `CHECKOK` | S | `/check`: the settings file is good (maybe with warnings); the numbers of the serial ports and listeners are shown |
| `RESTARTING` | I | The gateway starts itself again with the same command line; the usual start lines follow |
| `EXECERR` | F | The restart has failed; the gateway stops. systemd and procd start it again; by hand --- start it again |
| `CTLNOGW` | E | `mbus-ctl` cannot reach the gateway. errno 2: the gateway is not running or the socket file is another (`/socket=`); 13: no rights --- use `sudo`; 111: the gateway is not running, its old file is left |
| `CTLANSERR` | E | The gateway has refused the request; its reason is shown |
| `CTLBADANS` | E | `mbus-ctl` does not understand the answer --- a gateway of another version? Quote the line when asking for help |
| `CTLWAIT` | I | `mbus-ctl` waits for the restarted gateway |
| `CTLBACK` | S | The gateway is back after the restart; the time, the PID and the TCP ports up are shown |
| `CTLNOBACK` | W | The gateway has not answered after the restart in time; read its log (`journalctl -u mbusgw-t2r`, `logread -e mbusgw-t2r`) |
| `CTLRESETN` | S | `mbus-ctl reset connection` has disconnected this many clients |
| `CTLBADSEL` | E | `mbus-ctl reset connection` needs a connection: an `Id` from `mbus-ctl sho conn`, an address `a.b.c.d`, `a.b.c.d:port` or `/all` |
| `BRKSENT` | I | A BREAK has been sent to the line; its duration and who asked: `IAC BRK of the client` (the client of a TELNET listener) or `SEND BREAK of the operator` (`mbus-ctl send break`). If the device has not noticed it, check that the adapter can send a BREAK (3.4) |
| `BRKNODRAIN` | W | No BREAK: the data has not left the line in 2 seconds. The device holds CTS off or has sent an XOFF. Check the cable and `flow` |
| `BRKTMO` | W | `mbus-ctl send break`: the session on the line has not taken the BREAK in time. Repeat the command |
| `BRKLATE` | W | `mbus-ctl send break`: the session has taken the BREAK but has not finished it in 11 seconds. Look for `BRKSENT` or `BRKNODRAIN` in the log |
| `CTLBRKSENT` | S | `mbus-ctl send break`: the BREAK has been sent; `(by its RAW/TELNET session)` --- the session of the client on this line has sent it |
| `CTLBRKLINE` | E | `mbus-ctl send break` without a line. Give the device (`ttyUSB1`) or the number from `show lines` |
| `CTLSELCOL` | E | The connection given to `mbus-ctl reset connection` is not an id (1 to 4294967295), `a.b.c.d` (no leading zeros) or `a.b.c.d:port` (1 to 65535, no sign, no blanks); the column shows where it goes wrong |
| `POOLSTART` | I | At start: the request pool is ready. Shows how many network workers there are, for how many serial lines there is a thread and a queue, and how many MODBUS clients the dispatcher can hold at most (the sum of `connlm` of the MODBUS listeners). Nothing to do. |
| `POOLERR` | E | A worker thread of the pool cannot be started (`pthread_create()` result is shown, 11 = no resources). The gateway goes on with fewer workers; it does not start if no worker could be started. Lower `workers` or raise the limits of threads |
| `MQTTSTART` | I | At start: the MQTT channel is set up. Shows the broker, the client name (`id`) and the topics `<prefix>/<id>/...`. It does not say that the broker is reached: wait for `MQTTCONN` |
| `MQTTCONN` | S | The gateway is connected to the broker; it publishes `online` and listens to its `cmd` topics. It appears after every new connection |
| `MQTTDISC` | W | The connection to the broker is lost (the library code is shown). The gateway tries again by itself. If it repeats: the broker is down or unreachable --- check `uri`, the firewall and the log of the broker. The MODBUS service goes on |
| `MQTTERR` | E | An MQTT call has failed: its name, the code and the text are shown. For example `connect` --- the broker has refused the gateway (user, password, rights); `command` `too long, dropped` --- the command is over 1024 octets; `t2r$mqtt_start` --- a wrong `prefix` or `id`. The gateway works without MQTT or tries again, depending on the call |
| `MQTTCMD` | I | A `RESTART GATEWAY` has come by MQTT and is accepted; the topic is shown. The gateway restarts after the answer is sent |
| `MQTTOFF` | W | The `mqtt` group is in the settings, but the gateway is built without MQTT (libmosquitto): the group is ignored. See 3.7 |
| `MQTTURI` | E | The `uri` of the `mqtt` group is not `mqtt://host[:port]` (`mqtts://` and other schemes are not supported in the Linux version, the port must be 1..65535); the gateway works without MQTT |
| `CTLCUT` | W | The answer did not fit into 64 KB (many hundreds of clients): the table is not full. Look at one listener's clients in its log |

*(The `S/I/W/E` letter is a part of the printed line: `%T2R-E-CRC16ERR, ...`.)*

### 7.2. The CFG messages (the check of the settings file)

The settings file is read and checked by the library yaLIBCFG; its messages start with `%CFG-E-` (an error)
or `%CFG-W-` (a warning) and end with the file, the line and the column of the problem. After the errors
the gateway prints `%T2R-E-CFGREJECT`, after the warnings `%T2R-W-CFGDEFAULTS`. The ones you will meet:

| Code | What it says | What to do |
|------|--------------|------------|
| `SYNTAX` | The file is not written in the right syntax | look at the line and the column shown (the real mistake is often just before it): a missing `;`, `=`, bracket or quote |
| `OPENIN` | The file cannot be opened; `errno` says why (2 = no such file, 13 = no rights) | check the name in `/settings=` and the rights on the file |
| `UNKNOWN` | A setting which the gateway does not know | a typo? Compare the name with sections 3.1 and 3.2 |
| `REQUIRED` | A required setting is missing | add it (see the `Required` column of the tables in chapter 3) |
| `VTYPE` | The value has a wrong type | write what the message expects: a text in quotes, a number without them, a keyword in quotes from the list |
| `RANGE` | A number is out of its range; the allowed range is in the message | fix the value |
| `LENGTH` | A text is too short or too long; the allowed length is in the message | fix the value |
| `COUNT` | Too few or too many records in a section (1..128 are allowed) | add the missing records, or cut the section |
| `BADKWD` | The value is not one of the allowed words; they are listed in the message | take one of them |
| `DUPKEY` | Two records have the same key (for example the same `device` twice); the line of the first one is shown | remove one of them |
| `DUPNAME` | A setting is written twice in one group (capital and small letters are not told apart), or a section twice | remove one of them |
| `CHECK` | A rule of the gateway is broken; the message says which (the form of `chars` or `bind`, UDP, a `target` which is not in `serials`, a serial port of a RAW listener used by another listener, `XON/XOFF` under `MODBUS`, `RTS/CTS` with `rs485 = 1`, ...) | read the text of the message and fix the setting it names |

`RANGE`, `BADKWD`, `VTYPE` and `CHECK` are printed as `%CFG-W-...` with `- the default is taken` at the end, when the setting has a default: the meaning is the same, but it is only a warning (see *Bad values and defaults* in 3.1).

The full list of the `CFG` messages is in the yaLIBCFG manual (Appendix A).

## 8. If nothing helps

Collect and attach to your question:

1. the full start-up log with `/trace` (from `REVISNF` to the first error),
2. your settings file,
3. the output of `ls -l <device>` and `dmesg | tail -20`,
4. the exact model of the RTU device and its documented line parameters.

With these four things the problem is almost always visible at a glance.
