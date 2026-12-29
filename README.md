```text
                             StarLet and NaPi Teams collaboration present

$$\      $$\ $$$$$$$\  $$\   $$\  $$$$$$\   $$$$$$\  $$\      $$\      $$$$$$$$\  $$$$$$\  $$$$$$$\
$$$\    $$$ |$$  __$$\ $$ |  $$ |$$  __$$\ $$  __$$\ $$ | $\  $$ |     \__$$  __|$$  __$$\ $$  __$$\
$$$$\  $$$$ |$$ |  $$ |$$ |  $$ |$$ /  \__|$$ /  \__|$$ |$$$\ $$ |        $$ |   \__/  $$ |$$ |  $$ |
$$\$$\$$ $$ |$$$$$$$\ |$$ |  $$ |\$$$$$$\  $$ |$$$$\ $$ $$ $$\$$ |$$$$$$\ $$ |    $$$$$$  |$$$$$$$  |
$$ \$$$  $$ |$$  __$$\ $$ |  $$ | \____$$\ $$ |\_$$ |$$$$  _$$$$ |\______|$$ |   $$  ____/ $$  __$$<
$$ |\$  /$$ |$$ |  $$ |$$ |  $$ |$$\   $$ |$$ |  $$ |$$$  / \$$$ |        $$ |   $$ |      $$ |  $$ |
$$ | \_/ $$ |$$$$$$$  |\$$$$$$  |\$$$$$$  |\$$$$$$  |$$  /   \$$ |        $$ |   $$$$$$$$\ $$ |  $$ |
\__|     \__|\_______/  \______/  \______/  \______/ \__/     \__|        \__|   \________|\__|  \__|
```

# MODBUS TCP to RTU gateway

[![ci](https://github.com/napilab/mbus-gw-t2r/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/napilab/mbus-gw-t2r/actions/workflows/ci.yml)

*[Русская версия: README_RU.md](README_RU.md)*

A yet another gateway for MODBUS TCP to RTU (Limited Edition especialy for LAB240 and NaPiLab Teams)

###	NaPi World
This project is developed and maintained by the NaPi Lab team
and is primarily tested on NaPi industrial single-board computers based on Rockchip SoCs.

####	NaPi Boards
If you are looking for a reliable hardware platform to run MODBUS transport sowftware in production,
check out the NaPi board lineup:

Welcome to NaPi Wolrd (https://github.com/napilab/napi-boards) for more information!

Right now is available:

- NAPI2 — RK3568J, RS-485 onboard, Armbian
- NAPI-C — RK3308, compact, industrial grade


###	Introduction
A easy-to-use TCP-to-RTU gateway for MODBUS protocol is supposed to be used as a tutorial (and not only) for:

 - a development of general programming skills
 - a programming skill esspecialy for I/O on  RS323 and RS-485 ports
 - basic checking of work of MODBUS-capable devices
 - build two-directionional gateways for TCP-to-RTU and RTU-to-TCP (not implemented yet)
 - transparently pass serial I/O over TCP (available: the RAW listener mode), and a console server for Cisco or VAX consoles with BREAK (the TELNET mode)

###	Main features & advantages
  - serves multiple MODBUS-capable devices on single RS-485 line
  - serves single RS-485 line on multiple TCP-ports
  - support of RS-232 and RS-485 specific signaling
  - single process with multithreaded architecture for high performance: a pool of network threads
    and one thread with its own queue per serial line (a slow or dead line delays only its own clients)
  - coordinating access between multiple TCP-clients is connected to single serial bus\device
  - robust error handling and recognizing of serial-line garbage and trouble-recovery tecnicks
  - optional control through an MQTT broker (V.01-06): the commands of `mbus-ctl` in JSON, for a whole fleet of gateways
  - the gateway runs on the ESP32 (WT32-ETH01) too: a separate project, `mbusgw-t2r-esp32`

####	What changed in V.01-06 (package 1.6.0)

  - **The request pool.** Before, every MODBUS TCP client had a thread of its own. Now a dispatcher thread, a pool
    of network worker threads (the `workers` setting, 1..64, default 2) and one thread with a queue for each serial line
    serve all the clients. The requests of one line run in turn (FIFO); a slow or dead line delays only its own clients;
    a client which disconnects while its request waits in the queue is dropped, and its `connlm` slot freed, without using the line and before its turn comes: the dispatcher sweeps the queues every 0.5 s, so an RST or a hangup is seen within half a second, a FIN once the request has waited 0.5 s in the queue (within about a second). RAW and TELNET sessions keep
    one thread each.
  - **The MQTT control channel** (the optional `mqtt` group of the settings): the commands of `mbus-ctl` as JSON over
    an MQTT broker. It needs libmosquitto (see *Installation*). `mbus-ctl` works as before.
  - New messages: `POOLSTART`, `POOLERR`, `MQTTSTART`, `MQTTCONN`, `MQTTDISC`, `MQTTERR`, `MQTTCMD`, `MQTTOFF`, `MQTTURI`.

###	When to choose mbusgw-t2r over mbusd

This project is an alternative to the well-known [mbusd](https://github.com/3cky/mbusd)
gateway --- for the case when a high efficiency at a lower resource consumption is the
point. Both translate MODBUS TCP to RTU; the differences which matter in practice:

  - **The serial line discipline.** The end-of-frame is detected by the honest t3.5 silence
    criteria with the specification-mandated inter-frame gap --- the RTU bus is driven at its
    physical maximum, no fixed per-request pauses are inserted.
  - **The waiting model.** All the waiting is `poll()`-driven with no timers ticking in the
    background: an idle gateway consumes practically zero CPU, which matters on a small
    industrial SBC running from a modest power budget.
  - **The diagnostics.** Every error is a coded, greppable log message with the concrete
    reason (the CRC values, the `errno`, the allowed range) --- the troubleshooting is a
    reading exercise, not a guessing one.
  - **The extras.** Several TCP ports per one line, several lines per one process, the
    built-in Time Stamp pseudo device, the RS-485 kernel direction control --- all in a
    ~100 KB binary that needs nothing beyond libc and libmosquitto (libc alone in a build without MQTT).

If mbusd already serves you well --- keep it. If you are squeezing the most out of a busy
RS-485 line on a small box, or you are tired of guessing why a request failed --- this
gateway is for you.

###	Reliability, footprint & performance

**No error slips through.** Every RTU frame coming from the line is validated before it is
believed: the CRC16 trailer is verified, the frame length is checked against the sane
[5..256] octets range, the end-of-frame is detected by the honest t3.5 silence criteria of
the MODBUS over Serial Line specification, and the answer is matched against the request by
the slave address and the function code. Wire-declared lengths are never trusted. Line
garbage --- even hundreds of octets of it --- is rejected with a clean MODBUS exception to
the TCP client, the line is flushed, and the very next request is served normally.

**No error is silent.** Every rejection produces a coded log message (`%T2R-E-CRC16ERR`,
`%T2R-E-NOANSWER`, ...) which names the reason: the received and the calculated CRC values,
the `errno` of a failed system call, the allowed range of a misconfigured parameter. The log
is designed to be grepped by the code and to make the troubleshooting a reading exercise,
not a guessing one --- see the User Guide, Chapter 7.

**Small footprint.** A single process; no runtime dependencies beyond libc and libmosquitto (the optional MQTT
channel; a build without MQTT needs libc only). The binary is
about 100 KB; the StarLet set and yaLIBCFG are linked statically. There are no busy loops
anywhere: all the waiting is `poll()`-driven, so an idle gateway consumes practically zero
CPU. A MODBUS TCP session has no thread of its own (V.01-06): a small pool of network threads
(`workers`, 2 by default) and one thread per serial line serve all the clients. A RAW or TELNET
session has one thread, released as soon as the client disconnects (no thread or memory leaks ---
verified by the bundled test bench and by the ASan/UBSan builds). This makes the gateway comfortable on the small industrial single-board
computers of the NaPi lineup (RK3308, RK3568J) --- and on anything larger.

**The line runs at its physical maximum.** The end-to-end latency is dominated by the serial
line itself; the TCP side adds microseconds (`TCP_NODELAY` is set, the answers are written
in one piece). Concurrent TCP clients are serialized per serial line by the queue of that line (first in,
first out), so the RTU bus is utilized back-to-back --- with the specification-mandated t3.5 inter-frame gap and
nothing more --- while every client still gets its answer in the order of arrival. Multiple
independent serial lines are served in parallel, each at its own full speed.




###	Who this project is for

Beyond its direct duty, this project is offered as a piece of readable engineering. It can be
recommended to students who are learning industrial programming: the whole thing is small
enough to be read end to end in an evening, yet it is a real production tool --- the serial line
disciplines, the poll() driven event loops, the ring buffers, the configuration validation, the
coded diagnostics and the graceful shutdown are all here, in their natural habitat rather than
in a textbook exercise.

It is also offered to the experienced programmers who have not yet forgotten the engineering
culture of the Digital Equipment Corporation universe: the module headers with the IDENT/REV
pair and the revision history, the condition codes checked on the low bit, the facility-coded
messages, the FAO-styled logging, the routines which return a status and deliver their values
through the output parameters. If that list reads like a homecoming rather than an oddity ---
this code was written for you.

### 	Installation

The gateway depends on two packages: **StarLet** (the UTILITY$ROUTINES set) and **yaLIBCFG** (the
parser and the checker of the settings file: libconfig syntax, Apache-2.0, the StarLet family; it
needs StarLet 1.7 or newer; the gateway itself needs **StarLet 1.9.2 or newer**: it parses the
`chars` and `bind` settings and the arguments of mbus-ctl by its `$SCAN_FAO` and checks the speed by
its 64-bit `$ISINRANGE`). Both are built from sources and installed as CMake packages
(`find_package`); nothing is taken from the distro, and both are linked statically.
The whole sequence from a bare system to a running gateway is:

####	Step 1. Install the build prerequisites

```
$ sudo apt install build-essential cmake git gzip
```
(on RPM-based distros: `sudo dnf install gcc make cmake git gzip`)

For the optional MQTT control channel (V.01-06) add the **libmosquitto** development package:
`sudo apt install libmosquitto-dev` (to run the gateway: `libmosquitto1`). Without it the gateway is
built without MQTT, see *Step 4*. Note: the ready-made packages of 1.6.0 (`.deb`, `.rpm`, OpenWrt) are built
**with** MQTT and need libmosquitto at run time (see *Installation*, the packages: `libmosquitto1` for the `.deb`,
`libmosquitto.so.1` for the `.rpm`, `libmosquitto-nossl` or `libmosquitto-ssl` for OpenWrt); to build from the sources with MQTT, install `libmosquitto-dev`.

####	Step 2. Install the StarLet package

```
$ git clone https://gitlab.com/SysMan-One/utility_routines
$ cd utility_routines
$ mkdir build && cd build
$ cmake ../ -DCMAKE_BUILD_TYPE=Release
$ make -s
$ sudo cmake --install .
```

The package is put under `/usr/local`: the `libstarlet` library, the public headers and the
CMake package configuration (`find_package(StarLet)` becomes available). To install to another
prefix use `sudo cmake --install . --prefix /opt/starlet` and then pass
`-DCMAKE_PREFIX_PATH=/opt/starlet` to the cmake of yaLIBCFG at the Step 3 and to the gateway's cmake
at the Step 4. StarLet 1.9.2 or newer is needed.

####	Step 3. Install the yaLIBCFG package

```
$ git clone --depth 1 --branch X.01-04 https://github.com/SysMan-One/yaLIBCFG.git
$ cmake -S yaLIBCFG -B yaLIBCFG/build -DCMAKE_BUILD_TYPE=Release \
	-DYALIBCFG_M_HELPLIB=OFF -DYALIBCFG_M_EXAMPLES=OFF -DYALIBCFG_M_TESTS=OFF
$ cmake --build yaLIBCFG/build
$ sudo cmake --install yaLIBCFG/build
```

This is yaLIBCFG, release X.01-04 (https://github.com/SysMan-One/yaLIBCFG). If StarLet is not in
the default prefix, add `-DCMAKE_PREFIX_PATH=<StarLet prefix>` to the first cmake.

####	Step 4. Build the gateway

```
$ git clone <URL of repo>
$ cd mbus-gw-t2r
$ mkdir build && cd build
$ cmake ../ -DCMAKE_BUILD_TYPE=Release
$ make -s
```

If StarLet and yaLIBCFG are not in the default prefix, name them:
`cmake ../ -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="<starlet>;<yalibcfg>"`.

Build types: `Release` (production), `Debug` (symbols, tracing), `Asan` (address/UB sanitizers
for the development).

The MQTT control channel is chosen by `-DT2R_MQTT=AUTO|ON|OFF`: `AUTO` (default) builds it in when
libmosquitto (`mosquitto.h`) is found, `ON` requires it (CMake stops if it is not found), `OFF` leaves it out.
A gateway built without MQTT still **checks** the `mqtt` group of the settings (an `mqtt` group without `uri` refuses the
whole file), then ignores it and says `%T2R-W-MQTTOFF`.

####	Building against musl (OpenWrt, Alpine, embedded rootfs)

The gateway builds and runs against the **musl** C library as well --- this is the usual case
for OpenWrt and Alpine based images on the industrial boards. A toolchain file is bundled:

```
$ cmake ../ -DCMAKE_TOOLCHAIN_FILE=../cmake/musl.cmake -DCMAKE_BUILD_TYPE=Release \
	-DCMAKE_PREFIX_PATH=<musl prefix>
$ make -s
```

The dependencies (StarLet and yaLIBCFG) have to be built for musl too and installed into that
prefix.

One musl specific detail, handled by the toolchain file: musl ships its own headers but not the
kernel ones (`linux/serial.h`, `asm/ioctls.h`), so the kernel header directories are appended
with `-idirafter` --- this way the musl headers always win and `/usr/include` is consulted only
for what musl does not provide. A plain `-I` would poison the build with the glibc headers.

####	Step 4. Install the gateway

```
$ sudo make install
```

What goes where:

| What | Where |
|------|-------|
| `mbusgw-t2r` binary and the `mbus-ctl` utility | `/usr/local/sbin/` |
| Configuration files | `/usr/local/etc/mbusgw-t2r/` |
| Docs and reference copies of the configs | `/usr/local/share/doc/mbusgw-t2r/` |

The configuration files are installed **only when they are absent**: a repeated `make install`
(an upgrade) never overwrites the has been tuned working configuration - such files are reported
as `Keeping the existing ...`.

The default prefix is `/usr/local`. To install elsewhere, pass
`-DCMAKE_INSTALL_PREFIX=<prefix>` when configuring the build. The systemd unit
(the copy in the docs, and the installed one with `-DT2R_SYSTEMD_UNIT=ON`) carries the paths of
the prefix given.

**USB-to-serial adapters FTDI** (FT232/FT2232/FT4232): install the udev rule which sets their
`latency_timer` to 1 msec --- the answers get faster and are never cut:
`sudo cp /usr/local/share/doc/mbusgw-t2r/99-ftdi-latency.rules /etc/udev/rules.d/` (the details
are in the rule file and in the User Guide, *Troubleshooting*).

**NaPi boards with the Rockchip GMAC Ethernet** (the `stmmac` driver; found on NAPI-C, other boards with this
driver may be affected): the TCP checksum the network card computes on transmit is now and then wrong, and a TCP
connection then stalls for seconds or for good. The udev rule `98-napi-gmac-txcsum.rules` makes the kernel compute
it instead; the rule runs `ethtool`, which has to be installed (the `.deb` only recommends it). The `.deb` and `.rpm`
install the rule themselves (as `/usr/lib/udev/rules.d/98-mbusgw-t2r-gmac-txcsum.rules`, applied at once on such a board); after `make install`:
`sudo cp /usr/local/share/doc/mbusgw-t2r/98-napi-gmac-txcsum.rules /etc/udev/rules.d/` and reboot (the details are in
the rule file and in the User Guide, *Troubleshooting*).

####	Step 5. Tune the configuration and run

```
$ sudo vi /usr/local/etc/mbusgw-t2r/modbus-t2r_settings.conf
$ /usr/local/sbin/mbusgw-t2r /settings=/usr/local/etc/mbusgw-t2r/modbus-t2r_settings.conf
```

See the *Run & Configuration rules* section below for the settings file format.

####	Uninstallation

```
$ cd mbus-gw-t2r/build
$ sudo make uninstall
```

Everything which has been put by `make install` is removed, except the configuration files
under `/usr/local/etc/mbusgw-t2r/` - the tuned working configuration survives.

####	Ready-made packages (GitHub Releases)

A release is tagged with the `__IDENT__` of the head module itself, with no "v" (say,
`V.01-01ECO02`); the package version follows from it (`V.01-01ECO02` -> `1.1.2`). The tags
`v0.13.x` and `V01.01.0` are the earlier releases and keep their names.

Every release tag on GitHub (`v0.13.5` and later) gets `.deb` packages for amd64 and arm64 at
https://github.com/napilab/mbus-gw-t2r/releases. They are built on Debian 12 and need glibc 2.34
or newer only (tested on Debian 12, Debian 13 and Ubuntu 24.04); StarLet and yaLIBCFG are linked
statically. The package depends on `libmosquitto1` (the MQTT channel); on Debian and Ubuntu `apt` installs it together with the package. Current packages put the binaries in `/usr/sbin/`, settings in `/etc/mbusgw-t2r/`,
documentation in `/usr/share/doc/mbusgw-t2r/`, and installs the systemd unit
`mbusgw-t2r.service`, which is installed **disabled** - tune the settings first:

```
$ sudo apt install ./mbusgw-t2r_1.6.0-1_arm64.deb
$ sudo nano /etc/mbusgw-t2r/modbus-t2r_settings.conf
$ sudo systemctl enable --now mbusgw-t2r
```

The configuration files are conffiles: an upgrade keeps the tuned ones. Configuration from
older packages under `/opt/mbusgw-t2r/etc/` is not migrated; copy it to `/etc/mbusgw-t2r/`
and check it before starting the service. Before upgrading an older package run
`sudo systemctl disable --now mbusgw-t2r`, so that it is not started with the new default settings
(an upgrade starts an enabled service even when it is stopped). The workflow is
`.github/workflows/release.yml`; locally the same package is made by
`cmake ../ -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DT2R_SYSTEMD_UNIT=ON && make -s && cpack -G DEB`.
The service is handled as `dh_installsystemd` does it: an upgrade restarts the service when it is
enabled or running (`deb-systemd-invoke`, `policy-rc.d` is respected), `apt remove` stops it but
keeps it enabled together with the settings (a later install starts it again), `apt purge` removes
the settings and the links of `systemctl enable`. A failure to start or stop the service is told,
it never breaks the installation or the removal: see `systemctl status mbusgw-t2r`.

The `.deb` for **mipsel** and **mips64el** (`v0.13.6` and later) is a cross build for Debian 12
(Debian 13 has no MIPS ports); it is installed the same way. The same holds for the `.deb` for
**armhf** and **mips** (big endian) of the releases after the one with the `.rpm` packages below;
Debian 12 has no `mips` any more, so that `.deb` is not for a Debian install but for an embedded
rootfs with glibc 2.34 or newer. It is only started under qemu-user before the release. There is no Debian package system on such a rootfs: provide `libmosquitto.so.1` by hand.

The `.rpm` packages (RHEL/Rocky 9, Fedora, openSUSE and the like; glibc 2.34 or newer) are
attached to the releases made after this text was written: `x86_64`, `aarch64`, `armv7hl`, `mips`,
`mipsel` and `mips64el`. The layout is the same as of the `.deb`; the configuration files are
`%config(noreplace)`, the unit is installed disabled. The package needs `libmosquitto.so.1`: on Fedora it is the package `mosquitto`; on Rocky and Alma 9 run `sudo dnf install epel-release` first and take `mosquitto` from EPEL; on RHEL 9 enable CodeReady Builder and install `epel-release` from the EPEL site (see the EPEL documentation); on openSUSE the library package is `libmosquitto1`. Install it before the package:

```
$ sudo dnf install ./mbusgw-t2r-1.6.0-1.x86_64.rpm
$ sudo nano /etc/mbusgw-t2r/modbus-t2r_settings.conf
$ sudo systemctl enable --now mbusgw-t2r
```

`x86_64` and `aarch64` are installed and started on Fedora and Rocky Linux 9 before the release.
Locally: `cmake ../ -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DT2R_SYSTEMD_UNIT=ON && make -s && cpack -G RPM`
(needs `rpmbuild`; for a cross build give `-DT2R_RPM_ARCH=<rpm architecture>`).

####	OpenWrt packages (GitHub Releases)

From `v0.13.6` on, a release also has OpenWrt packages for `mips_24kc` (ath79 and the other
big-endian MIPS boards), `mipsel_24kc` (ramips: MT7621, MT7628/MT7688), `aarch64_cortex-a53`,
`arm_cortex-a7`, `arm_cortex-a7_neon-vfpv4` (ipq40xx, sunxi) and `x86_64`: an `.ipk` for
OpenWrt 24.10 and an `.apk` for OpenWrt 25.12. Your board's package architecture is the
`DISTRIB_ARCH` line of `/etc/openwrt_release`. StarLet and yaLIBCFG are linked statically; the
package needs the library `libmosquitto`, a name provided by `libmosquitto-nossl` and `libmosquitto-ssl`; `apk` does not choose between them, so install one of them first (the router needs a network for it), then the package:

```
# opkg update && opkg install libmosquitto-nossl			# OpenWrt 24.10
# apk update && apk add libmosquitto-nossl			# OpenWrt 25.12
# opkg install ./mbusgw-t2r_1.6.0-*_mipsel_24kc.ipk			# OpenWrt 24.10
# apk add --allow-untrusted ./mbusgw-t2r_1.6.0-*_mipsel_24kc.apk	# OpenWrt 25.12
```

The package puts the gateway to `/usr/sbin/mbusgw-t2r`, the configuration to `/etc/mbusgw-t2r/`
and the procd service `/etc/init.d/mbusgw-t2r`. The service is **disabled** until you tune the
settings and switch it on; its messages go to the system log:

```
# vi /etc/mbusgw-t2r/modbus-t2r_settings.conf
# uci set mbusgw-t2r.main.enabled=1 && uci commit mbusgw-t2r
# /etc/init.d/mbusgw-t2r start
# logread -e mbusgw-t2r
```

The packages are built by the official OpenWrt SDK from the feed `openwrt/` of this repository
(`mbusgw-t2r` and the build-only `starlet` (StarLet 1.9.4) and `yalibcfg`); the packages of `x86_64` and `mips_24kc` are installed
and started in the OpenWrt images before the release. To build them by your own SDK:
`echo "src-link mbusgw <this tree>/openwrt" >> feeds.conf`,
`./scripts/feeds update mbusgw && ./scripts/feeds install mbusgw-t2r`,
`make package/mbusgw-t2r/compile`.

####	Checking a download

A release made after 10-NOV-2026 carries `SHA256SUMS.minisig`, a
[minisign](https://jedisct1.github.io/minisign/) signature of `SHA256SUMS`: one signature for
every package and the sources tarball of the release. The public key is in `minisign.pub` of
this repository:

    RWQl4NAqFsHKkNoHkS52WSZSk+2kb+e58DWYpoi/jVFa6TqOTAm3Ph14

Put the files you took next to `SHA256SUMS` and `SHA256SUMS.minisig`, then:

    minisign -Vm SHA256SUMS -P RWQl4NAqFsHKkNoHkS52WSZSk+2kb+e58DWYpoi/jVFa6TqOTAm3Ph14
    sha256sum -c --ignore-missing SHA256SUMS

The first must say `Signature and comment signature verified`, the second `OK` for every file.
Anything else - the file is not the one released: do not install it. The earlier releases have
`SHA256SUMS` only.

####	Automatic tests (GitHub Actions)

The workflow `.github/workflows/ci.yml` (the badge at the top) builds StarLet, yaLIBCFG and the gateway on
amd64 and arm64 (Ubuntu 24.04) and on amd64 in a Debian 13 container on every push and pull request and runs the tests that need no hardware:
`tests/issues_test.py all` and `tests/ctl_test.py` (a pty pair and a fake RTU slave).

####	Automatic build (GitLab CI)

The file `.gitlab-ci.yml` builds the gateway on every push to the GitLab repository. It does the
same steps as above, in the `gcc` Docker image:

1. installs `cmake`;
2. clones StarLet from `https://gitlab.com/SysMan-One/utility_routines.git`, builds it and installs it
   into `/usr/local` (the variable `STARLET_REPO` holds the address - change it to use a mirror);
3. clones yaLIBCFG from its release tag (`YALIBCFG_TAG`, `X.01-04`), builds it and installs it;
4. builds the gateway in the `build/` directory (Debug).

The job only checks that the code compiles: it does not install the gateway and does not keep the
binary. If the job fails at the StarLet step, check that the StarLet repository can be reached from
the runner.

### 	User Guide

A detailed, beginner-level guide --- configuration walk-through, running, the Time Stamp
pseudo device, troubleshooting by the message codes --- is available in two languages:

- English: [docs/UserGuide_EN.md](docs/UserGuide_EN.md) (a printable DEC-styled PDF: [docs/UserGuide_EN.pdf](docs/UserGuide_EN.pdf))
- Russian: [docs/UserGuide_RU.md](docs/UserGuide_RU.md) (a printable DEC-styled PDF: [docs/UserGuide_RU.pdf](docs/UserGuide_RU.pdf))

The PDFs are generated by `docs/make_userguide_pdf.py` (the reportlab set, the DejaVu fonts).

After `make install` both are also in `/usr/local/share/doc/mbusgw-t2r/`.

### 	Run & Configuration rules

####	Quick start

##### General CLI format to start gateway
```
./build/mbusgw-t2r <CLI options> --settings=<network-n-serials-settings.fil>
```

##### Example:

```
./build/mbusgw-t2r --trace --settings=modbus-t2r-settins.conf
```

##### CLI options

| Option		|  Description
| ------		| ------------------------------------------------------------
| trace			| Enable extensible diagnostic output. Useful for for debug and troubleshouting purpose.
| logfile=\<fpsec\>	| Set a file name to accept logging output
| logsize=\<number\>	| Limit size of log file.
| settings=\<fspec\>	| Provide a rin-time configuration for network stuff and serial devices
| control=\<path\>	| The control socket for `mbus-ctl` (default `/var/run/mbusgw-t2r.sock`); `NONE` switches the control channel off
| check			| Check the settings file and exit: the exit status is 0 when it is good (`%T2R-S-CHECKOK`)


##### Settings options
Check an example of settings file for reference of parameters and rules of configurations, or
the User Guide (chapter 3) --- every key is described there with its allowed range.

The `listeners` section --- one record per TCP port:

| Key | Required | Meaning | Values |
|-----|----------|---------|--------|
| `bind` | yes | The protocol, the address and the port to listen on | `"TCP:0.0.0.0:502"` (UDP is not supported) |
| `target` | yes | The serial device (from the `serials` section) to forward the requests to | `"/dev/ttyUSB0"` |
| `connlm` | no | How many TCP clients may be connected to this port **at the same time**; one more is disconnected at once (`%T2R-W-CONNLIMIT`) | 1..512, default 32 |
| `idletmo` | no | A client which sends nothing for this many **seconds** is disconnected (`%T2R-W-IDLETMO`); a client which polls rarely just reconnects | 1..86400, default 60 |
| `mode` | no | `"MODBUS"` --- the MODBUS TCP to RTU gateway; `"RAW"` --- a transparent octet stream (see *RAW (transparent) mode* below); `"TELNET"` --- RAW inside the Telnet protocol, for `telnet` to a console, with BREAK (see *TELNET mode* below). Not case-sensitive; any other value is an error | `"MODBUS"` (default), `"RAW"`, `"TELNET"` |
| `takeover` | no | **RAW and TELNET only.** `1`: a new client kicks the current one out (`%T2R-W-RAWKICK`); `0`: a new client is rejected while one is connected (`%T2R-W-RAWBUSY`). In the MODBUS mode the key is an error | 0..1, default 1 |
| `iotmo` | no | Reserved, not used yet | |

An out of range `connlm`/`idletmo` is a warning (`%CFG-W-RANGE`): the default is taken. Since V.01-03 the whole settings file is
checked by a schema **before anything is applied**: the problems are printed at once, each with the
setting path, the file, the line and the column, then, if there are errors, `%T2R-E-CFGREJECT` and the gateway does not
start (`/check` exits with a failure; `RESTART GATEWAY` of `mbus-ctl` is refused and the gateway goes on
as it is). Before V.01-03 a wrong record was skipped with a message and the gateway went on with
the rest: **this has changed**. A setting the gateway does not know is an error, two `serials` with the
same `device` are an error, at most 128 `serials` and 128 `listeners` are allowed, and a `target` which
is not a `device` of `serials` refuses the file. The shipped sample `modbus-t2r_settings.conf` has its two
listeners of `/dev/ttyS1` and `/dev/ttyS0` commented out for this reason. The messages are
explained in the User Guide, 7.2; the full list of the `CFG` messages is in the yaLIBCFG manual (Appendix A).
Since V.01-04 a bad value of a setting which has a default (`chars` part by part, `flow`, `iotmo`, `lategd`, `connlm`, `idletmo`, ...) is only a warning (`%CFG-W-...`, `%T2R-W-CFGDEFAULTS`): the gateway starts with the default, so watch for these lines in the log and run `/check` after editing the file. A setting with no sensible default (`device`, `bind`, `target`, `mode`, an unknown or a missing required setting, a duplicate) still refuses the file.
In the RAW and TELNET modes `connlm` may only be 1 and the default `idletmo` is 86400 (not 60).
Every RAW or TELNET client takes one thread: mind the `TasksMax` limit of the
systemd unit (see *Troubleshooting*, `SESSFAIL`, in the User Guide). A MODBUS client takes no thread.

The top level of the settings file has two more optional settings (V.01-06):

| Key | Meaning | Values |
|-----|---------|--------|
| `workers` | The network threads of the request pool (the MODBUS clients); every serial line of a MODBUS listener has a thread and a queue of its own on top. Out of range --- a warning, the default is taken | 1..64, default 2 |
| `mqtt` | A group: the MQTT control channel, see below. No group --- no MQTT | |

The `mqtt` group:

| Key | Required | Meaning | Values |
|-----|----------|---------|--------|
| `uri` | yes | The broker. The Linux build has no TLS: `mqtts://` is refused (`%T2R-E-MQTTURI`) | `"mqtt://host[:port]"`, port default 1883 |
| `id` | no | The name of this gateway in the topics and the MQTT client id; must differ for every gateway | 1..64 characters, default: the host name |
| `prefix` | no | The first part of the topics. `prefix` and `id` may not contain `/`, `+`, `#` | 1..64 characters, default `t2r` |
| `user`, `password` | no | The login for the broker (the password is in clear text in the file: `chmod 600`) | |
| `keepalive` | no | The MQTT keepalive, seconds | 5..3600, default 30 |
| `status` | no | Seconds between the publications of `SHOW GATEWAY` to `<prefix>/<id>/state`; 0 --- never | 0..86400, default 60 |

```
workers = 2;
mqtt = { uri = "mqtt://192.168.1.5"; id = "gw1"; prefix = "t2r"; status = 60; };
```

```
listeners = (
	{bind = "TCP:0.0.0.0:502"; target = "/dev/ttyUSB0"; connlm = 16; idletmo = 60;}
);
```

##### RAW (transparent) mode
With `mode = "RAW"` the listener does not speak MODBUS at all: it relays the octets **as they are**
between one TCP client and the serial line, in both directions. It is a virtual COM port over
TCP: a program on a Windows PC (through a virtual COM port driver which carries the octets over
TCP) sees the remote serial port as a local one. It works for **any** serial protocol, not only MODBUS.

```
listeners = (
	{bind = "TCP:0.0.0.0:4001"; mode = "RAW"; target = "/dev/ttyUSB1";}
);
serials = (
	{device = "/dev/ttyUSB1"; chars = "19200, 8, E, 1"; flow = "NONE"; iotmo = 1000;}
);
```

Limits and rules:

 - One client at a time (`connlm` may only be 1). By default a new client **takes over**: the old
   connection is shut down (`RAWKICK`). With `takeover = 0` the new client is rejected (`RAWBUSY`).
 - The serial line of a RAW listener cannot be used by any other listener, MODBUS or RAW
   (an error). MODBUS listeners may still share a line among themselves.
 - The speed, the parity and the stop bits come from the `serials` record of the gateway. Whatever
   the remote program sets on its virtual COM port is **not** transported.
 - The default `idletmo` is 86400 seconds. A client which has died silently (a crash, a cut
   cable) is dropped by the TCP keepalive in about 1 minute (30 s idle + 3 probes x 10 s).
 - The Time Stamp pseudo device (`ts_*`) is not used in the RAW mode.

**A Linux program as the client.** The pseudo-serial driver `serial2net` (NaPi Lab, X.00-08ECO1 and
newer) creates `/dev/ser2net00`, `/dev/ser2net01` and so on and carries everything written there to a TCP peer as it is.
Point the peer to a RAW listener (`p_ser2net_peer="127.0.0.1:4001"`), and any program which wants a
serial device (`mbpoll -m rtu`, `minicom`, `pyserial`) works with the remote line as with a local
port. The speed is still taken from the `serials` record of the gateway. Tested: 1 MiB each way in
blocks with CRC32 (no loss), four ports at once with `mbpoll`, 115200.

A BREAK is a state of the line, not an octet: a RAW stream cannot carry it. Use a TELNET listener or
`mbus-ctl SEND BREAK` (below) for a device which needs one.

##### TELNET mode (consoles of Cisco, VAX and other equipment)
With `mode = "TELNET"` the listener is a RAW one inside the Telnet protocol (RFC 854): every RAW rule
above holds, the gateway offers ECHO (the device echoes), SGA and BINARY, `0xFF` is doubled both
ways, and an `IAC BRK` of the client (`Ctrl-]` then `send brk` in `telnet`) becomes a BREAK of the
line (300 ms, `%T2R-I-BRKSENT`) after the data typed before it has left the line. This turns a
machine with a few USB adapters into a console server: the console port of a Cisco router or switch,
the console of a VAX or an Alpha (OPA0:), of any server or modem goes to a listener of its own and
is opened from anywhere in the network by `telnet gateway 4001`, BREAK included (the Cisco password
recovery, a halt of a VAX from its console when its Halt/Break enable switch allows it). One gateway
serves up to 128 serial ports, there can be any number of gateways. A console usually wants
`chars = "9600, 8, N, 1"` and `flow = "NONE"`.

```
listeners = (
	{bind = "TCP:0.0.0.0:4001"; mode = "TELNET"; target = "/dev/ttyUSB1";}
);
serials = (
	{device = "/dev/ttyUSB1"; chars = "9600, 8, N, 1"; flow = "NONE";}
);
```

 - The adapter must support BREAK (FTDI, CP210x, PL2303 do): a driver which does not (a pty) does
   nothing and the kernel tells no error, `BRKSENT` is logged anyway.
 - The output queued before the BREAK must leave the line in 2 s: a line held by CTS or an XOFF gets
   no BREAK (`%T2R-W-BRKNODRAIN`).
 - A "COM over TCP" program or `nc` does not speak Telnet: give it a RAW listener.
 - The Telnet framing and the order of the data around a BREAK are tested on a pty; real Cisco and
   VAX consoles have not been tried with the gateway.

Since X.00-14 the serial input is binary-clean in **all** modes (no CR/NL translation, no 8th bit
stripping): before, an octet 0x0D could arrive as 0x0A on a port with the default settings.

### 	Monitoring and control: mbus-ctl

`mbus-ctl` is a small utility installed next to the gateway. It asks a **running** gateway what it
is doing and gives it a few orders. It talks to the gateway over a local socket file
(`/var/run/mbusgw-t2r.sock` by default, the `/CONTROL=` option of the gateway): nothing is opened to
the network. Who may use it is decided by the rights of the socket file: `0660`, the owner and the
group of the gateway (so `sudo mbus-ctl ...` for a gateway run by the system).

| Command | What it does |
|---------|--------------|
| `mbus-ctl SHOW CONNECTIONS [/CONTINUOUS[=<sec>]]` | The TCP clients per listener: the address, the connect time, the requests, answers, errors and octets |
| `mbus-ctl SHOW LINES` (or `SERIALS`) | The serial lines: the device, the chars, the timeouts, OPEN/ABSENT, how many clients use it |
| `mbus-ctl SHOW GATEWAY` (or `GW`) | The revision, the PID, the uptime, the settings file, the listeners and their counters |
| `mbus-ctl RESET CONNECTIONS <id \| a.b.c.d \| a.b.c.d:port>` | Disconnect TCP client(s); the id is the `Id` column of SHOW CONNECTIONS |
| `mbus-ctl RESET CONNECTIONS /ALL` | Disconnect all the TCP clients |
| `mbus-ctl RESTART GATEWAY [/WAIT=<sec> \| /NOWAIT]` | Check the settings file, then restart the gateway (it re-reads the settings, opens the listeners and the lines anew) |
| `mbus-ctl SEND BREAK <device \| line> [/DURATION=<msec>]` | A BREAK to a serial line, 300 ms by default (100..5000, rounded up to 100 ms): the last part of the device name (`ttyUSB1`; a full one in double quotes - a word starting with `/` is a qualifier) or the line number of SHOW LINES. A RAW/TELNET session of the line sends it between its portions and goes on; a MODBUS exchange holding the line is waited for up to 3 s |
| `mbus-ctl HELP` | The list of the commands |

Every command takes `/SOCKET=<path>` (or `--socket=<path>`) for a gateway with another `/CONTROL=`.
The words may be shortened: `sho conn /cont`, `sho gw`, `sho ser`, `reset conn 7`,
`restart gw`, `send br 0`. `/CONTINUOUS` redraws the screen every 2 seconds (or `<sec>`) until `Ctrl-C`, and it
waits for the gateway while it is not there (a restart).

```
$ sudo mbus-ctl sho conn			# the .deb, the .rpm: /usr/sbin/mbus-ctl; 'make install': /usr/local/sbin/mbus-ctl
Connections of the MODBUS gateway at 07-NOV-2026 00:07:44

Listener #0  127.0.0.1:45459  MODBUS -> /dev/ttyUSB0  UP, 2 of 8 connection(s), accepted 2, rejected 0
      Id   Sd  Client                 Connected             Duration    Requests   Answers  Errors    Bytes in   Bytes out
       1    8  127.0.0.1:44770        07-NOV-2026 00:07:44  00:00:00           7         7       0          84          91
       2    9  127.0.0.1:44772        07-NOV-2026 00:07:44  00:00:00           3         3       0          36          33

Listener #1  127.0.0.1:39779  RAW -> /dev/ttyUSB1  UP, 1 of 1 connection(s), accepted 1, rejected 0
      Id   Sd  Client                 Connected             Duration    Requests   Answers  Errors     To line   From line
       3   10  127.0.0.1:57778        07-NOV-2026 00:07:44  00:00:00           -         -       -           5           5

Total: 3 connection(s)
```

`Sd` is the `[#n]` of the log lines of that client. `Errors` counts the answers with a MODBUS
exception and the requests which broke the connection.

**RESTART GATEWAY** is safe against a typo: first the gateway runs `mbusgw-t2r /settings=<file> /check`
(a separate process, the running gateway is not touched); if the file is bad, the restart is refused,
`mbus-ctl` shows the error lines and the gateway goes on as it is (`%T2R-E-CTLCHKFAIL`). If the file
is good, the gateway answers, lets the clients go (up to 10 s), closes the listeners and the lines
and starts **itself** again with the same command line - the same PID, so systemd and procd do not
even notice. The clients just reconnect. `mbus-ctl` waits until the gateway answers again
(`%T2R-S-CTLBACK`). `systemctl reload mbusgw-t2r` does the same. The restart runs the program file
which is running now: after a package upgrade restart the service instead (the .deb does it itself).

The control channel speaks a small binary protocol, the StarLet AVProto TLV - there is no text form
of it, the gateway does not answer a text line. One request per connection: the client sends one
PDU, the gateway sends one PDU back and closes the connection:

```
PDU     = HEADER TLV TLV ...
HEADER  = magic[8] "MBUSCTL"  u_len  u_csr  u_seq          20 octets, numbers in network byte order
TLV     = [type:4 | tag:12]   len    value                 WORD/LONGWORD/QWORD numbers, BBLOCK texts

request:  u_csr = the command: 1 SHOW GATEWAY, 2 SHOW LINES, 3 SHOW CONNECTIONS,
                  4 RESET CONNECTIONS (ALL | ID | ADDR [PORT]), 5 RESTART GATEWAY,
                  6 SEND BREAK (DEVICE | LINE [BRKMSEC]; the answer: DEVICE BRKMSEC RELAY)
answer:   u_csr = the status (the low bit set - success), the same u_seq, the records:
          REC=LISTENER LSN ADDR PORT MODE TARGET STATE CONNLM IDLETMO SESSIONS ACCEPTED REJECTED
          REC=CONN     ID SD LSN MODE ADDR PORT SINCE RESET NREQ NANS NERR NRX NTX
          ...          REASON - why a request has failed
```

The command codes and the tags are in `src/t2r_ctlproto.h`, `mbus-ctl` (`src/mbus_ctl.c`) is the
client; `tests/ctl_test.py` talks to the gateway from Python with `struct` - a short example of
another client.

The requests: `SHOW GATEWAY`, `SHOW LINES`, `SHOW CONNECTIONS`, `RESET CONNECTIONS <id|addr|addr:port|ALL>`,
`RESTART GATEWAY`, `SEND BREAK <device|line>`, `HELP` (full words, any case). Several gateways on one host: give each its own
`/CONTROL=<path>`; a second gateway on a busy path works without the control channel
(`%T2R-W-CTLBUSY`) and never takes the socket of the first one.

####	Control through MQTT (V.01-06)

With the `mqtt` group in the settings (and the gateway built with libmosquitto) the same commands work through an MQTT
broker, as JSON, for one gateway or for a whole fleet. The local `mbus-ctl` works as before; both run the same commands.

Topics (`<prefix>` and `<id>` are from the settings; defaults `t2r` and the host name):

  - `<prefix>/<id>/cmd` and `<prefix>/all/cmd` (all gateways of the prefix) --- the commands, subscribed by the gateway;
  - `<prefix>/<id>/reply` --- the answer;
  - `<prefix>/<id>/status` --- retained `{"state":"online"}`; `{"state":"offline"}` is the will: the broker publishes it when the gateway dies;
  - `<prefix>/<id>/state` --- retained `SHOW GATEWAY`, every `status` seconds.

A command is a flat JSON object of at most 1024 octets: `cmd` is a command of `mbus-ctl` (any case, `_` for a space),
`req` is any text, which the answer repeats, the other keys are the arguments: `id`, `addr` (`"a.b.c.d"`), `port`,
`all`, `line`, `device`, `brkmsec`. The answer: `req`, `cmd`, `sts`, `ok`, `records` (each has `rec`: `gateway`, `listener`,
`line`, `connection`, `reset`, `check`, `result`), and `count`, `cut`, `reason` when there are.

The arguments by command: `reset connections` takes one of `all`, `id`, `addr` (with `port`); `send break` takes `device` or `line`, and `brkmsec` (100..5000 ms,
default 300); the other commands take none. All the topics are QoS 1; `status` and `state` are retained. Every key, the fields of every record
and the value codes (`mode`, `state`, `parity`) are in the User Guide, 4.4, *The attributes of the MQTT commands and answers*.

```
$ mosquitto_sub -h broker -t 't2r/gw1/reply' -v &
$ mosquitto_pub -h broker -t t2r/gw1/cmd \
    -m '{"cmd":"show gateway","req":"1"}'
$ mosquitto_pub -h broker -t t2r/gw1/cmd \
    -m '{"cmd":"show connections","req":"2"}'
$ mosquitto_pub -h broker -t t2r/gw1/cmd \
    -m '{"cmd":"reset connections","req":"3","id":5}'
$ mosquitto_pub -h broker -t t2r/gw1/cmd \
    -m '{"cmd":"send break","req":"4","line":0,"brkmsec":300}'
# every gateway answers to its own reply topic
$ mosquitto_pub -h broker -t t2r/all/cmd \
    -m '{"cmd":"show_lines","req":"fleet1"}'
# who is online
$ mosquitto_sub -h broker -t 't2r/+/status' -v
```

While the broker is unreachable the gateway does not queue the state publications: they are skipped until it is connected again.

`RESTART GATEWAY` works too: the settings file is checked first; a bad file gives an answer with `"ok":false` and `check`
records and nothing restarts; with a good file the answer is sent and then the gateway restarts. Mind the security: the connection is not encrypted (no TLS in the
Linux build), and anyone who can publish to a `cmd` topic can reset clients and restart the gateway: set a password and ACLs
on the broker. More in the User Guide, 3.6 and 4.4. (The gateway also runs on the ESP32 board WT32-ETH01: the project
`mbusgw-t2r-esp32`.)

## Coding style

The source follows one coding style, and a patch is expected to follow it too:

 - **Layout:** Whitesmiths braces (a brace on its own line, indented together with the body; the
   braces of a routine body are not indented). Only tabs (8 columns), no spaces. Lines up to 192 columns.
 - **Prefixes:** `g_` global, `l_` local, `s_` static (routines too), `a_` routine arguments, `m_` bit
   masks, `v_` bit fields. Variables are declared at the top of the block, grouped by type
   (`stdint.h` types).
 - **Names:** `$` separates the words of macros and constants (`T2R$K_BAUD_MAX`, `T2R$K_SETTLE_MSEC`).
   A structure is declared with the `_t` tag suffix.
 - **Every file** starts with `__MODULE__`, `__IDENT__` and `__REV__` (`X.00-14ECO02` is
   `00.14.02`), then a header: the facility, the abstract, the modification history, and
   for every routine the inputs, outputs, implicit inputs and outputs, and the return value.
 - **Messages** go only through the message macros of the StarLet library (`$LOG_FAO`,
   `$PUTMSG_FAO` and the project wrapper over them) with the codes of the message catalogue, never
   through `printf`, `perror` or `syslog`. A routine returns a status (the low bit is the success),
   results go back through output parameters, and a failed C library call logs `errno`.
   The tests and the text of `/HELP` are exempt.
 - **Documentation** is written in two languages, Russian and English, for a beginner, with a
   troubleshooting row for every message code.

## Authors and acknowledgment
Developer: Ruslan (AKA : The BadAss SysMan) Laishev
VAX/VMS bigot,
BMF.

## License
Apache License 2.0, see [LICENSE](LICENSE) and [NOTICE](NOTICE).
