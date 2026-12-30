#define	__MODULE__	"T2R-TTY"
#define	__IDENT__	"V.01-06"
#define	__REV__		"01.06.00"

/*
**++
**
**  FACILITY: A yet another TCP to RTU gateway for MODBUS
**
**  ENVIRONMENT: Linux
**
**
**  DESCRIPTION: This module covers TTY related functionality. Serial line open and initialization, read\write and timeout processing.
**	Send MODBUS PDU to serial port and read with CRC checking.
**
**  AUTHORS: StarLet Squad and Ruslan R. Laishev (AKA: BadAss sysman)
**
**  SPDX-License-Identifier: Apache-2.0
**
**  CREATION DATE:  26-SEP-2025
**
**  MODIFICATION HISTORY:
**
**	25-AUG-2026	RRL	X.00-04 / REV: 00.04.00 - Audit fixes:
**				s_tty_rtu_rx(): rewritten - honest t3.5 end-of-frame criteria restarted on
**				every read chunk, an overall deadline, EAGAIN/EINTR are not fatal anymore,
**				CLOCK_MONOTONIC instead of the _COARSE one, an upper frame length check,
**				the CRC trailer is assembled octet-by-octet;
**				s_tty_rtu_tx(): tcflush() of a stale input before TX, tcdrain() after TX,
**				the CRC trailer is sent octet-by-octet, fixed diagnostic arguments;
**				s_tty_open(): TIOCSRS485 (was TIOCGRS485 - the RS485 mode was never set);
**				s_add_ts_to_pdu(): fixed 64->4x16 bits packing shifts (48/32/16/0, were
**				overlapping 24/16/8/0), the lambda is replaced by s_put_be16() routine,
**				the timezone offset is reported in signed minutes now;
**				t2r$tty_open(): the READY state is set on successful open only;
**				t2r$tty_exec_req(): fixed swapped $LOG arguments (SIGSEGV);
**				fixed an undeclared <tspeed> in s_tty_speed2bits();
**				removed dead code: s_tty_delay(), th_func_t, s_pfd_lsnr[], <linux/i2c.h>.
**
**	25-AUG-2026	RRL	X.00-04ECO02 / REV: 00.04.02 - Commenting only, no functional change:
**				every routine has been supplied by the standard DESCRIPTION/INPUTS/
**				OUTPUTS/RETURNS header block with the detailed parameters description.
**
**	25-AUG-2026	RRL	X.00-06 / REV: 00.06.00 - The critical (for the operational troubleshooting)
**				diagnostics are signalled via $PUTMSG_FAO by the coded catalogue messages
**				now: DEVOPNERR, NOANSWER, FRAMETMO, BADFRAME, CRC16ERR, EXCRPT.
**
**	14-OCT-2026	RRL	X.00-10 / REV: 00.10.00 - s_tty_rtu_rx(): the end of the answer is detected by
**				its expected length (s_rtu_resp_len(): FC01-06, 0F, 10, 17 and the exception
**				answer), t3.5 is used for the other functions only: the USB-to-serial
**				adapters (FTDI) deliver the answer by chunks with gaps up to 16 msec, the
**				frame was cut by the t3.5 silence - CRC16ERR, BADFRAME.
**
**	14-OCT-2026	RRL	X.00-11 / REV: 00.11.00 - The logging is FAO-only: every $LOG() is replaced by
**				$PUTMSG_FAO() with a coded message (TTYSYSERR, DEVSYSERR, RESPMISM, ...);
**				s_tty_open(): the RS485 mode is set by TIOCSRS485 (the second ioctl() was
**				TIOCGRS485 again - the mode has never been switched on).
**
**	14-OCT-2026	RRL	X.00-12ECO01 / REV: 00.12.01 - The routine headers are brought in line with the code
**				(t2r$tty_close() had a copy of the t2r$tty_open() header, s_tty_flush() is a
**				fixed t3.5 window, the RETURNS sections name the real status codes).
**
**	14-OCT-2026	RRL	X.00-13ECO01 / REV: 00.13.01 - The device lock could be held forever: tcdrain()
**				has no time limit, an USB-to-serial adapter which stopped shifting out the
**				data hung the session thread in it with the lock taken - every other client
**				of the line got DEVLOCKERR/DEVBUSY until the restart, the shutdown failed by
**				DEVCLSERR. s_tty_tx_drain() replaces tcdrain(): TIOCOUTQ is polled up to the
**				frame air time plus the answer timeout (TXDRAINTMO, the output is flushed);
**				s_tty_open(): CRTSCTS is cleared explicitly (was inherited from the port).
**
**	28-OCT-2026	RRL	X.00-13ECO06 / REV: 00.13.06 - s_put_be16() stores the registers byte by byte:
**				the values of the answer PDU start at an odd offset (slave, fncode, bc), the
**				16 bits store there traps on MIPS (an unaligned access, fixed up by the kernel
**				at best) - the time stamp pseudo device on the OpenWrt/MIPS boards. The
**				seconds are shifted as int64_t: time_t of a 32 bits glibc (mipsel, armhf)
**				is 32 bits, a shift by 48 was undefined - R0, R1 got garbage.
**
**	02-NOV-2026	CLD	X.00-13ECO07 / REV: 00.13.07 - s_tty_open(): the input is binary-clean now -
**				IGNBRK, BRKINT, PARMRK, ISTRIP, INLCR, IGNCR, ICRNL, IEXTEN and ECHONL are
**				cleared (were inherited from the port: with ICRNL, the default of a fresh
**				ttyS/ttyUSB after a boot or a replug, a 0x0D octet of the answer became 0x0A -
**				CRC16ERR on ~3% of the requests, field report); after the set up the line
**				settles for T2R$K_SETTLE_MSEC and both queues are flushed (the first request
**				after the start was left unanswered on the FT4232H ports).
**
**	02-NOV-2026	CLD	X.00-13ECO08 / REV: 00.13.08 - A late answer went to the next request with the
**				success status (field report: the device answers a bit later than <iotmo>;
**				the slave, the function and the length matched): s_tty_rtu_rx() checks the
**				echo of a write request (FC 05, 06, 0F, 10: the address and the value or the
**				quantity) - ECHOMISM; s_tty_flush() drains the line for the <lategd> guard
**				window (was a fixed t3.5 - the late answer came after it), stops early
**				after a quiet gap once something has been read, stops on POLLHUP/POLLERR/
**				POLLNVAL (was a busy loop on a dead descriptor), reports LATEANS.
**
**	02-NOV-2026	CLD	X.00-13ECO09 / REV: 00.13.09 - A replugged USB adapter is reopened by its name
**				(field report: EIO forever on the old descriptor, every request got exception
**				4 until the restart, and the returned adapter got another ttyUSB number as the
**				old descriptor kept the old one busy). EIO/ENODEV/ENXIO from tcflush()/
**				writev()/read() and POLLHUP/POLLERR/POLLNVAL close the descriptor at once
**				(s_tty_lost(), DEVLOST, no tcsetattr() on a dead device); s_tty_reopen() tries
**				to open it again every T2R$K_REOPEN_MSEC from t2r$tty_exec_req() and from the
**				new t2r$tty_check() (an idle line: a hangup is noticed and the device is
**				reopened without any request); meanwhile the requests get exception 10
**				(GATEWAY_PATH_UNAVAILABLE) without the per-request EXCRPT. t2r$tty_open(): a
**				device absent at the start is not fatal any more (DEVABSENT, the listener is
**				up). s_tty_open() got a_quiet: the reopen attempts do not signal.
**
**	01-NOV-2026	CLD	X.00-14 / REV: 00.14.00 - t2r$tty_raw_relay(): the RAW listener mode, a
**				transparent relay of the octets between a TCP client and the serial line.
**
**	01-NOV-2026	CLD	X.00-14ECO01 / REV: 00.14.01 - t2r$tty_raw_relay(): after a hangup of the client
**				the socket is left out of poll() while the last portion goes to the line
**				(POLLHUP is always reported - the loop was spinning at a slow line rate).
**
**	02-NOV-2026	CLD	X.00-14ECO02 / REV: 00.14.02 - t2r$tty_raw_relay() after the rebase onto X.00-13ECO09:
**				an absent or lost device is reopened at the start of a session (s_tty_reopen());
**				if it is still absent, the session ends at once (the client gets a FIN without
**				data: what it has sent is read out first, a close() with an unread input is an RST); a hangup or EIO/ENODEV/ENXIO of the line during the session
**				closes the device (s_tty_lost(), DEVLOST - was TTYPOLLEV, the dead descriptor
**				was kept) and ends the session.
**
**	17-NOV-2026	CLD	V.01-01ECO01 / REV: 01.01.01 - A request of a TCP client which has gone is not executed:
**				t2r$tty_exec_req() got the client socket (a_sd), s_tty_lock() waits for the line
**				by T2R$K_LOCK_SLICE_MSEC slices and checks the client between them, and once more
**				with the lock taken (s_tty_peer_gone()). A closed client of a session queued for a
**				busy line (a NOANSWER of a dead unit holds it for <iotmo> + <lategd>) frees its
**				<connlm> slot within a slice and does not take the line for nobody (was: up to 3 x 13 s
**				in the queue, then an RTU exchange whose answer was sent into an RST). An RST counts
**				always, a FIN only after the request has waited for a busy line: a half-closed
**				client (shutdown(SHUT_WR), "nc -N") on a free line still gets its answer.
**
**	17-NOV-2026	CLD	V.01-01ECO02 / REV: 01.01.02 - .devname of a serial is an ASC: the messages take
**				it by !AC, open() its sts (kept NUL-terminated), the traces print it by "%.*s".
**				RRL: t2r$tty_raw_relay() indexes its two pollfd by FD$K_NET/FD$K_TTY (was 0/1).
**
**	22-NOV-2026	CLD	V.01-01ECO03 / REV: 01.01.03 - s_tty_open() sets the flow control of <flow>: RTS/CTS -
**				CRTSCTS, XON/XOFF - IXON | IXOFF with VSTART/VSTOP = 0x11/0x13, NONE - both off
**				(were always off); a driver which drops CRTSCTS is reported (FLOWNOTSET).
**				t2r$tty_raw_relay(): tcflow(TCOOFF), tcflow(TCOON) at the start of a session on an XON/XOFF line (an
**				XOFF left from the previous session kept the output stopped); the last portion of a
**				gone client waits for a line which does not move (TIOCOUTQ; CTS off, XOFF) only for
**				<iotmo> + T2R$K_RAW_STALL_SEC + the air time of 2048 octets (RAWSTALL), was: up to <idletmo> with the line taken - the
**				takeover and every next client waited for it.
**
**	22-NOV-2026	CLD	V.01-02 / REV: 01.02.00 - RRL: the product version V.01-02 (package 1.2.0), no code
**				change in this module.
**
**	22-NOV-2026	CLD	V.01-02ECO01 / REV: 01.02.01 - t2r$tty_raw_relay(): the close of a client is seen while
**				its last portion waits for the line: POLLRDHUP is always asked for. A FIN gives no
**				POLLHUP (only a shutdown() of both directions, the takeover, does), the socket was
**				polled with no events then - RAWSTALL never fired and a line which took nothing (CTS
**				off, XOFF) was held up to <idletmo> (found on an FTDI FT232R with the peer off).
**				A half-closed RAW client loses the answers of the line from its FIN on (RAW has no
**				half-close: recv() == 0 has always ended the session).
**
**	22-NOV-2026	CLD	V.01-02ECO02 / REV: 01.02.02 - A late answer to an earlier request is not taken for the
**				answer to the next one when it comes before the next request is sent: s_tty_rtu_tx() drops
**				what has come in the pre-delay, after the input flush (LATEPRETX). An answer to a read carries
**				nothing of its request (TheWorks 47-30, a CI run gave a client the registers of another one);
**				the main guard is <lategd>, iotmo / 2 by default now (T2R-MAIN).
**
**	22-NOV-2026	CLD	V.01-03 / REV: 01.03.00 - RRL: the product version V.01-03 (package 1.3.0), no code
**				change in this module.
**
**	23-NOV-2026	CLD	V.01-04 / REV: 01.04.00 - t2r$tty_speed_ok(): is a speed one of the line rates of this
**				build (T2R-MAIN checks <chars> by it - a speed the tty cannot take is not usable, the
**				default is taken, and BADSPEED with its 9600 is not met at the open).
**
**	25-NOV-2026	CLD	V.01-04ECO05 / REV: 01.04.05 - s_tty_tx_purge(): the unsent output is really discarded. usb-serial
**				has no .flush_buffer, tcflush(TCOFLUSH) of an USB port is a successful no-op: a request which got
**				exception 4 (TXDRAINTMO, XMITERR, XMITSHORT; any other failure with CTS off), the data of RAWSTALL went to the
**				line once CTS came back (seen on an FTDI FT232R, kernel 6.18). A usb-serial port with a flow control is
**				closed without the closing_wait and opened again (FTDI tried only), TXNOPURGE tells that it could not be done.
**				s_tty_rtu_tx(): with RTS/CTS nothing is written while CTS is off; it is waited for <iotmo> at most
**				(CTSOFF, exception 4). s_tty_open(): a CRTSCTS the driver has not taken is cleared in .tios.
**
**	25-NOV-2026	CLD	V.01-04ECO06 / REV: 01.04.06 - s_tty_raw_leftover(): what a RAW client has left in an usb-serial
**				adapter with CTS off is discarded at the start of the next session (tcflush() did nothing there); one
**				which comes at once waits for CTS before that (<iotmo> since the end of the previous one, 5 sec at most).
**				s_tty_tx_purge(): the port is opened a second time before the close - if that is refused (EBUSY by
**				our TIOCEXCL, EMFILE) the port stays open, TXNOPURGE (was DEVLOST).
**
**	25-NOV-2026	CLD	V.01-04ECO07 / REV: 01.04.07 - s_tty_raw_leftover(): a session which has come before the end of the
**				wait for CTS of another one goes on behind it, with no wait and no purge of its own. A client reconnecting
**				every second with CTS off piled up sessions, each waited up to 5 sec.
**
**	01-DEC-2026	CLD	V.01-04ECO08 / REV: 01.04.08 - t2r$tty_exec_req(): a request shorter than slave + fncode + sa + qty
**				(an MBAP length field of 2..5) is not taken by the time stamp hook: its <sa>/<qty> were the leftover
**				of the previous request in the session buffer, it could be answered with a time stamp. It goes to
**				the line as any other request. s_tty_rtu_tx(): a request (unit + PDU) longer than 254 octets is refused
**				(PDULONG), was sent as a frame over 256 octets, above 256 octets with the CRC 0x0000 of
**				s_modbus_crc_calculate() (T2R-NET V.01-04ECO01 does not let it through, this is the check of the
**				routine itself).
**
**	01-DEC-2026	CLD	V.01-04ECO09 / REV: 01.04.09 - s_tty_rtu_rx(): the byte count of an answer to a read (functions 1-4,
**				0x17) is compared with the one the request asks for at its 3rd octet (only of a normal answer of the same
**				unit and function: a foreign frame or an exception goes the way it went, RESPMISM/CRC16ERR); on a mismatch
**				the frame is collected by the count of the device and the request fails at once (exception 4, the line
**				is flushed: it is often a late answer to an earlier request). It was a FRAMETMO after <iotmo> and the
**				short answer passed as a success, or a CRC16ERR (a longer one, cut at the expected length). An echo of
**				a write with fewer than 4 octets after the function code (or a request so short) is told by ECHOSHORT,
**				was ECHOMISM with the octets past the frame. <g_exit_flag>, <g_trace> come from t2r_defs.h.
**
**	02-DEC-2026	CLD	V.01-04ECO10 / REV: 01.04.10 - t2r$tty_open(): a serial port which cannot be used at the start - no
**				access rights (EACCES, EPERM), not a terminal (ENOTTY), a wrong path (ENOTDIR, EISDIR, ELOOP,
**				ENAMETOOLONG), EINVAL - is returned (s_tty_unusable_errno()): its TCP port is not started (TGTOPNERR).
**				Any other failure is absent as before (DEVABSENT, retried): no node, gone, busy, an adapter still
**				enumerating. It was DEVABSENT for any failure, a mistake in the settings went unnoticed. s_tty_open()
**				keeps the errno in .openerr.
**
**	03-DEC-2026	RRL	V.01-04ECO11 / REV: 01.04.11 - s_tty_reopen(): a device which comes back but cannot be used (no access
**				rights, not a terminal ... - s_tty_unusable_errno()) is told once by DEVOPNERR with its errno (the start
**				tells a failed termios call as DEVSYSERR); it is still retried quietly, DEVREADY follows once it is
**				fixed.  A raw /dev/ttyUSBn may give one DEVOPNERR errno 13 on a replug, while udev sets its mode. It was retried silently for ever.
**				s_tty_tx_purge(): the errno of a failed reopen comes from .openerr - the errno after s_tty_open() could
**				be one of a close() or of the message output.
**
**	04-DEC-2026	CLD	V.01-05 / REV: 01.05.00 - The BREAK of a line. t2r$tty_raw_relay() takes <a_telnet>: a TELNET
**				listener relays inside the Telnet framing (s_tn_*(): 0xFF doubled, the negotiation of ECHO, SGA,
**				BINARY answered, an IAC BRK of the client is a BREAK after the data before it). s_tty_break(): the
**				output must leave the line in T2R$K_BRK_DRAIN_MSEC (BRKNODRAIN), then TCSBRKP. t2r$tty_send_break()
**				(SEND BREAK of the control channel) hands the request to a running RAW/TELNET session of the line
**				(.brk_msec, s_tty_relay_brk(), s_tty_relay_mark()) or takes the line itself.
**	30-DEC-2026	CLD	V.01-06 / REV: 01.06.00 - macOS hosts (T2R-HOST): the timed lock of a line, the sleep to the end of
**				the air time, the condition of SEND BREAK on CLOCK_MONOTONIC, the BREAK (TCSBRKP: TIOCSBRK/TIOCCBRK, no drain
**				of an adapter's FIFO first); no sysfs - no usb-serial purge by a reopen there; a client's FIN as
**				POLLHUP ($T2R_SOCK_DEAD); the relay asks for POLLHUP while its input waits (T2R$M_POLL_INPEND).
**--
*/
#ifndef	_GNU_SOURCE								/* POLLRDHUP; the musl build gives -D_GNU_SOURCE */
#define	_GNU_SOURCE
#endif
#include	<time.h>
#include	<stdio.h>
#include	<string.h>
#include	<stdlib.h>
#include	<errno.h>
#include	<unistd.h>
#include	<poll.h>
#include	<termios.h>
#include	<fcntl.h>
#include	<termios.h>
#include	<sys/uio.h>
#include	<sys/stat.h>
#ifndef	__APPLE__
#include	<sys/sysmacros.h>
#include	<linux/serial.h>
#endif
#include	<sys/ioctl.h>
#include	<sys/socket.h>


#define		__FAC__	"T2R"
#define		__TFAC__ __FAC__ ": "					/* Special prefix for $TRACE			*/

#include	"utility_routines.h"
#include	"t2r_defs.h"
#include	"t2r_msgs.h"
#include	"t2r_modbus.h"



/* Signal a condition unless a_quiet is set; the condition value is the result either way */
enum {OPEN$K_QUIET = 1, OPEN$K_NOQUIET = 0};
#define	$SIGQ(a_quiet, a_sts, ...)	((a_quiet) ? (a_sts) : $PUTMSG_FAO(a_sts, __VA_ARGS__))

static const struct timespec	s_reopen_ts = {.tv_sec = T2R$K_REOPEN_MSEC / 1000, .tv_nsec = (T2R$K_REOPEN_MSEC % 1000) * 1000000L};



/*
 *   DESCRIPTION: Has the TCP client of a session gone? An RST or an error of the socket, and - if
 *	a_fin is set - a FIN (recv() would return 0). Nothing is read: a peek of one octet, without
 *	waiting. A FIN which follows a not yet read data is not seen - such a client is served as
 *	before. A FIN alone cannot tell a closed client from a half-closed one (a shutdown(SHUT_WR)
 *	after its request, as "nc -N", which still reads the answer), so the caller counts it only
 *	when the request has really waited in the queue for the line: a client which has closed there
 *	is gone (the bench case - a NOANSWER of a dead unit ahead of it), a half-closed one on a free
 *	line is served.
 *
 *   INPUTS:
 *	a_sd:		The socket of the client, -1 - there is no client to check
 *	a_fin:		1 - a FIN is a gone client too, 0 - only an RST or a socket error
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	1 - the client has gone, 0 - it is there (or a_sd is -1)
 */
static int	s_tty_peer_gone (
		int	a_sd,
		int	a_fin
		)
{
int	l_rc;
uint8_t	l_octet;
struct pollfd	l_pfd = {.fd = a_sd, .events = POLLIN};

	if ( 0 > a_sd )
		return	0;

	if ( 0 >= poll(&l_pfd, 1, 0) )
		return	0;							/* Nothing has come (an error of poll() - not a verdict) */

	if ( $T2R_SOCK_DEAD(l_pfd.revents) )					/* T2R-HOST: macOS's FIN is a POLLHUP too */
		return	1;

	if ( !(l_rc = recv(a_sd, &l_octet, sizeof(l_octet), MSG_PEEK | MSG_DONTWAIT)) )
		return	a_fin;							/* A FIN: gone or half-closed */

	return	(0 > l_rc) && (errno != EAGAIN) && (errno != EWOULDBLOCK) && (errno != EINTR);
}



/*
 *   DESCRIPTION: Get an exclusive access to the serial device: a MODBUS RTU line is strictly a
 *	half duplex request-answer bus, so only one network session at a time is allowed to talk
 *	to it. A timed lock is used (13 seconds, 3 attempts) to detect a stuck holder instead of
 *	hanging forever. Every timed out attempt is signalled by DEVSYSWRN. An attempt is waited out
 *	by T2R$K_LOCK_SLICE_MSEC slices: between them the TCP client (a_sd) is checked, a client which
 *	has gone (a FIN counts: the request has waited a slice at least) ends the wait at the next check - its
 *	session frees the <connlm> slot, the line is not used for an answer nobody will read.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line, .lock - the guarding mutex
 *	a_sd:		The socket of the TCP client the line is taken for, -1 - no client to check
 *
 *   OUTPUTS:
 *	a_waited:	1 - a slice at least has timed out (the line was busy), 0 - taken at once
 *
 *   RETURNS:
 *	STS$K_SUCCESS	- the lock has been taken
 *	STS$K_WARN	- the client has gone, the lock is not taken (PEERCLOSE is signalled)
 *	T2R$__DEVLOCKERR - the lock has not been taken after 3 attempts
 *	T2R$__SYSERR	- clock_gettime() failed
 */
static inline int s_tty_lock (
		T2R$_SERIAL	*a_serial,
		int		a_sd,
		int		*a_waited
		)
{
struct timespec l_now, l_tmo = {.tv_sec = 13}, l_etime, l_slice_ts, l_send;
const struct timespec l_slice = {.tv_sec = T2R$K_LOCK_SLICE_MSEC / 1000, .tv_nsec = (T2R$K_LOCK_SLICE_MSEC % 1000) * 1000000L};
int	l_rc, l_last;

	*a_waited = 0;

	for (int i = 0; i < 3; i++)
		{
		if ( (l_rc = clock_gettime(CLOCK_REALTIME_COARSE, &l_now)) )
			return	$PUTMSG_FAO(T2R$__SYSERR, "clock_gettime()", l_rc, errno);

		__util$add_time (&l_now, &l_tmo, &l_etime);

		for ( l_last = 0; !l_last; )
			{
			l_send = l_etime;					/* No client to check: the whole attempt is one wait */

			if ( 0 <= a_sd )
				{
				__util$add_time (&l_now, &l_slice, &l_slice_ts);

				if ( 0 > __util$cmp_time (&l_slice_ts, &l_etime) )
					l_send = l_slice_ts;
				}

			l_last = (l_send.tv_sec == l_etime.tv_sec) && (l_send.tv_nsec == l_etime.tv_nsec);

			if ( !(l_rc = t2r$mutex_timedlock(&a_serial->lock, &l_send)) )
				{
				//$IFTRACE(g_trace, "Got exclusive access to <%.*s> ...", $ASC(&a_serial->devname));
				return	STS$K_SUCCESS;
				}

			if ( l_rc != ETIMEDOUT )
				break;

			*a_waited = 1;						/* The line is busy: the request is in the queue */

			if ( s_tty_peer_gone (a_sd, 1) )
				return	$PUTMSG_FAO(T2R$__PEERCLOSE, a_sd), STS$K_WARN;

			clock_gettime(CLOCK_REALTIME_COARSE, &l_now);
			}

		$PUTMSG_FAO(T2R$__DEVSYSWRN, &a_serial->devname, "pthread_mutex_timedlock()", l_rc, errno);
		}


	return	$PUTMSG_FAO(T2R$__DEVLOCKERR, &a_serial->devname, 3);
}


/*
 *   DESCRIPTION: Release the exclusive access to the serial device which has been taken by
 *	s_tty_lock().
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line, .lock - the guarding mutex
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	condition code
 */
static inline int s_tty_unlock (
		T2R$_SERIAL	*a_serial
		)
{
int	l_rc;

	if ( (l_rc = pthread_mutex_unlock(&a_serial->lock)) )
		return	$PUTMSG_FAO(T2R$__DEVSYSERR, &a_serial->devname, "pthread_mutex_unlock()", l_rc, errno);

	return	STS$K_SUCCESS;
}



/*
 *   DESCRIPTION: Is it the errno of a device which has gone (an USB adapter unplugged, a hub reset)?
 *
 *   INPUTS:
 *	a_errno:	An errno value
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	1 - EIO, ENODEV or ENXIO; 0 - anything else
 */
static inline int s_tty_gone_errno (
		int	a_errno
		)
{
	return	(a_errno == EIO) || (a_errno == ENODEV) || (a_errno == ENXIO);
}


/*
 *   DESCRIPTION: Tell whether an errno of the opening of a serial port at the start is a mistake of the
 *	settings or of the system set up, which will not go by itself: no access rights, not a terminal,
 *	a wrong path. Anything else means "not there now" and is retried: the node is missing (an USB
 *	adapter not plugged in yet), the device has gone, is held by another program, or its driver has
 *	failed a request to an adapter which is still enumerating (EPROTO, ETIMEDOUT, EPIPE ...).
 *
 *   INPUTS:
 *	a_errno:	The errno
 *
 *   RETURNS:
 *	1 - EACCES, EPERM, ENOTTY, EINVAL, ENOTDIR, EISDIR, ELOOP, ENAMETOOLONG; 0 - anything else
 */
static inline int s_tty_unusable_errno (
		int	a_errno
		)
{
	switch ( a_errno )
		{
		case	EACCES:
		case	EPERM:
		case	ENOTTY:
		case	EINVAL:
		case	ENOTDIR:
		case	EISDIR:
		case	ELOOP:
		case	ENAMETOOLONG:
			return	1;

		default:
			return	0;
		}
}


/*
 *   DESCRIPTION: The device has gone: close the descriptor at once - the old descriptor keeps the
 *	old ttyUSB number busy, the returned adapter would get another one - and schedule the reopen
 *	by the device name. The terminal attributes are not restored: there is nothing to restore
 *	them on, a tcsetattr(TCSAFLUSH) there could block. Must be called under the device lock.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line
 *	a_why:		What has failed, for the message
 *	a_errno:	The errno of the failure, 0 - a hangup reported by poll()
 *
 *   OUTPUTS:
 *	a_serial:	.fd = -1, .nodev = 1, .reopen_ts = now + T2R$K_REOPEN_MSEC
 *
 *   RETURNS:
 *	T2R$__DEVLOST (signalled)
 */
static int	s_tty_lost (
		T2R$_SERIAL	*a_serial,
	const char		*a_why,
		int		a_errno
		)
{
int	l_fd = a_serial->fd;
struct timespec l_now_ts;

	if ( 0 <= a_serial->fd )
		close(a_serial->fd);

	a_serial->fd = -1;
	a_serial->nodev = 1;
	a_serial->raw_left = 0;								/* Gone with the adapter */

	clock_gettime(CLOCK_MONOTONIC, &l_now_ts);
	__util$add_time (&l_now_ts, &s_reopen_ts, &a_serial->reopen_ts);

	return	$PUTMSG_FAO(T2R$__DEVLOST, l_fd, &a_serial->devname, a_why, a_errno, T2R$K_REOPEN_MSEC);
}



/*
 *   DESCRIPTION: Wait until the has been written frame has left the UART - a bounded replacement
 *	of tcdrain(). tcdrain() has no time limit: an USB-to-serial adapter which stops shifting out
 *	the data (an USB hiccup, a lost CTS) blocks the caller forever, and the caller holds the
 *	device lock - the whole line is dead until the restart. Here:
 *	1. The kernel output queue (TIOCOUTQ) is polled by 1 msec steps until it is empty.
 *	2. The rest of the frame air time (the octets in the adapter's own FIFO) is waited out:
 *	   the frame cannot leave earlier than a_len * (start + data + parity + stop bits) / baud
 *	   after the writev().
 *	The step 1 is limited by the air time plus the answer timeout; on the timeout the output
 *	queue is discarded (tcflush(TCOFLUSH)) and TXDRAINTMO is signalled. A failed TIOCOUTQ is
 *	signalled by TTYSYSWRN, then the air time only is waited out. On usb-serial the tcflush()
 *	discards nothing: t2r$tty_exec_req() calls s_tty_tx_purge() after TXDRAINTMO.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line: .fd, .baud, .databits, .parity, .stopbits, .anstmo_msec
 *	a_len:		A length of the has been written frame in octets
 *	a_start_ts:	CLOCK_MONOTONIC time just before the writev()
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	STS$K_SUCCESS, T2R$__TXDRAINTMO
 */
static int	s_tty_tx_drain (
	const T2R$_SERIAL	*a_serial,
			int	a_len,
	const struct timespec	*a_start_ts
			)
{
int	l_rc, l_outq, l_bits;
int64_t	l_air_usec;
struct timespec	l_now_ts, l_end_ts, l_deadline_ts, l_tmo_ts, l_step_ts = {.tv_nsec = 1000000L};

	l_bits = 1 + a_serial->databits + (a_serial->parity != 'N') + a_serial->stopbits;	/* Bits per character */
	l_air_usec = ((int64_t) a_len * l_bits * 1000000LL) / a_serial->baud;

	l_tmo_ts.tv_sec = l_air_usec / 1000000LL;
	l_tmo_ts.tv_nsec = (l_air_usec % 1000000LL) * 1000L;
	__util$add_time (a_start_ts, &l_tmo_ts, &l_end_ts);				/* The last bit leaves the wire */

	l_tmo_ts.tv_sec = a_serial->anstmo_msec / 1000;
	l_tmo_ts.tv_nsec = (a_serial->anstmo_msec % 1000) * 1000000L;
	__util$add_time (&l_end_ts, &l_tmo_ts, &l_deadline_ts);

	for ( l_outq = 1; l_outq; nanosleep(&l_step_ts, NULL) )
		{
		if ( 0 > (l_rc = ioctl(a_serial->fd, TIOCOUTQ, &l_outq)) )
			{
			$PUTMSG_FAO(T2R$__TTYSYSWRN, a_serial->fd, &a_serial->devname, "ioctl(TIOCOUTQ)", l_rc, errno);
			break;
			}

		if ( !l_outq )
			break;

		clock_gettime(CLOCK_MONOTONIC, &l_now_ts);

		if ( 0 < __util$cmp_time (&l_now_ts, &l_deadline_ts) )
			{
			tcflush(a_serial->fd, TCOFLUSH);

			return	$PUTMSG_FAO(T2R$__TXDRAINTMO, a_serial->fd, &a_serial->devname,
					(unsigned) (l_air_usec / 1000) + a_serial->anstmo_msec, l_outq);
			}
		}

	/* The kernel queue is empty: wait out the rest of the air time */
	while ( EINTR == t2r$sleep_until(&l_end_ts) );

	return	STS$K_SUCCESS;
}


/*
 *   DESCRIPTION: Is the tty a port of an USB serial adapter (the usb-serial core of the kernel)?
 *
 *   INPUTS:
 *	a_fd:		A descriptor of the tty
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	1 - yes; 0 - no, or not known (no sysfs)
 */
static int	s_tty_is_usbserial (
		int	a_fd
		)
{
ssize_t	l_len;
struct stat l_st;
char	l_path[64], l_link[256], *l_name;

#ifdef	__APPLE__
	(void) l_len, (void) l_st, (void) l_path, (void) l_link, (void) l_name;

	return	0;							/* No sysfs: no purge by a reopen on macOS */
#else
	if ( fstat(a_fd, &l_st) )
		return	0;

	snprintf(l_path, sizeof(l_path), "/sys/dev/char/%u:%u/device/subsystem", major(l_st.st_rdev), minor(l_st.st_rdev));

	if ( 0 >= (l_len = readlink(l_path, l_link, sizeof(l_link) - 1)) )
		return	0;

	l_link[l_len] = '\0';

	return	(l_name = strrchr(l_link, '/')) && !strcmp(l_name + 1, "usb-serial");
#endif
}


/*
 *   DESCRIPTION: Is the CTS of a line with the RTS/CTS flow control off?
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line: .fd, .tios (CRTSCTS - the handshake the driver has taken), .usbser, .cts_seen
 *
 *   OUTPUTS:
 *	a_serial:	.cts_seen = 1 - CTS is on
 *
 *   RETURNS:
 *	1 - CTS is off; 0 - it is on, the line has no RTS/CTS, or the state is not known: no TIOCMGET, or not an
 *	    usb-serial port and CTS has never been on (an UART with the handshake in its chip may not report the pin)
 */
static inline int s_tty_cts_off (
		T2R$_SERIAL	*a_serial
		)
{
int	l_modem = 0;

	if ( !(a_serial->tios.c_cflag & CRTSCTS) || ioctl(a_serial->fd, TIOCMGET, &l_modem) )
		return	0;

	if ( l_modem & TIOCM_CTS )
		return	a_serial->cts_seen = 1, 0;

	return	a_serial->usbser || a_serial->cts_seen;
}


/*
 *   DESCRIPTION: Wait until the device lets us send: CTS of a line with RTS/CTS. What has been written
 *	while CTS is off sits in the adapter, TIOCOUTQ does not show it there. A device may drop CTS
 *	for a moment, so it is waited for about the answer timeout at most.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line: .fd, .tios, .usbser, .cts_seen, .anstmo_msec
 *
 *   IMPLICIT INPUTS:
 *	g_exit_flag
 *
 *   OUTPUTS:
 *	a_serial:	.cts_seen, see s_tty_cts_off()
 *
 *   RETURNS:
 *	STS$K_SUCCESS
 *	T2R$__CTSOFF	- CTS is still off (signalled), or the gateway is stopping (not signalled)
 */
static int	s_tty_wait_cts (
		T2R$_SERIAL	*a_serial
		)
{
struct timespec	l_now_ts, l_end_ts, l_tmo_ts, l_step_ts = {.tv_nsec = T2R$K_CTS_STEP_MSEC * 1000000L};

	if ( !s_tty_cts_off (a_serial) )
		return	STS$K_SUCCESS;

	l_tmo_ts.tv_sec = a_serial->anstmo_msec / 1000;
	l_tmo_ts.tv_nsec = (a_serial->anstmo_msec % 1000) * 1000000L;

	clock_gettime(CLOCK_MONOTONIC, &l_now_ts);
	__util$add_time (&l_now_ts, &l_tmo_ts, &l_end_ts);

	while ( !g_exit_flag )
		{
		nanosleep(&l_step_ts, NULL);

		if ( !s_tty_cts_off (a_serial) )
			return	STS$K_SUCCESS;

		clock_gettime(CLOCK_MONOTONIC, &l_now_ts);

		if ( 0 < __util$cmp_time (&l_now_ts, &l_end_ts) )
			break;
		}

	if ( g_exit_flag )
		return	T2R$__CTSOFF;

	return	$PUTMSG_FAO(T2R$__CTSOFF, a_serial->fd, &a_serial->devname, a_serial->anstmo_msec);
}


/*
 *   DESCRIPTION: Send a request PDU over the serial line:
 *	- an empty PDU is skipped (TXNODATA is signalled, success is returned)
 *	- compute CRC16 (the low octet goes first on the wire)
 *	- with RTS/CTS: wait for CTS (s_tty_wait_cts()), nothing is written while it is off
 *	- flush a stale input (tcflush(TCIFLUSH))
 *	- wait the inter-PDU interval (t3.5), drop an input which has come meanwhile (LATEPRETX)
 *	- writev() PDU + CRC16, s_tty_tx_drain()
 *	- wait the inter-PDU interval (t3.5) again
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line
 *	a_req_pdu:	A buffer with the PDU RTU to be sent
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	STS$K_SUCCESS, T2R$__XMITERR, T2R$__XMITSHORT, T2R$__TXDRAINTMO, T2R$__CTSOFF,
 *	T2R$__DEVLOST	- the device has gone (EIO/ENODEV/ENXIO), it is closed - see s_tty_lost()
 */
static int	s_tty_rtu_tx (
		T2R$_SERIAL	*a_serial,
		T2R$_DESC	*a_req_pdu
		)
{
int	l_rc, l_len, l_errno, l_inq;
uint16_t l_crc;
uint8_t	l_crcbuf[2];
enum {	IOV$K_PDU, IOV$K_CRC, IOV$K_MAX};
struct iovec	l_iov[IOV$K_MAX];
struct timespec l_inter_pdu_ts, l_start_ts;


	if ( !a_req_pdu->len )
		return	$PUTMSG_FAO(T2R$__TXNODATA, a_serial->fd, &a_serial->devname),
				STS$K_SUCCESS;

	if ( a_req_pdu->len > (MODBUS$SZ_MAXPDU - 2) )				/* unit + PDU + CRC16 <= 256 octets */
		return	$PUTMSG_FAO(T2R$__PDULONG, a_serial->fd, a_req_pdu->len, MODBUS$SZ_MAXPDU - 2);

	l_len = 0;									/* Total lenght of data to be sent */

	l_iov[IOV$K_PDU].iov_base = a_req_pdu->data;
	l_len += l_iov[IOV$K_PDU].iov_len = a_req_pdu->len;

	l_crc = s_modbus_crc_calculate (l_iov[IOV$K_PDU].iov_base, l_iov[IOV$K_PDU].iov_len);

	l_crcbuf[0] = (uint8_t) (l_crc & 0xFF);					/* Lo octet goes first on the wire */
	l_crcbuf[1] = (uint8_t) (l_crc >> 8);

	l_iov[IOV$K_CRC].iov_base = l_crcbuf;
	l_len += l_iov[IOV$K_CRC].iov_len = sizeof(l_crcbuf);

	/*
	 * CTS first: a late answer to an earlier request may come while it is waited for, the flush and the
	 * LATEPRETX check below must be after the wait.
	 */
	if ( !(1 & (l_rc = s_tty_wait_cts (a_serial))) )
		return	l_rc;

	/*
	 * Drop a garbage which could be left in the input FIFO by a previous timed out exchange:
	 * otherwise it will be glued to a head of the coming answer and will break the CRC of a
	 * perfectly correct frame.
	 */
	if ( 0 > (l_rc = tcflush(a_serial->fd, TCIFLUSH)) )
		{
		if ( s_tty_gone_errno (l_errno = errno) )
			return	s_tty_lost (a_serial, "tcflush()", l_errno);

		$PUTMSG_FAO(T2R$__TTYSYSWRN, a_serial->fd, &a_serial->devname, "tcflush()", l_rc, l_errno);
		}


											/* Predelay ... */
	for ( l_inter_pdu_ts = a_serial->inter_pdu_ts; nanosleep(&l_inter_pdu_ts,  &l_inter_pdu_ts); );


	/*
	 * The input has been flushed before the pre-delay, nothing has been sent yet: what has come meanwhile
	 * is a late answer to an earlier request - it must not be taken for the answer to this one. (Not
	 * after the TX: a pseudo terminal has no air time, a fake device there answers before the computed
	 * end of the request.)
	 */
	if ( !ioctl(a_serial->fd, FIONREAD, &l_inq) && (0 < l_inq) )
		{
		tcflush(a_serial->fd, TCIFLUSH);
		$PUTMSG_FAO(T2R$__LATEPRETX, a_serial->fd, &a_serial->devname, l_inq);
		}

	clock_gettime(CLOCK_MONOTONIC, &l_start_ts);					/* The air time is counted from here */

	if ( 0 > (l_rc = writev(a_serial->fd, l_iov,  IOV$K_MAX)) )
		{
		if ( s_tty_gone_errno (l_errno = errno) )
			l_rc = s_tty_lost (a_serial, "writev()", l_errno);
		else	l_rc = $PUTMSG_FAO(T2R$__XMITERR, a_serial->fd, &a_serial->devname, l_len, l_rc, l_errno);
		}
	else if ( l_rc != l_len )
		l_rc = $PUTMSG_FAO(T2R$__XMITSHORT, a_serial->fd, &a_serial->devname, l_rc, l_len, errno);
	else	{
		/*
		 * Wait until the UART has really shifted out the last octet: the post-delay and the
		 * answer timeout are counted from the end of the request on the wire.
		 */
		l_rc = s_tty_tx_drain (a_serial, l_len, &l_start_ts);
		}


											/* Postdelay ... */
	for ( l_inter_pdu_ts = a_serial->inter_pdu_ts; nanosleep(&l_inter_pdu_ts,  &l_inter_pdu_ts); );

	$RTU_PRINT("Sent", a_req_pdu->data, a_req_pdu->len, l_crc);

	return	l_rc;
}


/*
 *   DESCRIPTION: Compute a length of the RTU answer (with the CRC16 trailer) which is expected to
 *	the given request. The length is known in advance for the most used functions; for the rest
 *	of them the end of the frame is detected by the t3.5 silent interval only.
 *
 *   INPUTS:
 *	a_req_pdu:	A descriptor of the request PDU: slave, function code, start address, quantity
 *
 *   OUTPUTS:
 *	a_len:		A length of the normal (not an exception) answer in octets, CRC16 is included
 *
 *   RETURNS:
 *	STS$K_SUCCESS	- the length is known
 *	STS$K_WARN	- the length cannot be predicted, use the t3.5 criteria
 */
static int	s_rtu_resp_len (
	const T2R$_DESC	*a_req_pdu,
		int	*a_len
		)
{
const MODBUS_REQ_T	*l_req = (const MODBUS_REQ_T *) a_req_pdu->data;
int	l_qty;

	*a_len = 0;

	if ( a_req_pdu->len < (int) (sizeof(MODBUS_REQ_T)) )			/* slave + fncode + sa + qty */
		return	STS$K_WARN;

	l_qty = ntohs(l_req->qty);

	switch ( l_req->fncode )
		{
		case	MODBUS$K_FN_READ_COILS:					/* slave + fncode + bc + bits + CRC16 */
		case	MODBUS$K_FN_READ_DISCRETE_INPUTS:
			*a_len = MODBUS$SZ_PDUHDR + (l_qty + 7) / 8 + 2;
			break;

		case	MODBUS$K_FN_READ_HOLDING_REGISTERS:			/* slave + fncode + bc + words + CRC16 */
		case	MODBUS$K_FN_READ_INPUT_REGISTERS:
		case	MODBUS$K_FN_READ_WRITE_MULTIPLE_REGISTERS:		/* qty is the read quantity here */
			*a_len = MODBUS$SZ_PDUHDR + 2 * l_qty + 2;
			break;

		case	MODBUS$K_FN_WRITE_SINGLE_COIL:				/* An echo: slave + fncode + sa + qty/value + CRC16 */
		case	MODBUS$K_FN_WRITE_SINGLE_REGISTER:
		case	MODBUS$K_FN_WRITE_MULTIPLE_COILS:
		case	MODBUS$K_FN_WRITE_MULTIPLE_REGISTERS:
			*a_len = (int) sizeof(MODBUS_REQ_T) + 2;
			break;

		default:
			return	STS$K_WARN;
		}

	if ( (*a_len < MODBUS$SZ_MINRTU) || (*a_len > MODBUS$SZ_MAXPDU) )	/* A senseless quantity - let the t3.5 decide */
		return	*a_len = 0, STS$K_WARN;

	return	STS$K_SUCCESS;
}



/*
 *   DESCRIPTION: Read a whole RTU frame from the serial line, check a framing and the CRC16.
 *
 *	1. Wait for a first octet of the answer by using a long timeout: a target device is allowed
 *	   to take a time to process the request.
 *	2. Accumulate octets until the expected length of the answer is collected (see
 *	   s_rtu_resp_len(); an exception answer is always 5 octets) - the USB-to-serial adapters
 *	   (FTDI: latency_timer = 16 msec by default) deliver the answer by chunks with the gaps
 *	   which are much longer than t3.5, so the silence must not cut the frame.
 *	   When the length cannot be predicted - until the line keeps silence for the t3.5
 *	   interval, the end-of-frame criteria of the MODBUS over Serial Line specification. The
 *	   interval is restarted on every successfully read chunk of the data.
 *	3. The rest of the frame must be collected within the answer timeout counted from the
 *	   first octet; otherwise FRAMETMO is signalled and the partial data is validated (it
 *	   fails BADFRAME/CRC16ERR). Octets beyond the expected length are dropped, a full
 *	   buffer stops the reading (RXBUFFULL).
 *	4. Check the frame length, the CRC16, and that the slave and the function code match
 *	   the request; a normal answer to a write request (FC 05, 06, 0F, 10) must be the echo
 *	   of its address and value/quantity - a late answer to a previous request of the same
 *	   kind is caught so; a normal answer to a read (FC 01-04, 17) must carry the byte count the
 *	   request asks for (the frame is collected by the count of the device, then BCMISM).
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line
 *	a_req_pdu:	A descriptor of the request PDU - is used to match the slave and the function code
 *	a_resp_pdu:	.data/.sz - the receive buffer
 *
 *   IMPLICIT INPUTS:
 *	g_exit_flag
 *
 *   OUTPUTS:
 *	a_resp_pdu:	.data/.len - the response PDU, the CRC16 trailer is stripped off
 *
 *   RETURNS:
 *	STS$K_SUCCESS, or NOANSWER, TTYSYSERR, RXNODATA, BADFRAME, CRC16ERR, RESPMISM, BCMISM, ECHOSHORT, ECHOMISM,
 *	DEVLOST (a hangup or EIO/ENODEV/ENXIO: the device is closed - see s_tty_lost())
 */
static int	s_tty_rtu_rx (
		T2R$_SERIAL	*a_serial,
		const T2R$_DESC	*a_req_pdu,
		T2R$_DESC	*a_resp_pdu
		)
{
int	l_rc, l_tmo_msec, l_space, l_explen, l_normlen, l_errno, l_bcchk = 0, l_bclen, l_bcmism = -1, l_bcwant = 0;
uint16_t	l_crc, l_crc_rcvd;
struct pollfd	l_pfd = {.fd = a_serial->fd, .events = POLLIN};
struct timespec	l_now_ts, l_silence_ts, l_deadline_ts;
MODBUS_PDU_T	*l_req_pdu, *l_resp_pdu;
uint8_t	*l_data;

	a_resp_pdu->len = 0;

	s_rtu_resp_len (a_req_pdu, &l_normlen);					/* 0 - unknown, use t3.5 */
	l_explen = l_normlen;

	switch ( l_normlen ? ((const MODBUS_PDU_T *) a_req_pdu->data)->fncode : 0 )	/* The answer carries a byte count */
		{
		case	MODBUS$K_FN_READ_COILS:
		case	MODBUS$K_FN_READ_DISCRETE_INPUTS:
		case	MODBUS$K_FN_READ_HOLDING_REGISTERS:
		case	MODBUS$K_FN_READ_INPUT_REGISTERS:
		case	MODBUS$K_FN_READ_WRITE_MULTIPLE_REGISTERS:
			l_bcchk = 1;
			break;

		default:
			break;
		}

	/*
	 * Wait for a first octet of the answer
	 */
	if ( 0 > (l_rc = poll(&l_pfd, 1, a_serial->anstmo_msec)) )
		{
		if ( errno != EINTR )
			return	$PUTMSG_FAO(T2R$__TTYSYSERR, a_serial->fd, &a_serial->devname, "poll()", l_rc, errno);
		}
	else if ( !l_rc )
		return	$PUTMSG_FAO(T2R$__NOANSWER, a_serial->fd, &a_serial->devname, a_serial->anstmo_msec);
	else if ( l_pfd.revents & (POLLHUP | POLLERR | POLLNVAL) )
		return	s_tty_lost (a_serial, "poll() hangup", 0);

	/*
	 * An upper limit for the whole frame: we never stay here longer than the answer timeout.
	 */
	clock_gettime(CLOCK_MONOTONIC, &l_now_ts);

	l_deadline_ts.tv_sec = a_serial->anstmo_msec / 1000;
	l_deadline_ts.tv_nsec = (a_serial->anstmo_msec % 1000) * 1000000L;
	__util$add_time (&l_now_ts, &l_deadline_ts, &l_deadline_ts);

	/*
	 * The t3.5 silent interval - it is restarted on every successfully read chunk of the data.
	 */
	__util$add_time (&l_now_ts, &a_serial->inter_pdu_ts, &l_silence_ts);

	l_tmo_msec = 1 + (a_serial->inter_pdu_usec / 1000);			/* At least 1 msec - poll() granularity */

	while ( !g_exit_flag )
		{
		clock_gettime(CLOCK_MONOTONIC, &l_now_ts);

		if ( l_explen && (a_resp_pdu->len >= l_explen) )
			break;							/* The expected length is collected */

		if ( !l_explen && a_resp_pdu->len && (0 < __util$cmp_time (&l_now_ts, &l_silence_ts)) )
			break;							/* t3.5 of silence - the frame is complete */

		if ( 0 < __util$cmp_time (&l_now_ts, &l_deadline_ts) )
			{
			$PUTMSG_FAO(T2R$__FRAMETMO, a_serial->fd, &a_serial->devname, a_serial->anstmo_msec,
				a_resp_pdu->len);
			break;
			}

		if ( 0 >= (l_space = a_resp_pdu->sz - a_resp_pdu->len) )
			{
			$PUTMSG_FAO(T2R$__RXBUFFULL, a_serial->fd, &a_serial->devname, a_resp_pdu->len);
			break;
			}

		if ( 0 > (l_rc = poll(&l_pfd, 1, l_tmo_msec)) )
			{
			if ( errno == EINTR )
				continue;

			return	$PUTMSG_FAO(T2R$__TTYSYSERR, a_serial->fd, &a_serial->devname, "poll()", l_rc, errno);
			}

		if ( !l_rc )
			continue;						/* Nothing yet - let the t3.5 check to decide */

		if ( l_pfd.revents & (POLLHUP | POLLERR | POLLNVAL) )
			return	s_tty_lost (a_serial, "poll() hangup", 0);

		if ( 0 > (l_rc = read(a_serial->fd, a_resp_pdu->data + a_resp_pdu->len, l_space)) )
			{
									/* The port is opened with O_NDELAY: these three
									   errno-s are a normal flow, not a failure	*/
			if ( ((l_errno = errno) == EAGAIN) || (l_errno == EWOULDBLOCK) || (l_errno == EINTR) )
				continue;

			if ( s_tty_gone_errno (l_errno) )
				return	s_tty_lost (a_serial, "read()", l_errno);

			return	$PUTMSG_FAO(T2R$__TTYSYSERR, a_serial->fd, &a_serial->devname, "read()", l_rc, l_errno);
			}

		if ( !l_rc )
			continue;

		a_resp_pdu->len += l_rc;					/* Adjust data counter in the input buffer */

		if ( l_normlen && (a_resp_pdu->len >= 2) )			/* An exception answer is shorter */
			l_explen = (((MODBUS_PDU_T *) a_resp_pdu->data)->fncode & MODBUS$M_FN_EXCEPTION)
				? (int) sizeof(MODBUS_EXC_T) + 2 : l_normlen;

		/*
		 * The byte count of a normal answer to a read: if it is not the one the request asks for, the frame is
		 * collected by the count of the device - no wait for the octets which never come (FRAMETMO), no cut of
		 * a longer frame (CRC16ERR) - and the request fails with BCMISM below: it is often a late answer to an
		 * earlier request, its data must never go to this client as a success (the failure flushes the line).
		 */
		if ( l_bcchk && (a_resp_pdu->len >= MODBUS$SZ_PDUHDR)		/* Only an answer of this unit and function: */
			&& (((MODBUS_PDU_T *) a_resp_pdu->data)->slave == ((const MODBUS_PDU_T *) a_req_pdu->data)->slave)
			&& (((MODBUS_PDU_T *) a_resp_pdu->data)->fncode == ((const MODBUS_PDU_T *) a_req_pdu->data)->fncode) )
			{
			l_bcchk = 0;
			l_bclen = MODBUS$SZ_PDUHDR + ((uint8_t *) a_resp_pdu->data)[2] + 2;

			if ( l_bclen != l_normlen )
				{
				l_bcmism = l_bclen - MODBUS$SZ_PDUHDR - 2;
				l_bcwant = l_normlen - MODBUS$SZ_PDUHDR - 2;
				l_normlen = l_explen = (l_bclen <= MODBUS$SZ_MAXPDU) ? l_bclen : 0;	/* Too long - t3.5 */
				}
			}

		clock_gettime(CLOCK_MONOTONIC, &l_now_ts);			/* Restart the t3.5 silent interval */
		__util$add_time (&l_now_ts, &a_serial->inter_pdu_ts, &l_silence_ts);
		}

	if ( l_explen && (a_resp_pdu->len > l_explen) )				/* A trailing garbage in the last chunk - the */
		a_resp_pdu->len = l_explen;					/* input is flushed before the next request */

	/*
	 * Validate a framing of the has been received data
	 */
	if ( !a_resp_pdu->len )
		return	$PUTMSG_FAO(T2R$__RXNODATA, a_serial->fd, &a_serial->devname);

	if ( (a_resp_pdu->len < MODBUS$SZ_MINRTU) || (a_resp_pdu->len > MODBUS$SZ_MAXPDU) )
		return	$PUTMSG_FAO(T2R$__BADFRAME, a_serial->fd, &a_serial->devname, a_resp_pdu->len,
				MODBUS$SZ_MINRTU, MODBUS$SZ_MAXPDU);

	$RTU_PRINT("Rcvd", a_resp_pdu->data, a_resp_pdu->len, 0);

	/*
	 * Check the CRC16 trailer: the low octet goes first on the wire, so the value is assembled
	 * octet-by-octet - it is neither alignment nor byte order dependent.
	 */
	l_data = (uint8_t *) a_resp_pdu->data;

	l_crc_rcvd = (uint16_t) l_data[a_resp_pdu->len - 2]
		| ((uint16_t) l_data[a_resp_pdu->len - 1] << 8);

	l_crc = s_modbus_crc_calculate (l_data, a_resp_pdu->len - 2);

	if ( l_crc != l_crc_rcvd )
		return	$PUTMSG_FAO(T2R$__CRC16ERR, a_serial->fd, &a_serial->devname, l_crc_rcvd, l_crc);

	/*
	 * Check that the answer belongs to the has been sent request
	 */
	l_req_pdu = (MODBUS_PDU_T *) a_req_pdu->data;
	l_resp_pdu = (MODBUS_PDU_T *) a_resp_pdu->data;

	if ( (l_req_pdu->slave != l_resp_pdu->slave)
		|| (l_req_pdu->fncode != (l_resp_pdu->fncode & (~MODBUS$M_FN_EXCEPTION))) )
		return	$PUTMSG_FAO(T2R$__RESPMISM, a_serial->fd, &a_serial->devname, l_req_pdu->slave, l_resp_pdu->slave,
				l_req_pdu->fncode, l_resp_pdu->fncode);

	if ( 0 <= l_bcmism )							/* A whole valid frame, but not for this request */
		return	$PUTMSG_FAO(T2R$__BCMISM, a_serial->fd, &a_serial->devname, l_bcmism, l_bcwant);

	/*
	 * A write is answered by the echo of its address and value/quantity (4 octets after the
	 * function code). The fields are assembled octet-by-octet: they are at odd offsets.
	 */
	if ( !(l_resp_pdu->fncode & MODBUS$M_FN_EXCEPTION) )
		{
		switch ( l_req_pdu->fncode )
			{
			case	MODBUS$K_FN_WRITE_SINGLE_COIL:
			case	MODBUS$K_FN_WRITE_SINGLE_REGISTER:
			case	MODBUS$K_FN_WRITE_MULTIPLE_COILS:
			case	MODBUS$K_FN_WRITE_MULTIPLE_REGISTERS:
				if ( (a_resp_pdu->len - 2 < (int) sizeof(MODBUS_REQ_T)) || (a_req_pdu->len < (int) sizeof(MODBUS_REQ_T)) )
					return	$PUTMSG_FAO(T2R$__ECHOSHORT, a_serial->fd, &a_serial->devname, a_resp_pdu->len - 2,
							a_req_pdu->len, (int) sizeof(MODBUS_REQ_T));

				if ( memcmp(a_resp_pdu->data, a_req_pdu->data, sizeof(MODBUS_REQ_T)) )
					{
					const uint8_t	*l_rq = (const uint8_t *) a_req_pdu->data;

					return	$PUTMSG_FAO(T2R$__ECHOMISM, a_serial->fd, &a_serial->devname,
							(l_data[2] << 8) | l_data[3], (l_data[4] << 8) | l_data[5],
							(l_rq[2] << 8) | l_rq[3], (l_rq[4] << 8) | l_rq[5]);
					}
				break;

			default:
				break;
			}
		}

	a_resp_pdu->len -= 2;							/* Reduce a length of data for CRC16 */

	return	STS$K_SUCCESS;
}


/*
 *   DESCRIPTION: Translate a line rate to its termios representation.
 *
 *   INPUTS:
 *	a_speed:	A data speed in bauds
 *
 *   OUTPUTS:
 *	a_bits:		The B<n> constant
 *
 *   RETURNS:
 *	STS$K_SUCCESS, STS$K_ERROR - not a line rate of this build
 */
static	int s_tty_speed_lookup (
		int	a_speed,
		speed_t	*a_bits
			)
{
speed_t l_speed;

	switch (a_speed)
		{
		#if defined(B50)
		case 50:	l_speed = B50;		break;
		#endif

		#if defined(B75)
		case 75:	l_speed = B75;		break;
		#endif

		#if defined(B110)
		case 110:	l_speed = B110;		break;
		#endif

		#if defined(B134)
		case 134:	l_speed = B134;		break;
		#endif

		#if defined(B150)
		case 150:	l_speed = B150;		break;
		#endif

		#if defined(B200)
		case 200:	l_speed = B200;		break;
		#endif

		#if defined(B300)
		case 300:	l_speed = B300;		break;
		#endif

		#if defined(B600)
		case 600:	l_speed = B600;		break;
		#endif

		#if defined(B1200)
		case 1200:	l_speed = B1200;	break;
		#endif

		#if defined(B1800)
		case 1800:	l_speed = B1800;	break;
		#endif

		#if defined(B2400)
		case 2400:	l_speed = B2400;	break;
		#endif

		#if defined(B4800)
		case 4800:	l_speed = B4800;	break;
		#endif

		#if defined(B7200)
		case 7200:	l_speed = B7200;		break;
		#endif

		#if defined(B9600)
		case 9600:	l_speed = B9600;	break;
		#endif

		#if defined(B12000)
		case 12000:	l_speed = B12000;	break;
		#endif

		#if defined(B14400)
		case 14400:	l_speed = B14400;	break;
		#endif

		#if defined(B19200)
		case 19200:	l_speed = B19200;	break;
		#elif defined(EXTA)
		case 19200:	l_speed = EXTA;		break;
		#endif

		#if defined(B38400)
		case 38400:	l_speed = B38400;	break;
		#elif defined(EXTB)
		case 38400:	l_speed = EXTB;		break;
		#endif

		#if defined(B57600)
		case 57600:	l_speed = B57600;	break;
		#endif

		#if defined(B115200)
		case 115200:	l_speed = B115200;	break;
		#endif

		#if defined(B230400)
		case 230400:	l_speed = B230400;	break;
		#endif

		#if defined(B460800)
		case 460800:	l_speed = B460800;	break;
		#endif

		#if defined(B500000)
		case 500000:	l_speed = B500000;	break;
		#endif

		#if defined(B576000)
		case 576000:	l_speed = B576000;	break;
		#endif

		#if defined(B921600)
		case 921600:	l_speed = B921600;	break;
		#endif

		#if defined(B1000000)
		case 1000000:	l_speed = B1000000;	break;
		#endif

		#if defined(B1152000)
		case 1152000:	l_speed = B1152000;	break;
		#endif

		#if defined(B1500000)
		case 1500000:	l_speed = B1500000;	break;
		#endif

		#if defined(B2000000)
		case 2000000:	l_speed = B2000000;	break;
		#endif

		#if defined(B2500000)
		case 2500000:	l_speed = B2500000;	break;
		#endif

		#if defined(B3000000)
		case 3000000:	l_speed = B3000000;	break;
		#endif

		#if defined(B3500000)
		case 3500000:	l_speed = B3500000;	break;
		#endif

		#if defined(B4000000)
		case 4000000:	l_speed = B4000000;	break;
		#endif

		default:
			return	STS$K_ERROR;
		}

	*a_bits = l_speed;

	return	STS$K_SUCCESS;
}


/*
 *   DESCRIPTION: Is a speed one of the line rates of this build? For the check of <chars> (T2R-MAIN).
 *
 *   INPUTS:
 *	a_speed:	A data speed in bauds
 *
 *   RETURNS:
 *	1 - yes, 0 - no
 */
int	t2r$tty_speed_ok (
		int	a_speed
			)
{
speed_t	l_bits;

	return	1 & s_tty_speed_lookup(a_speed, &l_bits);
}


/*
 *   DESCRIPTION: Translate line rate to internal representative. In error case return <B9600>
 *
 *   INPUTS:
 *	a_speed:	A data speed in bauds
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	<line_speed>
 */
static	speed_t s_tty_speed2bits(int a_speed)
{
speed_t l_speed;

	if ( 1 & s_tty_speed_lookup(a_speed, &l_speed) )
		return	l_speed;

	$PUTMSG_FAO(T2R$__BADSPEED, a_speed);

	return	B9600;
}

/*
 *   DESCRIPTION: Close the serial device: restore the terminal attributes which has been saved
 *	at the open time, close the descriptor. A not opened device is silently ignored.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line; .fd - descriptor, .savedtios - the terminal
 *			attributes as they were before s_tty_open()
 *
 *   OUTPUTS:
 *	a_serial:	.fd is closed and set to -1 (left untouched if it is not a TTY)
 *
 *   RETURNS:
 *	STS$K_SUCCESS	- a tcsetattr(TCSAFLUSH) failure is signalled only (DEVSYSERR)
 *	T2R$__NOTTTY	- the descriptor is not a TTY, nothing is closed
 */
static int s_tty_close (
	T2R$_SERIAL	*a_serial
		)
{
int	l_rc;

	if (a_serial->fd < 0)
		return	STS$K_SUCCESS;

	if ( !(l_rc = isatty(a_serial->fd)) )
		return	$PUTMSG_FAO(T2R$__NOTTTY, a_serial->fd, l_rc, &a_serial->devname);

	if ( 0 > (l_rc = tcsetattr(a_serial->fd, TCSAFLUSH, &a_serial->savedtios)))
		$PUTMSG_FAO(T2R$__DEVSYSERR, &a_serial->devname, "tcsetattr()", l_rc, errno);

	close(a_serial->fd);
	a_serial->fd = -1;


	return	STS$K_SUCCESS;
}





/*
 *   DESCRIPTION: Open (O_RDWR|O_NOCTTY|O_NDELAY|O_EXCL|O_CLOEXEC) and set up a serial port for
 *	the RTU communications: the configured rate/data bits (5..8)/parity/stop bits, the flow
 *	control of .flow (NONE, XON/XOFF, RTS/CTS), raw non-canonical I/O, VMIN = VTIME = 0. If HAVE_TIOCRS485
 *	is defined and T2R$M_SERIAL_RS485 is set, the RS-485 mode is switched on by TIOCGRS485 +
 *	TIOCSRS485; a failure there is not fatal (RS485OFF, the flag is cleared). The input is
 *	binary-clean (no CR/NL translation, no stripping/marking). At the end the line settles for
 *	T2R$K_SETTLE_MSEC and both queues are flushed.
 *	Stolen and adopted from LIBMODBUS\MODBUS-RTU.C.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line; .devname and the line parameters (.baud,
 *			.databits, .parity, .stopbits, .flow, .flags) must be filled by the caller
 *	a_quiet:	1 - the failures are not signalled (the periodic reopen of an absent device)
 *
 *   OUTPUTS:
 *	a_serial:	.fd - a descriptor of the has been opened device (-1 on a failure),
 *			.savedtios - the original terminal attributes to be restored at close,
 *			.tios - the applied (working) terminal attributes,
 *			.flags - T2R$M_SERIAL_RS485 is cleared if the RS-485 mode cannot be set
 *
 *   RETURNS:
 *	STS$K_SUCCESS
 *	T2R$__DEVOPNERR	- open() failed
 *	T2R$__DEVSYSERR	- tcgetattr()/cfset*speed()/tcsetattr() failed (the descriptor is closed)
 */
static int s_tty_open (
			       T2R$_SERIAL	*a_serial,
				int		a_quiet
			       )
{
speed_t l_speed = -1;
int	l_flags = 0, l_rc, l_err;
struct termios l_tios;
struct timespec l_settle_ts = {.tv_nsec = T2R$K_SETTLE_MSEC * 1000000L};

	l_flags = O_RDWR | O_NOCTTY | O_NDELAY | O_EXCL;

#ifdef O_CLOEXEC
	l_flags |= O_CLOEXEC;
#endif

	if ( 0 > (a_serial->fd = open($ASCPTR(&a_serial->devname), l_flags)) )	/* sts is NUL-terminated */
		return	a_serial->openerr = l_err = errno, $SIGQ(a_quiet, T2R$__DEVOPNERR, &a_serial->devname, l_err);

	a_serial->usbser = s_tty_is_usbserial (a_serial->fd);
	memset(&a_serial->savedtios, 0, sizeof(struct termios));

	if ( (l_rc = tcgetattr(a_serial->fd , &a_serial->savedtios)) )		/* ENOTTY: not a serial port */
		return	a_serial->openerr = l_err = errno, close(a_serial->fd), a_serial->fd = -1,
			$SIGQ(a_quiet, T2R$__DEVSYSERR, &a_serial->devname, "tcgetattr()", l_rc, l_err);

	a_serial->tios = a_serial->savedtios;						/* Make local copy */



	/*
	 * Set the baud rate
	 */
	l_speed = s_tty_speed2bits (a_serial->baud);					/* Translate bauds to internal representative */

	if ( 0 > ( l_rc = cfsetispeed(&a_serial->tios, l_speed)) )			/* Set line rate */
		return	a_serial->openerr = l_err = errno, close(a_serial->fd ), a_serial->fd = -1,
			$SIGQ(a_quiet, T2R$__DEVSYSERR, &a_serial->devname, "cfsetispeed()", l_rc, l_err);

	if ( 0 > ( l_rc = cfsetospeed(&a_serial->tios, l_speed)) )			/* Set line rate */
		return	a_serial->openerr = l_err = errno, close(a_serial->fd ), a_serial->fd = -1,
			$SIGQ(a_quiet, T2R$__DEVSYSERR, &a_serial->devname, "cfsetospeed()", l_rc, l_err);


	/* C_CFLAG      Control options
	   CLOCAL       Local line - do not change "owner" of port
	   CREAD        Enable receiver
	*/
	a_serial->tios.c_cflag |= (CREAD | CLOCAL);

	/* CSIZE, HUPCL, CRTSCTS (hardware flow control) */

	/* Set data bits (5, 6, 7, 8 bits)
	CSIZE        Bit mask for data bits
	*/
	a_serial->tios.c_cflag &= ~CSIZE;

	switch (a_serial->databits)							/* Translate databits to internal representative */
		{
		case 5:	a_serial->tios.c_cflag |= CS5;	break;
		case 6:	a_serial->tios.c_cflag |= CS6;	break;
		case 7:	a_serial->tios.c_cflag |= CS7;	break;

		case 8:
		default:
		a_serial->tios.c_cflag |= CS8;	break;
		}

	/* Stop bit (1 or 2) */
	if (a_serial->stopbits == 1)
		a_serial->tios.c_cflag &=~ CSTOPB;	/* 1 */
	else	a_serial->tios.c_cflag |= CSTOPB;	/* 2 */


	/* PARENB       Enable parity bit
	   PARODD       Use odd parity instead of even */
	if (a_serial->parity == 'N')
		{ /* None */ a_serial->tios.c_cflag &=~ PARENB;   }
	else if (a_serial->parity == 'E')
		{/* Even */
		a_serial->tios.c_cflag |= PARENB;
		a_serial->tios.c_cflag &=~ PARODD;
		}
	else	{ /* Odd */
		a_serial->tios.c_cflag |= PARENB;
		a_serial->tios.c_cflag |= PARODD;
		}

	if (a_serial->parity == 'N')
		a_serial->tios.c_iflag &= ~INPCK;
	else	a_serial->tios.c_iflag |= INPCK;


	/* Raw input */
	a_serial->tios.c_lflag &= ~(ICANON | ECHO | ECHOE | ECHONL | ISIG | IEXTEN);

	/* Binary-clean input: no CR/NL translation, no 8th bit stripping, no BREAK/parity marking */
	a_serial->tios.c_iflag &= ~(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL);

	/*
	 * The flow control of <flow>. Both kinds are cleared first: an inherited CRTSCTS with CTS low lets
	 * nothing out. RTS/CTS: the kernel holds the output while CTS is low (s_tty_tx_drain() limits that
	 * wait, a RAW write() gets EAGAIN once the driver buffer is full - the relay stalls) and drops RTS when its input buffer fills up. XON/XOFF: IXON
	 * - the output stops on XOFF and goes on with XON only (no IXANY), IXOFF - the kernel sends XOFF/XON
	 * for its input buffer; the two characters are set explicitly, an inherited VSTART/VSTOP may differ.
	 */
	a_serial->tios.c_cflag &= ~CRTSCTS;
	a_serial->tios.c_iflag &= ~(IXON | IXOFF | IXANY);

	if ( a_serial->flow == T2R$K_FLOW_RTSCTS )
		a_serial->tios.c_cflag |= CRTSCTS;
	else if ( a_serial->flow == T2R$K_FLOW_XONXOFF )
		{
		a_serial->tios.c_iflag |= (IXON | IXOFF);
		a_serial->tios.c_cc[VSTART] = 0x11;						/* DC1, XON	*/
		a_serial->tios.c_cc[VSTOP] = 0x13;						/* DC3, XOFF	*/
		}

	/* Raw output */
	a_serial->tios.c_oflag &=~ OPOST;

	/* Unused because we use open with the NDELAY option */
	a_serial->tios.c_cc[VMIN] = 0;
	a_serial->tios.c_cc[VTIME] = 0;

	if ( tcsetattr(a_serial->fd, TCSANOW, &a_serial->tios) < 0 )
		return	a_serial->openerr = l_err = errno, close(a_serial->fd), a_serial->fd = -1,
			$SIGQ(a_quiet, T2R$__DEVSYSERR, &a_serial->devname, "tcsetattr()", -1, l_err);

	/*
	 * tcsetattr() succeeds when ANY of the changes is taken, so CRTSCTS is read back: a driver may refuse
	 * the hardware handshake (IXON/IXOFF are kept by the line discipline whatever the driver does). Not
	 * fatal, the line works without the flow control.
	 */
	if ( (a_serial->flow == T2R$K_FLOW_RTSCTS) && !tcgetattr(a_serial->fd, &l_tios) && !(l_tios.c_cflag & CRTSCTS) )
		{
		a_serial->tios.c_cflag &= ~CRTSCTS;						/* CTS does not count, see s_tty_cts_off() */
		$PUTMSG_FAO(T2R$__FLOWNOTSET, &a_serial->devname, "RTS/CTS");
		}


#ifdef HAVE_TIOCRS485
	if (a_serial->flags & T2R$M_SERIAL_RS485)
		{
		struct serial_rs485 rs485conf = {0};

		$IFTRACE(g_trace, "Trying to enable RS-485 support for %.*s", $ASC(&a_serial->devname));

		if ( 0 > (l_rc = ioctl(a_serial->fd, TIOCGRS485, &rs485conf)) )
			{
			a_serial->flags &=  ~T2R$M_SERIAL_RS485;
			$PUTMSG_FAO(T2R$__RS485OFF, &a_serial->devname, "TIOCGRS485", l_rc, errno);
			}
		else	{
			rs485conf.flags |= SER_RS485_ENABLED;

			if ( 0 > (l_rc = ioctl(a_serial->fd, TIOCSRS485, &rs485conf)) )	/* Set, not Get */
				{
				a_serial->flags &=  ~T2R$M_SERIAL_RS485;
				$PUTMSG_FAO(T2R$__RS485OFF, &a_serial->devname, "TIOCSRS485", l_rc, errno);
				}
			else	$PUTMSG_FAO(T2R$__RS485ON, &a_serial->devname);
			}

		}
#endif /* HAVE_TIOCRS485 */

	/*
	 * Let the line settle (an USB-to-serial adapter, the RS-485 transceiver direction) and drop
	 * whatever has come in or is still queued from the time before the set up.
	 */
	nanosleep(&l_settle_ts, NULL);
	tcflush(a_serial->fd, TCIOFLUSH);

	a_serial->openerr = 0;

	return	STS$K_SUCCESS;
}








/*
 *   DESCRIPTION: Discard the output which has not left the port. A driver with a .flush_buffer (an UART)
 *	drops its queue by tcflush(TCOFLUSH); a FIFO of the chip may keep its octets, that is not looked at.
 *	usb-serial has none - the call succeeds and discards nothing; the data sits in the queue of the kernel, in the USB transfers on the way and in the adapter itself (not
 *	shown by TIOCOUTQ). Only the last close of the port kills the transfers and empties the queue, and
 *	the open of an FTDI resets the adapter (other chips: not tried, theirs may keep what they have). A
 *	usb-serial port with a flow control is closed with closing_wait = NONE (else
 *	the close waits up to 30 sec; CAP_SYS_ADMIN is needed) and opened again. HUPCL is off meanwhile: the
 *	close does not drop DTR/RTS of an FTDI, the saved attributes and the closing_wait are put back (not if the
 *	port has not opened again). Must be called
 *	under the device lock.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line
 *
 *   OUTPUTS:
 *	a_serial:	.fd, .tios - of the reopened port; see s_tty_lost() if it cannot be opened
 *
 *   RETURNS:
 *	STS$K_SUCCESS	- discarded, as far as the driver does it
 *	T2R$__TXNOPURGE	- cannot be discarded (signalled), the port is as it was, or reopened; TIOCEXCL tells that: it
 *			  lives as long as the tty, and is gone after the last close only
 *	T2R$__DEVLOST	- the port has not opened again
 */
static int	s_tty_tx_purge (
		T2R$_SERIAL	*a_serial
		)
{
int	l_rc;
#ifndef	__APPLE__
int	l_fd, l_excl = 0;
unsigned short l_closing_wait;
struct serial_struct l_ser = {0};
struct termios	l_saved = a_serial->savedtios, l_tios = a_serial->tios;
#endif

	if ( 0 > (l_rc = tcflush(a_serial->fd, TCOFLUSH)) )
		return	s_tty_gone_errno (l_rc = errno) ? s_tty_lost (a_serial, "tcflush()", l_rc)
			: (int) $PUTMSG_FAO(T2R$__TXNOPURGE, a_serial->fd, &a_serial->devname, "tcflush()", l_rc);

	if ( !a_serial->usbser )
		return	STS$K_SUCCESS;

#ifdef	__APPLE__
	return	STS$K_SUCCESS;							/* .usbser is never set on macOS (no sysfs) */
#else

	/* No flow control: nothing but a hung adapter holds the output, and reopening a hung one takes long */
	if ( !(a_serial->tios.c_cflag & CRTSCTS) && !(a_serial->tios.c_iflag & IXON) )
		return	$PUTMSG_FAO(T2R$__TXNOPURGE, a_serial->fd, &a_serial->devname, "no flow control, the port is not reopened", 0);

	if ( 0 > ioctl(a_serial->fd, TIOCGSERIAL, &l_ser) )
		return	s_tty_gone_errno (l_rc = errno) ? s_tty_lost (a_serial, "ioctl(TIOCGSERIAL)", l_rc)
			: (int) $PUTMSG_FAO(T2R$__TXNOPURGE, a_serial->fd, &a_serial->devname, "ioctl(TIOCGSERIAL)", l_rc);

	l_closing_wait = l_ser.closing_wait;
	l_ser.closing_wait = ASYNC_CLOSING_WAIT_NONE;

	if ( 0 > ioctl(a_serial->fd, TIOCSSERIAL, &l_ser) )
		return	s_tty_gone_errno (l_rc = errno) ? s_tty_lost (a_serial, "ioctl(TIOCSSERIAL)", l_rc)
			: (int) $PUTMSG_FAO(T2R$__TXNOPURGE, a_serial->fd, &a_serial->devname, "ioctl(TIOCSSERIAL)", l_rc);

	/* A driver may take the call and ignore .closing_wait: close() would hold the line up to 30 sec */
	if ( ioctl(a_serial->fd, TIOCGSERIAL, &l_ser) || (l_ser.closing_wait != ASYNC_CLOSING_WAIT_NONE) )
		return	$PUTMSG_FAO(T2R$__TXNOPURGE, a_serial->fd, &a_serial->devname, "the driver does not take closing_wait", 0);

	if ( 0 > (l_rc = ioctl(a_serial->fd, TIOCEXCL)) )				/* A mark of this tty, see the check after the open */
		$PUTMSG_FAO(T2R$__TTYSYSWRN, a_serial->fd, &a_serial->devname, "ioctl(TIOCEXCL)", l_rc, errno);

	/* Can it be opened again (EBUSY by the mark without CAP_SYS_ADMIN, EMFILE)? Asked while it is still open */
	if ( 0 > (l_fd = open($ASCPTR(&a_serial->devname), O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC)) )
		{
		l_rc = errno;

		ioctl(a_serial->fd, TIOCNXCL);

		l_ser.closing_wait = l_closing_wait;

		if ( 0 > ioctl(a_serial->fd, TIOCSSERIAL, &l_ser) )
			$PUTMSG_FAO(T2R$__TTYSYSWRN, a_serial->fd, &a_serial->devname, "ioctl(TIOCSSERIAL)", -1, errno);

		return	s_tty_gone_errno (l_rc) ? s_tty_lost (a_serial, "open()", l_rc)
			: (int) $PUTMSG_FAO(T2R$__TXNOPURGE, a_serial->fd, &a_serial->devname, "open()", l_rc);
		}

	close(l_fd);

	l_tios.c_cflag &= ~HUPCL;

	if ( 0 > tcsetattr(a_serial->fd, TCSANOW, &l_tios) )				/* Not fatal: DTR/RTS blink */
		$PUTMSG_FAO(T2R$__TTYSYSWRN, a_serial->fd, &a_serial->devname, "tcsetattr()", -1, errno);

	close(a_serial->fd);
	a_serial->fd = -1;

	if ( !(1 & s_tty_open (a_serial, OPEN$K_QUIET)) )
		return	s_tty_lost (a_serial, "open() after the purge", a_serial->openerr);

	/* s_tty_open() has saved our own attributes: those of before the gateway are put back */
	a_serial->savedtios = l_saved;

	if ( l_saved.c_cflag & HUPCL )
		{
		a_serial->tios.c_cflag |= HUPCL;

		if ( 0 > tcsetattr(a_serial->fd, TCSANOW, &a_serial->tios) )
			$PUTMSG_FAO(T2R$__TTYSYSWRN, a_serial->fd, &a_serial->devname, "tcsetattr()", -1, errno);
		}

	/* The serial_struct is read again: the open could change the other fields */
	if ( !ioctl(a_serial->fd, TIOCGSERIAL, &l_ser) )
		{
		l_ser.closing_wait = l_closing_wait;

		if ( 0 > (l_rc = ioctl(a_serial->fd, TIOCSSERIAL, &l_ser)) )
			$PUTMSG_FAO(T2R$__TTYSYSWRN, a_serial->fd, &a_serial->devname, "ioctl(TIOCSSERIAL)", l_rc, errno);
		}

	/*
	 * The mark is still there: it was not the last close, another process has the port open, nothing is
	 * discarded (TIOCOUTQ does not tell: it does not count what the adapter has taken).
	 */
	if ( !ioctl(a_serial->fd, TIOCGEXCL, &l_excl) && l_excl )
		{
		ioctl(a_serial->fd, TIOCNXCL);

		return	$PUTMSG_FAO(T2R$__TXNOPURGE, a_serial->fd, &a_serial->devname, "the port is open by another process", 0);
		}

	return	STS$K_SUCCESS;
#endif
}


/*
 *   DESCRIPTION: Discard what the previous RAW sessions have left in an usb-serial port, at the start of the
 *	next one. The octets may sit in the adapter while CTS is off (TIOCOUTQ does not count them),
 *	tcflush() of such a port discards nothing, and they would go out before the data of the new client.
 *	While CTS is on nothing is done: they go out; .raw_left stays, CTS may go off before they are out.
 *	A device may drop CTS for a moment, so it has the answer timeout (T2R$K_RAW_LEFT_MSEC at most) since
 *	the end of that session to raise it; a later session does not wait. The sessions which have come before
 *	the end of a wait go on behind it at once (.raw_wait), or the waits of frequent reconnects would add up:
 *	what one of them leaves is not discarded, it goes out before the data of the next of them. A new
 *	client which goes away or is taken over does not end the wait: the tail of the previous one would lose its time. The line is not
 *	read during the wait, its input is kept by the kernel (the purge drops it). An XON/XOFF stop is not
 *	seen here. Must be called under the device lock.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line: .usbser, .raw_left, .raw_end, .raw_wait, .anstmo_msec
 *	a_start_ts:	CLOCK_MONOTONIC of the start of the new session, before it has got the line
 *
 *   IMPLICIT INPUTS:
 *	g_exit_flag
 *
 *   OUTPUTS:
 *	a_serial:	.raw_left = 0 after the purge, .raw_wait; see s_tty_tx_purge()
 *
 *   RETURNS:
 *	STS$K_SUCCESS	- nothing is left, or it goes out, or the gateway is stopping
 *	otherwise	- the status of s_tty_tx_purge()
 */
static int	s_tty_raw_leftover (
		T2R$_SERIAL	*a_serial,
	const struct timespec	*a_start_ts
		)
{
int	l_rc = STS$K_SUCCESS, l_msec, l_waited = 0;
struct timespec	l_now_ts, l_end_ts, l_tmo_ts, l_step_ts = {.tv_nsec = T2R$K_CTS_STEP_MSEC * 1000000L};

	if ( !a_serial->raw_left || !a_serial->usbser )
		return	STS$K_SUCCESS;

	if ( 0 >= __util$cmp_time (a_start_ts, &a_serial->raw_wait) )	/* Has come before its end */
		return	STS$K_SUCCESS;

	l_msec = $MIN(a_serial->anstmo_msec, T2R$K_RAW_LEFT_MSEC);
	l_tmo_ts.tv_sec = l_msec / 1000;
	l_tmo_ts.tv_nsec = (l_msec % 1000) * 1000000L;

	__util$add_time (&a_serial->raw_end, &l_tmo_ts, &l_end_ts);

	while ( !g_exit_flag && s_tty_cts_off (a_serial) )
		{
		clock_gettime(CLOCK_MONOTONIC, &l_now_ts);

		if ( 0 < __util$cmp_time (&l_now_ts, &l_end_ts) )
			{
			if ( 1 & (l_rc = s_tty_tx_purge (a_serial)) )			/* A failure is signalled inside */
				a_serial->raw_left = 0;

			break;
			}

		nanosleep(&l_step_ts, NULL);
		l_waited = 1;
		}

	if ( l_waited )
		clock_gettime(CLOCK_MONOTONIC, &a_serial->raw_wait);

	return	l_rc;
}


/*
 *   DESCRIPTION: Form a MODBUS exception answer PDU for the has been failed request: the slave
 *	address is copied from the request, the function code is marked by the exception flag
 *	(bit 7), the exception code is put into the data part.
 *
 *   INPUTS:
 *	a_req_dsc:	A descriptor of the request PDU
 *	a_excode:	A MODBUS exception code (MODBUS$K_EXCEPTION_* constants)
 *
 *   OUTPUTS:
 *	a_resp_dsc:	A descriptor to accept the has been formed exception PDU (3 octets)
 *
 *   RETURNS:
 *	STS$K_SUCCESS (always)
 */
static inline int s_make_exception_resp (
		     void	*a_req_dsc,
		     void	*a_resp_dsc,
		uint8_t		a_excode
		)
{
T2R$_DESC	*l_req_dsc = a_req_dsc, *l_resp_dsc = a_resp_dsc;
MODBUS_PDU_T	*l_req_pdu = (MODBUS_PDU_T *) l_req_dsc->data;
MODBUS_EXC_T	*l_resp_pdu = (MODBUS_EXC_T *) l_resp_dsc->data;

	l_resp_pdu->slave = l_req_pdu->slave;
	l_resp_pdu->fncode = l_req_pdu->fncode | MODBUS$M_FN_EXCEPTION;		/* Set error indicator */
	l_resp_pdu->excode = a_excode;						/* Put error code */

	l_resp_dsc->len = 3;

	return	STS$K_SUCCESS;
}








/*
 *   DESCRIPTION: Put a 16 bits word into the buffer in the Network Byte Order (Big Endian),
 *	advance the buffer pointer to the next position.
 *
 *   INPUTS:
 *	a_buf:		An address of the current position in the output buffer
 *	a_word16:	A value to be stored
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	An address of the next position in the output buffer
 */
static inline uint8_t * s_put_be16 (
		uint8_t		*a_buf,
		uint16_t	a_word16
		)
{
	a_buf[0] = (uint8_t) (a_word16 >> 8);					/* Byte by byte: <a_buf> is at an odd */
	a_buf[1] = (uint8_t) a_word16;						/* offset, MIPS traps a 16 bits store there */

	return	(a_buf + 2);
}


/*
 *   DESCRIPTION: Form an answer PDU with the local Time Stamp - a "pseudo device" feature.
 *	Depending on the has been requested quantity of registers the answer is:
 *	4..7 registers - seconds (64 bits, MSW first, 4 registers only), 8 - + nanoseconds
 *	(64 bits, MSW first), 9 - + the local timezone offset in signed minutes. The time is
 *	taken from CLOCK_REALTIME_COARSE (the nanoseconds have a jiffy resolution).
 *
 *   INPUTS:
 *	a_req_dsc:	A descriptor of the request PDU
 *
 *   OUTPUTS:
 *	a_resp_dsc:	A descriptor to accept the answer PDU
 *
 *   RETURNS:
 *	STS$K_SUCCESS
 *	STS$K_ERROR	- the requested quantity is out of the 4..9 range
 */
static int s_add_ts_to_pdu (
		void	*a_req_dsc,
		void	*a_resp_dsc
		)
{
T2R$_DESC *l_req_dsc = a_req_dsc, *l_resp_dsc = a_resp_dsc;
MODBUS_REQ_T	*l_req_pdu;
MODBUS_RESP_T	*l_resp_pdu;
int	l_nr_regs;
struct timespec l_now;
struct tm l_tm = {0};
uint8_t		*l_valptr;

	l_req_pdu = (MODBUS_REQ_T *) l_req_dsc->data;
	l_resp_pdu = (MODBUS_RESP_T *) l_resp_dsc->data;

	l_nr_regs = ntohs(l_req_pdu->qty);

	if ( (l_nr_regs < 4) || (l_nr_regs > (4 + 4 + 1) ))
	     return	STS$K_ERROR;


	l_resp_dsc->len = MODBUS$SZ_PDUHDR;						/* Preset PDU length */
	l_resp_pdu->slave = l_req_pdu->slave;						/* Copy Slave and Function code from original request */
	l_resp_pdu->fncode = l_req_pdu->fncode;
	l_resp_pdu->bc = 0;

	l_valptr = (uint8_t *) l_resp_pdu->val;							/* Set <l_valptr> to PDU's data part */


	clock_gettime(CLOCK_REALTIME_COARSE, &l_now);

	if (  l_nr_regs >= 4 )
		{
		/*
		 * A 64 bits count of seconds is packed into 4x16 bits registers, the most significant
		 * word goes first: R0 = bits 63..48, R1 = 47..32, R2 = 31..16, R3 = 15..0
		 */
		l_valptr = s_put_be16(l_valptr, (uint16_t) ((int64_t) l_now.tv_sec >> 48));	/* R0 */
		l_valptr = s_put_be16(l_valptr, (uint16_t) ((int64_t) l_now.tv_sec >> 32));	/* R1 */
		l_valptr = s_put_be16(l_valptr, (uint16_t) ((int64_t) l_now.tv_sec >> 16));	/* R2 */
		l_valptr = s_put_be16(l_valptr, (uint16_t) ((int64_t) l_now.tv_sec));		/* R3 */

		l_resp_dsc->len += (4 * 2);						/* Adjust size of data to 4xbe16 */
		l_resp_pdu->bc += (4 * 2);
		}

	if (  l_nr_regs >= (4 + 4) )
		{
		/* A 64 bits count of nanoseconds is packed by the same rule: R4 = 63..48 ... R7 = 15..0 */
		l_valptr = s_put_be16(l_valptr, (uint16_t) ((int64_t) l_now.tv_nsec >> 48));	/* R4 */
		l_valptr = s_put_be16(l_valptr, (uint16_t) ((int64_t) l_now.tv_nsec >> 32));	/* R5 */
		l_valptr = s_put_be16(l_valptr, (uint16_t) ((int64_t) l_now.tv_nsec >> 16));	/* R6 */
		l_valptr = s_put_be16(l_valptr, (uint16_t) ((int64_t) l_now.tv_nsec));		/* R7 */

		l_resp_dsc->len += (4 * 2);						/* Adjust size of data to 4xbe16 */
		l_resp_pdu->bc += (4 * 2);
		}

	if (  l_nr_regs == (4 + 4 + 1) )
		{
		localtime_r(&l_now.tv_sec, &l_tm);

		/*
		 * The offset is reported in MINUTES to fit the +-840 range into a signed 16 bits value:
		 * an offset in seconds (up to +-50400) does not fit into int16_t.
		 */
		l_valptr = s_put_be16(l_valptr, (uint16_t) (int16_t) (l_tm.tm_gmtoff / 60));	/* R8 */

		l_resp_dsc->len += (1 * 2);						/* Adjust size of data to 1xbe16 */
		l_resp_pdu->bc += (1 * 2);
		}


	return	STS$K_SUCCESS;
}




/*
 *   DESCRIPTION: Under the device lock, open and set up the serial line if it is not initialized
 *	yet; on success the state becomes READY and DEVREADY is signalled. An already initialized
 *	device is left as is (DEVINIT). A device which cannot be used (s_tty_unusable_errno(): no access
 *	rights, not a terminal, a wrong path) is returned as is: the state stays IDLE and the caller
 *	does not start the TCP port (TGTOPNERR). Any other failure (the USB adapter is not plugged in
 *	yet, the port is busy, the adapter is still enumerating) is taken as absent: the state becomes
 *	READY with .nodev set, DEVABSENT is signalled, the device is reopened by s_tty_reopen() later.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line
 *
 *   OUTPUTS:
 *	a_serial:	.state = READY; .fd/.savedtios/.tios/.flags - see s_tty_open(); .nodev,
 *			.reopen_ts - for an absent device
 *
 *   RETURNS:
 *	T2R$__DEVINIERR	- the device lock is not taken
 *	T2R$__DEVINIT	- the device is already initialized (a success-level code)
 *	T2R$__DEVABSENT	- the device is not there now, it will be retried (a warning)
 *	otherwise	- the s_tty_open() status: DEVOPNERR, DEVSYSERR - the device cannot be used
 */
int	t2r$tty_open (
			       T2R$_SERIAL	*a_serial
			       )
{
int	l_rc, l_waited;

	if ( !(1 & s_tty_lock (a_serial, -1, &l_waited)) )
		return	$PUTMSG_FAO(T2R$__DEVINIERR, &a_serial->devname);

	if ( a_serial->state > T2R$K_STATE_IDLE )
		l_rc = $PUTMSG_FAO(T2R$__DEVINIT, &a_serial->devname);
	else if ( 1 & (l_rc = s_tty_open (a_serial, OPEN$K_NOQUIET /* Enable diagnostic messages */ )) )
		{
		a_serial->state = T2R$K_STATE_READY;
		$PUTMSG_FAO(T2R$__DEVREADY, &a_serial->devname, a_serial->baud, a_serial->anstmo_msec,
			a_serial->inter_pdu_usec);
		}
	else if ( s_tty_unusable_errno (a_serial->openerr) )
		;									/* Cannot be used: the s_tty_open() status */
	else	{									/* Absent: the listener works, the device */
		struct timespec l_now_ts;						/* is reopened by s_tty_reopen()		*/

		a_serial->state = T2R$K_STATE_READY;
		a_serial->nodev = 1;

		clock_gettime(CLOCK_MONOTONIC, &l_now_ts);
		__util$add_time (&l_now_ts, &s_reopen_ts, &a_serial->reopen_ts);

		l_rc = $PUTMSG_FAO(T2R$__DEVABSENT, &a_serial->devname, T2R$K_REOPEN_MSEC);
		}

	s_tty_unlock (a_serial);

	return	l_rc;
}



/*
 *   DESCRIPTION: Under the device lock, close an initialized serial line (restore the saved
 *	terminal attributes) and set its state to IDLE. A not initialized device is reported by
 *	DEVNOTINI.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line
 *
 *   OUTPUTS:
 *	a_serial:	.state = IDLE, .fd = -1 (see s_tty_close())
 *
 *   RETURNS:
 *	T2R$__DEVCLSERR	- the device lock is not taken
 *	T2R$__DEVNOTINI	- the device has not been initialized
 *	otherwise	- the s_tty_close() status
 */
int	t2r$tty_close (
			       T2R$_SERIAL	*a_serial
			       )
{
int	l_rc, l_waited;

	if ( !(1 & s_tty_lock (a_serial, -1, &l_waited)) )
		return	$PUTMSG_FAO(T2R$__DEVCLSERR, a_serial->fd, &a_serial->devname);

	if ( !a_serial->state )
		l_rc = $PUTMSG_FAO(T2R$__DEVNOTINI, &a_serial->devname);
	else	l_rc = s_tty_close (a_serial), a_serial->state = T2R$K_STATE_IDLE;

	s_tty_unlock (a_serial);

	return	l_rc;
}



/*
 *   DESCRIPTION: Drop a has been left garbage from the serial line after a failed exchange:
 *	tcflush(TCIOFLUSH) the kernel FIFOs, then read and discard the incoming data for the guard
 *	window - <lategd>, but not shorter than t3.5. A device which answers a bit later than
 *	<iotmo> would otherwise give its answer to the next request: the input flush before TX does
 *	not help, the late answer comes after it. Once something has been read, the window ends
 *	earlier - after a quiet gap of max(t3.5, T2R$K_USBGAP_MSEC) (an USB adapter delivers an
 *	answer by chunks). The dropped octets are reported by LATEANS.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line: .fd, .lategd_msec, .inter_pdu_usec/_ts
 *
 *   IMPLICIT INPUTS:
 *	g_exit_flag
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	STS$K_SUCCESS (always; the poll()/read() errors are signalled by TTYSYSWRN, a hung up or
 *	invalid descriptor ends the window silently)
 */
static int	s_tty_flush (
	const T2R$_SERIAL	*a_serial
		)
{
int	l_rc, l_tmo_msec, l_dropped = 0;
int64_t	l_usec;
struct pollfd	l_pfd = {.fd = a_serial->fd, .events = POLLIN};
struct timespec l_now_ts, l_end_ts, l_quiet_ts, l_gap_ts, l_tmo_ts;
char	l_buf[MODBUS$SZ_MAXPDU];


	tcflush(a_serial->fd, TCIOFLUSH);

	/* The guard window: <lategd>, but not shorter than t3.5 */
	l_usec = (int64_t) a_serial->lategd_msec * 1000;
	l_usec = (l_usec > a_serial->inter_pdu_usec) ? l_usec : a_serial->inter_pdu_usec;
	l_tmo_ts.tv_sec = l_usec / 1000000;
	l_tmo_ts.tv_nsec = (l_usec % 1000000) * 1000L;

	/* The quiet gap which ends the window after the data: max(t3.5, an USB adapter chunk gap) */
	l_usec = (a_serial->inter_pdu_usec > T2R$K_USBGAP_MSEC * 1000) ? a_serial->inter_pdu_usec : T2R$K_USBGAP_MSEC * 1000;
	l_gap_ts.tv_sec = l_usec / 1000000;
	l_gap_ts.tv_nsec = (l_usec % 1000000) * 1000L;

	clock_gettime(CLOCK_MONOTONIC, &l_now_ts);
	__util$add_time (&l_now_ts, &l_tmo_ts, &l_end_ts);
	l_quiet_ts = l_end_ts;

	l_tmo_msec = 1 + (a_serial->inter_pdu_usec / 1000);			/* At least 1 msec - poll() granularity */

	while ( !g_exit_flag )
		{
		clock_gettime(CLOCK_MONOTONIC, &l_now_ts);

		if ( (0 < __util$cmp_time (&l_now_ts, &l_end_ts)) || (0 < __util$cmp_time (&l_now_ts, &l_quiet_ts)) )
			break;

		if ( 0 > (l_rc = poll(&l_pfd, 1, l_tmo_msec)) )
			{
			if ( errno == EINTR )
				continue;

			$PUTMSG_FAO(T2R$__TTYSYSWRN, a_serial->fd, &a_serial->devname, "poll()", l_rc, errno);
			break;
			}

		if ( !l_rc )
			continue;

		if ( l_pfd.revents & (POLLHUP | POLLERR | POLLNVAL) )		/* A dead descriptor - nothing to wait for */
			break;

		if ( 0 > (l_rc = read(a_serial->fd, l_buf, sizeof(l_buf))) )
			{
			if ( (errno == EAGAIN) || (errno == EWOULDBLOCK) || (errno == EINTR) )
				continue;

			$PUTMSG_FAO(T2R$__TTYSYSWRN, a_serial->fd, &a_serial->devname, "read()", l_rc, errno);
			break;
			}

		if ( !l_rc )
			continue;

		l_dropped += l_rc;

		clock_gettime(CLOCK_MONOTONIC, &l_now_ts);			/* Restart the quiet gap */
		__util$add_time (&l_now_ts, &l_gap_ts, &l_quiet_ts);
		}

	if ( l_dropped )
		$PUTMSG_FAO(T2R$__LATEANS, a_serial->fd, &a_serial->devname, l_dropped);

	return	STS$K_SUCCESS;
}




/*
 *   DESCRIPTION: Reopen an absent or lost device by its name, not more often than once in
 *	T2R$K_REOPEN_MSEC. The attempts are quiet; a success is signalled by DEVREADY. A device which
 *	is there but cannot be used (s_tty_unusable_errno(): an adapter back without the access rights,
 *	a node which is not a terminal ...) is told by DEVOPNERR once - when its errno differs from the
 *	one of the previous attempt - and retried as an absent one: the rights may be fixed later. Must
 *	be called under the device lock.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line: .nodev, .reopen_ts, .devname
 *
 *   OUTPUTS:
 *	a_serial:	.nodev = 0 and .fd/.tios - on success; .reopen_ts - the next attempt; .openerr - see s_tty_open()
 *
 *   RETURNS:
 *	STS$K_SUCCESS	- the device is there (was not lost, or has just been reopened)
 *	T2R$__DEVABSENT	- not yet (not signalled; an unusable device - DEVOPNERR once, see above)
 */
static int	s_tty_reopen (
		T2R$_SERIAL	*a_serial
		)
{
struct timespec l_now_ts;
int	l_preverr = a_serial->openerr;						/* 0 - the device was open before it was lost */

	if ( !a_serial->nodev )
		return	STS$K_SUCCESS;

	clock_gettime(CLOCK_MONOTONIC, &l_now_ts);

	if ( 0 > __util$cmp_time (&l_now_ts, &a_serial->reopen_ts) )
		return	T2R$__DEVABSENT;

	__util$add_time (&l_now_ts, &s_reopen_ts, &a_serial->reopen_ts);

	if ( !(1 & s_tty_open (a_serial, OPEN$K_QUIET /* Disable diagnostic messages */ )) )
		{
		/* Not there - quiet; there but unusable - told once, it does not go by itself */
		if ( s_tty_unusable_errno (a_serial->openerr) && (a_serial->openerr != l_preverr) )
			$PUTMSG_FAO(T2R$__DEVOPNERR, &a_serial->devname, a_serial->openerr);

		return	T2R$__DEVABSENT;
		}

	a_serial->nodev = 0;

	$PUTMSG_FAO(T2R$__DEVREADY, &a_serial->devname, a_serial->baud, a_serial->anstmo_msec, a_serial->inter_pdu_usec);

	return	STS$K_SUCCESS;
}


/*
 *   DESCRIPTION: A periodic check of an idle serial line (is called by the listener thread every
 *	T2R$K_CHECK_MSEC): a hangup of the descriptor (POLLHUP/POLLERR/POLLNVAL - the USB adapter
 *	has gone) closes it at once, so that the returned adapter gets its old ttyUSB number back,
 *	and an absent device is reopened without waiting for a request. A line which is busy with a
 *	request is skipped: the request sees the failure itself.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line
 *
 *   OUTPUTS:
 *	a_serial:	see s_tty_lost(), s_tty_reopen()
 *
 *   RETURNS:
 *	STS$K_SUCCESS, T2R$__DEVLOST, T2R$__DEVABSENT
 */
int	t2r$tty_check (
		T2R$_SERIAL	*a_serial
		)
{
int	l_rc = STS$K_SUCCESS;
struct pollfd	l_pfd = {.fd = a_serial->fd, .events = POLLIN};

	if ( a_serial->state == T2R$K_STATE_IDLE )				/* Not used by any listener, or closed */
		return	STS$K_SUCCESS;

	if ( pthread_mutex_trylock(&a_serial->lock) )
		return	STS$K_SUCCESS;

	if ( a_serial->nodev )
		l_rc = s_tty_reopen (a_serial);
	else	{
		l_pfd.fd = a_serial->fd;

		if ( (0 < poll(&l_pfd, 1, 0)) && (l_pfd.revents & (POLLHUP | POLLERR | POLLNVAL)) )
			l_rc = s_tty_lost (a_serial, "hangup on the idle line", 0);
		}

	s_tty_unlock (a_serial);

	return	l_rc;
}



/*
 *   DESCRIPTION: Execute a single MODBUS request-answer transaction on the RTU leg. The serial
 *	device is taken for an exclusive use for the whole transaction. A request to the has been
 *	configured Time Stamp pseudo device (T2R$M_SERIAL_ADDTS is set and the unit, the function
 *	and the start register match) is answered locally, without the lock and without touching
 *	the line; a bad quantity is answered by the ILLEGAL_DATA_ADDRESS exception. On an RTU I/O
 *	error the line is flushed - the unsent output too, see s_tty_tx_purge() - and a
 *	SERVER_DEVICE_FAILURE exception PDU is formed. An absent or
 *	lost device (see s_tty_reopen(), s_tty_lost()) gets the GW_NO_PATH (10) exception, without
 *	EXCRPT: DEVLOST/DEVABSENT has told it once. A request of a client which has gone (a_sd, see
 *	s_tty_peer_gone()) - an RST before the lock; an RST or a FIN while waiting for it or with the
 *	lock taken after a wait - is dropped without any I/O on the line. A FIN on a free line is a
 *	half-closed client possibly: it is served.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line
 *	a_sd:		The socket of the TCP client, -1 - do not check the client
 *	a_req_dsc:	A descriptor of the request PDU (without MBAP and without CRC)
 *
 *   OUTPUTS:
 *	a_resp_dsc:	The answer PDU (the CRC trailer is stripped off), or a 3-octet exception PDU
 *	a_excode:	The exception code of the formed exception PDU, 0 - no exception
 *
 *   RETURNS:
 *	STS$K_SUCCESS	- an answer or an exception PDU is in a_resp_dsc (check a_excode)
 *	STS$K_WARN	- the client has gone (PEERCLOSE is signalled), a_resp_dsc is not filled
 *	T2R$__DEVBUSY	- the device lock is not taken, a_resp_dsc is not filled
 */
int	t2r$tty_exec_req (
		T2R$_SERIAL	*a_serial,
			int	a_sd,
			void	*a_req_dsc,
			void	*a_resp_dsc,
			uint8_t	*a_excode
			)
{
int	l_rc, l_rcv, l_nodev, l_waited = 0;
T2R$_DESC	*l_req_dsc = a_req_dsc, *l_resp_dsc = a_resp_dsc;
MODBUS_REQ_T	*l_req_pdu;

	*a_excode = 0;

	l_req_pdu = (MODBUS_REQ_T *) l_req_dsc->data;

	/* Special hook to process request of local TS: <sa> and <qty> are only there in a whole request */
	if ( ( a_serial->flags & T2R$M_SERIAL_ADDTS )
	     && ( l_req_dsc->len >= (int) sizeof(MODBUS_REQ_T) )
	     && ( l_req_pdu->slave == a_serial->ts_unit_nr)
	     && ( l_req_pdu->fncode == a_serial->ts_fncode)
	     && ( ntohs(l_req_pdu->sa) == a_serial->ts_base_reg0) )
		{
		if ( !(1 & (l_rc = s_add_ts_to_pdu (a_req_dsc, a_resp_dsc))) )
			{
			l_rc = s_make_exception_resp(a_req_dsc, a_resp_dsc, *a_excode = l_rcv = MODBUS$K_EXCEPTION_ILLEGAL_DATA_ADDRESS);

			$PUTMSG_FAO(T2R$__EXCRPT, a_serial->fd, &a_serial->devname, l_rcv, t2r$modbus_exc2str (l_rcv));
			}

		return	l_rc;
		}


	/*
	 * The client may have gone while its request was on the way, in the queue for the line (a
	 * NOANSWER of a dead unit holds the line for <iotmo> + <lategd>) or just before the lock was
	 * given to us: its request is dropped, the line is not taken for an answer nobody will read.
	 */
	if ( s_tty_peer_gone (a_sd, 0) )
		return	$PUTMSG_FAO(T2R$__PEERCLOSE, a_sd), STS$K_WARN;

	if ( STS$K_WARN == (l_rc = s_tty_lock (a_serial, a_sd, &l_waited)) )
		return	l_rc;							/* The client has gone while waiting */

	if ( !(1 & l_rc) )
		return	$PUTMSG_FAO(T2R$__DEVBUSY, a_serial->fd, &a_serial->devname);

	if ( s_tty_peer_gone (a_sd, l_waited) )				/* A FIN counts after a wait only */
		{
		s_tty_unlock (a_serial);

		return	$PUTMSG_FAO(T2R$__PEERCLOSE, a_sd), STS$K_WARN;
		}


	if ( !(1 & (l_rc = s_tty_reopen (a_serial))) )
		;								/* Absent: not reopened yet */
	else if ( 1 & (l_rc = s_tty_rtu_tx (a_serial, l_req_dsc)) )
		l_rc = s_tty_rtu_rx (a_serial, l_req_dsc, l_resp_dsc);


	/*
	 * The requester gets an exception: the request must not go out later. A short one goes at once into the
	 * adapter, TIOCOUTQ is 0 - the failure is of the receive then (NOANSWER, or RESPMISM, CRC16ERR ... of foreign
	 * octets), not TXDRAINTMO: CTS tells that it still may be there. CTSOFF - nothing has been written.
	 */
	if ( !(1 & l_rc) && !a_serial->nodev && (l_rc != (int) T2R$__CTSOFF)
		&& ((l_rc == (int) T2R$__TXDRAINTMO) || (l_rc == (int) T2R$__XMITERR) || (l_rc == (int) T2R$__XMITSHORT)
		|| s_tty_cts_off (a_serial)) )
		s_tty_tx_purge (a_serial);						/* A failure is signalled inside */

	if ( !(1 & l_rc) && !a_serial->nodev )
		{
		s_tty_flush (a_serial);
		$IFTRACE(g_trace, "[#%d:<%.*s>] --- do flush on I/O error", a_serial->fd, $ASC(&a_serial->devname));
		}

	l_nodev = a_serial->nodev;
	s_tty_unlock (a_serial);

	if ( !(1 & l_rc) && l_nodev )
		{
		l_rc = s_make_exception_resp(a_req_dsc, a_resp_dsc, *a_excode = MODBUS$K_EXCEPTION_GW_NO_PATH);
		$IFTRACE(g_trace, "[#-1:<%.*s>] --- the device is absent, exception %d", $ASC(&a_serial->devname), *a_excode);
		}
	else if ( !(1 & l_rc) )
		{
		l_rc = s_make_exception_resp(a_req_dsc, a_resp_dsc, *a_excode = l_rcv = MODBUS$K_EXCEPTION_SERVER_DEVICE_FAILURE);

		$PUTMSG_FAO(T2R$__EXCRPT, a_serial->fd, &a_serial->devname, l_rcv, t2r$modbus_exc2str (l_rcv));
		}

	return	l_rc;
}




/*
 * The Telnet framing of a TELNET listener (RFC 854, the option negotiation of RFC 1143 for the few options
 * which a console needs): a client gets every octet of the line, 0xFF doubled; IAC BRK of the client is a
 * BREAK of the line. The gateway offers WILL ECHO and WILL SGA (the device echoes, the client goes to the
 * character at a time mode), WILL/DO BINARY (no CR NUL / CR LF of the NVT); everything else is refused.
 * A client which refuses BINARY gets its CR NUL / CR LF taken as a CR; the octets of the line go to it as
 * they are (a bare CR is not followed by a NUL): the clients in use take a bare CR.
 */
enum	{
	TN$K_SE = 240, TN$K_NOP, TN$K_DM, TN$K_BRK, TN$K_IP, TN$K_AO, TN$K_AYT, TN$K_EC, TN$K_EL, TN$K_GA,
	TN$K_SB, TN$K_WILL, TN$K_WONT, TN$K_DO, TN$K_DONT, TN$K_IAC
};

enum	{ TN$K_OPT_BINARY = 0, TN$K_OPT_ECHO = 1, TN$K_OPT_SGA = 3 };

enum	{ TN$K_ST_DATA = 0, TN$K_ST_CR, TN$K_ST_IAC, TN$K_ST_OPT, TN$K_ST_SB, TN$K_ST_SBIAC };	/* The decoder */

enum	{ TN$K_Q_NO = 0, TN$K_Q_YES, TN$K_Q_WANTYES };				/* An option, RFC 1143 */

#define	TN$K_RPLSZ	192							/* The answers to the negotiation	*/

typedef struct	t2r_telnet_t {
	int	state,								/* TN$K_ST_*				*/
		verb,								/* WILL/WONT/DO/DONT of TN$K_ST_OPT	*/
		brk;								/* IAC BRK is met: the decoder stops	*/
	uint8_t	us[256],							/* TN$K_Q_* of our side of an option	*/
		him[256];							/* - of the client's side		*/
	uint8_t	rpl[TN$K_RPLSZ];						/* To the client, ahead of the line data */
	int	rpl_len;
} T2R$_TELNET;


/*
 *   DESCRIPTION: Queue a negotiation command for the client: IAC <a_verb> <a_opt>. A client which floods
 *	the gateway with the requests loses the answers which do not fit: the negotiation is a courtesy.
 *
 *   INPUTS:
 *	a_tn:		The Telnet state
 *	a_verb:		TN$K_WILL, _WONT, _DO, _DONT
 *	a_opt:		An option
 *
 *   OUTPUTS:
 *	a_tn:		.rpl, .rpl_len
 *
 *   RETURNS:
 *	NONE
 */
static void	s_tn_put (
		T2R$_TELNET	*a_tn,
		int		a_verb,
		int		a_opt
		)
{
	if ( (a_tn->rpl_len + 3) > (int) sizeof(a_tn->rpl) )
		return;

	a_tn->rpl[a_tn->rpl_len++] = TN$K_IAC;
	a_tn->rpl[a_tn->rpl_len++] = (uint8_t) a_verb;
	a_tn->rpl[a_tn->rpl_len++] = (uint8_t) a_opt;
}


/*
 *   DESCRIPTION: Start the Telnet framing: offer the options of a console (see above).
 *
 *   OUTPUTS:
 *	a_tn:		The Telnet state, the offer is queued in .rpl
 *
 *   RETURNS:
 *	NONE
 */
static void	s_tn_init (
		T2R$_TELNET	*a_tn
		)
{
	memset(a_tn, 0, sizeof(T2R$_TELNET));

	a_tn->us[TN$K_OPT_ECHO] = a_tn->us[TN$K_OPT_SGA] = a_tn->us[TN$K_OPT_BINARY] = TN$K_Q_WANTYES;
	a_tn->him[TN$K_OPT_SGA] = a_tn->him[TN$K_OPT_BINARY] = TN$K_Q_WANTYES;

	s_tn_put(a_tn, TN$K_WILL, TN$K_OPT_ECHO);
	s_tn_put(a_tn, TN$K_WILL, TN$K_OPT_SGA);
	s_tn_put(a_tn, TN$K_DO, TN$K_OPT_SGA);
	s_tn_put(a_tn, TN$K_WILL, TN$K_OPT_BINARY);
	s_tn_put(a_tn, TN$K_DO, TN$K_OPT_BINARY);
}


/*
 *   DESCRIPTION: A WILL, WONT, DO or DONT of the client (RFC 1143 without the queue bit: the gateway never
 *	changes its mind). Our side: ECHO, SGA, BINARY are agreed to; the client's side: SGA, BINARY.
 *
 *   INPUTS:
 *	a_tn:		The Telnet state
 *	a_verb:		TN$K_WILL, _WONT, _DO, _DONT
 *	a_opt:		The option
 *
 *   OUTPUTS:
 *	a_tn:		.us, .him; an answer in .rpl
 *
 *   RETURNS:
 *	NONE
 */
static void	s_tn_opt (
		T2R$_TELNET	*a_tn,
		int		a_verb,
		int		a_opt
		)
{
int	l_ours = (a_opt == TN$K_OPT_ECHO) || (a_opt == TN$K_OPT_SGA) || (a_opt == TN$K_OPT_BINARY),
	l_his = (a_opt == TN$K_OPT_SGA) || (a_opt == TN$K_OPT_BINARY);
uint8_t	*l_q = ((a_verb == TN$K_WILL) || (a_verb == TN$K_WONT)) ? &a_tn->him[a_opt] : &a_tn->us[a_opt];

	$IFTRACE(g_trace, "Telnet: the client says %s %d", (a_verb == TN$K_WILL) ? "WILL" : (a_verb == TN$K_WONT) ? "WONT"
		: (a_verb == TN$K_DO) ? "DO" : "DONT", a_opt);

	switch ( a_verb )
		{
		case	TN$K_WILL:						/* The client offers or agrees	*/
		case	TN$K_DO:
			if ( *l_q == TN$K_Q_WANTYES )
				*l_q = TN$K_Q_YES;				/* The answer to our offer	*/
			else if ( *l_q == TN$K_Q_NO )
				{
				if ( (a_verb == TN$K_WILL) ? l_his : l_ours )
					{
					*l_q = TN$K_Q_YES;
					s_tn_put(a_tn, (a_verb == TN$K_WILL) ? TN$K_DO : TN$K_WILL, a_opt);
					}
				else	s_tn_put(a_tn, (a_verb == TN$K_WILL) ? TN$K_DONT : TN$K_WONT, a_opt);
				}
			break;

		default:							/* WONT, DONT: refuses or stops	*/
			if ( *l_q == TN$K_Q_YES )
				s_tn_put(a_tn, (a_verb == TN$K_WONT) ? TN$K_DONT : TN$K_WONT, a_opt);

			*l_q = TN$K_Q_NO;
			break;
		}
}


/*
 *   DESCRIPTION: Take the data of a TELNET client out of its Telnet framing: IAC IAC is one 0xFF, the
 *	negotiation is answered, the subnegotiation and the other commands are dropped, IAC BRK stops the
 *	decoding (.brk = 1): the data before it must reach the line before the BREAK. While the client has
 *	not agreed to send BINARY, the NUL or LF after a CR is dropped (the NVT end of line is CR NUL or CR LF,
 *	a console wants a CR).
 *
 *   INPUTS:
 *	a_tn:		The Telnet state
 *	a_in:		The octets from the client
 *	a_inlen:	Their number
 *	a_outsz:	The room in a_out
 *
 *   OUTPUTS:
 *	a_tn:		.state, .brk, the answers in .rpl
 *	a_out:		The data for the line
 *	a_outlen:	Its length
 *
 *   RETURNS:
 *	The octets of a_in which have been taken
 */
static int	s_tn_decode (
		T2R$_TELNET	*a_tn,
	const uint8_t		*a_in,
		int		a_inlen,
		uint8_t		*a_out,
		int		a_outsz,
		int		*a_outlen
		)
{
int	i, l_bin = (a_tn->him[TN$K_OPT_BINARY] == TN$K_Q_YES);
uint8_t	l_c;

	*a_outlen = 0;

	for ( i = 0; (i < a_inlen) && (*a_outlen < a_outsz) && !a_tn->brk; i++ )
		{
		l_c = a_in[i];

		switch ( a_tn->state )
			{
			case	TN$K_ST_CR:
				a_tn->state = TN$K_ST_DATA;

				if ( (l_c == '\0') || (l_c == '\n') )			/* The rest of the NVT end of line */
					break;

				/* Fall through - anything else is the data or a command */

			case	TN$K_ST_DATA:
				if ( l_c == TN$K_IAC )
					a_tn->state = TN$K_ST_IAC;
				else	{
					a_out[(*a_outlen)++] = l_c;

					if ( (l_c == '\r') && !l_bin )
						a_tn->state = TN$K_ST_CR;
					}
				break;

			case	TN$K_ST_IAC:
				a_tn->state = TN$K_ST_DATA;

				if ( l_c == TN$K_IAC )
					a_out[(*a_outlen)++] = l_c;
				else if ( (l_c >= TN$K_WILL) && (l_c <= TN$K_DONT) )
					a_tn->verb = l_c, a_tn->state = TN$K_ST_OPT;
				else if ( l_c == TN$K_SB )
					a_tn->state = TN$K_ST_SB;
				else if ( l_c == TN$K_BRK )
					a_tn->brk = 1;
				else	$IFTRACE(g_trace, "Telnet: the command %u of the client is ignored", l_c);
				break;

			case	TN$K_ST_OPT:
				a_tn->state = TN$K_ST_DATA;
				s_tn_opt(a_tn, a_tn->verb, l_c);
				l_bin = (a_tn->him[TN$K_OPT_BINARY] == TN$K_Q_YES);
				break;

			case	TN$K_ST_SB:						/* Up to IAC SE			*/
				if ( l_c == TN$K_IAC )
					a_tn->state = TN$K_ST_SBIAC;
				break;

			default:							/* TN$K_ST_SBIAC		*/
				a_tn->state = (l_c == TN$K_SE) ? TN$K_ST_DATA : TN$K_ST_SB;
				break;
			}
		}

	return	i;
}


/*
 *   DESCRIPTION: Put the data of the line into the Telnet framing: every 0xFF is doubled.
 *
 *   INPUTS:
 *	a_in:		The octets of the line
 *	a_inlen:	Their number
 *
 *   OUTPUTS:
 *	a_out:		The framed data, room for 2 * a_inlen octets
 *
 *   RETURNS:
 *	The length of the framed data
 */
static int	s_tn_escape (
	const uint8_t	*a_in,
		int	a_inlen,
		uint8_t	*a_out
		)
{
int	l_len = 0;

	for (int i = 0; i < a_inlen; i++)
		{
		if ( (a_out[l_len++] = a_in[i]) == TN$K_IAC )
			a_out[l_len++] = TN$K_IAC;
		}

	return	l_len;
}



/*
 *   DESCRIPTION: Send a BREAK to the line: the line is held in the space state for <a_msec> (rounded up to
 *	100 msec: TCSBRKP). The output queued before must leave first: the kernel waits for it in the ioctl()
 *	itself and without a time limit, so the queue (TIOCOUTQ) is watched here for T2R$K_BRK_DRAIN_MSEC at
 *	most - a line held by CTS or by an XOFF gets no BREAK (BRKNODRAIN). A driver without the BREAK support
 *	(a pseudo terminal, some USB adapters) does nothing and the call still succeeds: the kernel does not
 *	tell. Must be called under the device lock.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line, the device is open
 *	a_msec:		The duration, msec
 *	a_sd:		The socket of the client, for the messages; -1 - none (the control channel)
 *	a_who:		Who has asked for it, for BRKSENT
 *
 *   OUTPUTS:
 *	a_serial:	see s_tty_lost() - the device has gone
 *
 *   RETURNS:
 *	T2R$__BRKSENT, T2R$__BRKNODRAIN, T2R$__DEVLOST, T2R$__TTYSYSERR (signalled)
 */
static int	s_tty_break (
		T2R$_SERIAL	*a_serial,
		int		a_msec,
		int		a_sd,
	const char		*a_who
		)
{
int	l_rc, l_outq = 0, l_errno, l_deci = (a_msec + 99) / 100;
struct timespec	l_now_ts, l_end_ts, l_tmo_ts = {.tv_sec = T2R$K_BRK_DRAIN_MSEC / 1000, .tv_nsec = (T2R$K_BRK_DRAIN_MSEC % 1000) * 1000000L},
		l_step_ts = {.tv_nsec = 5000000L};

	clock_gettime(CLOCK_MONOTONIC, &l_now_ts);
	__util$add_time (&l_now_ts, &l_tmo_ts, &l_end_ts);

	for ( ;; nanosleep(&l_step_ts, NULL) )
		{
		if ( 0 > (l_rc = ioctl(a_serial->fd, TIOCOUTQ, &l_outq)) )
			{
			$PUTMSG_FAO(T2R$__TTYSYSWRN, a_serial->fd, &a_serial->devname, "ioctl(TIOCOUTQ)", l_rc, errno);
			break;
			}

		if ( !l_outq )
			break;

		clock_gettime(CLOCK_MONOTONIC, &l_now_ts);

		if ( 0 < __util$cmp_time (&l_now_ts, &l_end_ts) )
			return	$PUTMSG_FAO(T2R$__BRKNODRAIN, a_sd, &a_serial->devname, l_outq, T2R$K_BRK_DRAIN_MSEC);
		}

	if ( 0 > (l_rc = t2r$tty_break(a_serial->fd, l_deci)) )		/* TCSBRKP (macOS: TIOCSBRK, TIOCCBRK) */
		{
		l_errno = errno;

		return	s_tty_gone_errno (l_errno) ? s_tty_lost (a_serial, "ioctl(TCSBRKP)", l_errno)
			: (int) $PUTMSG_FAO(T2R$__TTYSYSERR, a_serial->fd, &a_serial->devname, "ioctl(TCSBRKP)", l_rc, l_errno);
		}

	return	$PUTMSG_FAO(T2R$__BRKSENT, a_sd, &a_serial->devname, l_deci * 100, a_who);
}


/*
 *   DESCRIPTION: A relay session takes a SEND BREAK request of the control channel (t2r$tty_send_break()),
 *	sends it and tells the result to the waiting control thread.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line, the session holds the device lock
 *	a_sd:		The socket of the client
 *
 *   OUTPUTS:
 *	a_serial:	.brk_msec = 0, .brk_sts, .brk_gen + 1
 *
 *   RETURNS:
 *	The status of s_tty_break(), STS$K_SUCCESS - no request
 */
static int	s_tty_relay_brk (
		T2R$_SERIAL	*a_serial,
		int		a_sd
		)
{
int	l_msec, l_sts;

	pthread_mutex_lock(&a_serial->brklock);

	if ( !(l_msec = a_serial->brk_msec) )					/* Cancelled by a timed out waiter */
		{
		pthread_mutex_unlock(&a_serial->brklock);

		return	STS$K_SUCCESS;
		}

	__atomic_store_n(&a_serial->brk_msec, 0, __ATOMIC_RELAXED);		/* The session peeks at it without the lock */
	a_serial->brk_busy = 1;

	pthread_mutex_unlock(&a_serial->brklock);

	l_sts = s_tty_break (a_serial, l_msec, a_sd, "SEND BREAK of the operator");

	pthread_mutex_lock(&a_serial->brklock);

	a_serial->brk_busy = 0;
	a_serial->brk_sts = l_sts;
	a_serial->brk_gen++;
	pthread_cond_broadcast(&a_serial->brkcond);

	pthread_mutex_unlock(&a_serial->brklock);

	return	l_sts;
}


/*
 *   DESCRIPTION: Mark the line as served (or not) by a relay session: SEND BREAK hands its request to the
 *	session while it runs. At the end a request which the session has not taken is dropped and its
 *	waiter is woken up: it sends the BREAK itself.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line, the device lock is held
 *	a_on:		1 - the session starts, 0 - it ends
 *
 *   OUTPUTS:
 *	a_serial:	.relay; .brk_msec = 0 at the end
 *
 *   RETURNS:
 *	NONE
 */
static void	s_tty_relay_mark (
		T2R$_SERIAL	*a_serial,
		int		a_on
		)
{
	pthread_mutex_lock(&a_serial->brklock);

	if ( !(a_serial->relay = a_on) )
		{
		__atomic_store_n(&a_serial->brk_msec, 0, __ATOMIC_RELAXED);
		pthread_cond_broadcast(&a_serial->brkcond);
		}

	pthread_mutex_unlock(&a_serial->brklock);
}


/*
 *   DESCRIPTION: Feed the octets of a TELNET client to the line buffer: decode them (s_tn_decode()) while the
 *	buffer is empty; an IAC BRK is sent (s_tty_break()) when the data before it has been written.
 *
 *   INPUTS:
 *	a_tn:		The Telnet state
 *	a_serial:	A context of the serial line, the session holds the device lock
 *	a_sd:		The socket of the client
 *	a_in:		The octets from the client ...
 *	a_inoff:	... the first one not taken yet
 *	a_inlen:	... their number
 *	a_out:		The line buffer, T2R$K_RAW_BUFSZ octets
 *	a_outlen:	Its data, 0 - empty
 *
 *   OUTPUTS:
 *	a_inoff, a_inlen: 0, 0 - all has been taken
 *	a_out, a_outlen:  The data for the line
 *
 *   RETURNS:
 *	STS$K_SUCCESS, T2R$__DEVLOST - the line has gone during a BREAK
 */
static int	s_tn_feed (
		T2R$_TELNET	*a_tn,
		T2R$_SERIAL	*a_serial,
		int		a_sd,
	const uint8_t		*a_in,
		int		*a_inoff,
		int		*a_inlen,
		uint8_t		*a_out,
		int		*a_outlen
		)
{
	while ( !*a_outlen )
		{
		if ( a_tn->brk )
			{
			a_tn->brk = 0;
			s_tty_break (a_serial, T2R$K_BRK_MSEC_DEF, a_sd, "IAC BRK of the client");	/* A failure is signalled inside */

			if ( a_serial->nodev )
				return	T2R$__DEVLOST;

			continue;
			}

		if ( *a_inoff >= *a_inlen )
			{
			*a_inoff = *a_inlen = 0;
			break;
			}

		*a_inoff += s_tn_decode (a_tn, a_in + *a_inoff, *a_inlen - *a_inoff, a_out, T2R$K_RAW_BUFSZ, a_outlen);
		}

	return	STS$K_SUCCESS;
}



/*
 *   DESCRIPTION: The RAW listener mode: relay the octets as is between the TCP socket of a client
 *	and the serial line, in both directions at once, until the client goes away. The serial line
 *	is taken for an exclusive use (s_tty_lock()) for the whole session: a session which takes the
 *	line over waits here until the previous one has released it. The stale input of the line is
 *	discarded at the start, so is what CTS has held of the previous session (s_tty_raw_leftover(); a new
 *	session may wait T2R$K_RAW_LEFT_MSEC there). Both directions have their own buffer (T2R$K_RAW_BUFSZ) and the back
 *	pressure: the socket is not read while the line has not swallowed the previous portion, the
 *	line is not read while the socket has not accepted the previous one - TCP slows the client
 *	down, the line driver - the device (as far as the line has a flow control at all).
 *	The relay is finished by: the peer close (or a shutdown() of the socket by the dispatcher -
 *	the takeover), an error of the socket or of the line, <a_idletmo> seconds of the silence in
 *	both directions, a line which does not move (TIOCOUTQ) the last portion of a gone client for
 *	<iotmo> + T2R$K_RAW_STALL_SEC + the air time of T2R$K_RAW_STALL_STEP octets (RAWSTALL, the output
 *	is discarded, s_tty_tx_purge()), <g_exit_flag> (checked every
 *	T2R$K_RAW_POLL_MSEC). An absent or lost device
 *	is reopened at the start (s_tty_reopen()); if it is still not there the session ends at once.
 *	A hangup or EIO/ENODEV/ENXIO of the line closes the device (s_tty_lost()) and ends the session.
 *
 *	A TELNET listener (a_telnet) relays the same way inside the Telnet framing (s_tn_decode(),
 *	s_tn_escape()): the negotiation is answered ahead of the line data, an IAC BRK of the client is a
 *	BREAK of the line after the data before it has been written (s_tn_feed()). A SEND BREAK of the
 *	control channel is taken between the portions to the line (s_tty_relay_brk()) in either mode.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line (opened by t2r$tty_open())
 *	a_sd:		The TCP socket of the client
 *	a_idletmo:	The idle timeout, seconds
 *	a_telnet:	1 - the Telnet framing (a TELNET listener), 0 - the octets as is (RAW)
 *
 *   IMPLICIT INPUTS:
 *	g_exit_flag, g_trace
 *
 *   OUTPUTS:
 *	a_net2tty:	The octets which have been written to the line
 *	a_tty2net:	The octets which have been sent to the client (TELNET: the doubled 0xFF and the
 *			negotiation too - what has gone to the socket)
 *
 *   RETURNS:
 *	STS$K_SUCCESS	- the client has gone away or the gateway is stopping
 *	STS$K_WARN	- the idle timeout (IDLETMO has been signalled)
 *	T2R$__DEVBUSY	- the line lock has not been taken, nothing has been relayed
 *	T2R$__DEVABSENT	- the device is absent, nothing has been relayed
 *	T2R$__DEVLOST	- the device has gone during the session
 *	otherwise	- the condition code of the signalled failure (NETSYSERR, TTYSYSERR, ...)
 */


int	t2r$tty_raw_relay (
		T2R$_SERIAL	*a_serial,
			int	a_sd,
			int	a_idletmo,
			int	a_telnet,
		uint64_t	*a_net2tty,
		uint64_t	*a_tty2net
			)
{
enum {FD$K_NET = 0, FD$K_TTY = 1, FD$K_MAX};
int	l_waited, l_rc, l_sts = STS$K_SUCCESS, l_n2t_len = 0, l_n2t_off = 0, l_t2n_len = 0, l_t2n_off = 0, l_hup = 0, l_errno,
	l_stall_sec, l_outq = 0, l_outq_last = -1, l_purged = 0, l_nin_len = 0, l_nin_off = 0, l_inpend;
ssize_t	l_cnt;
struct pollfd	l_pfd[FD$K_MAX];
struct timespec	l_now, l_lastio, l_start;
uint8_t	l_n2t[T2R$K_RAW_BUFSZ], l_t2n[2 * T2R$K_RAW_BUFSZ],		/* TELNET: 0xFF is doubled	*/
	l_nin[T2R$K_RAW_BUFSZ], l_tin[T2R$K_RAW_BUFSZ];			/* TELNET: before the framing is undone/done */
T2R$_TELNET	l_tn;


	*a_net2tty = *a_tty2net = 0;

	clock_gettime(CLOCK_MONOTONIC, &l_start);

	if ( !(1 & s_tty_lock (a_serial, -1, &l_waited)) )
		return	$PUTMSG_FAO(T2R$__DEVBUSY, a_serial->fd, &a_serial->devname);

	if ( !(1 & (l_rc = s_tty_reopen (a_serial))) )					/* Absent: the client gets a FIN at once */
		{
		s_tty_unlock (a_serial);
		$IFTRACE(g_trace, "[#%d] <%.*s> is absent --- the raw session is not started", a_sd, $ASC(&a_serial->devname));

		/*
		 * A FIN, not an RST: the octets which the client has already sent are read out first - a
		 * close() with an unread input resets the connection, and a client takes a reset for a
		 * network failure (a virtual COM port driver keeps reconnecting), a FIN - for "no line".
		 */
		shutdown(a_sd, SHUT_WR);

		while ( 0 < recv(a_sd, l_n2t, sizeof(l_n2t), MSG_DONTWAIT) );

		return	l_rc;
		}

	if ( 0 > (l_rc = tcflush(a_serial->fd, TCIOFLUSH)) )				/* A leftover of the previous session */
		{
		if ( s_tty_gone_errno (l_errno = errno) )
			{
			l_sts = s_tty_lost (a_serial, "tcflush()", l_errno);
			s_tty_unlock (a_serial);

			return	l_sts;
			}

		$PUTMSG_FAO(T2R$__TTYSYSWRN, a_serial->fd, &a_serial->devname, "tcflush()", l_rc, l_errno);
		}

	s_tty_raw_leftover (a_serial, &l_start);						/* A failure is signalled inside */

	if ( a_serial->nodev )								/* Lost by the purge: a FIN, as above */
		{
		s_tty_unlock (a_serial);
		shutdown(a_sd, SHUT_WR);

		while ( 0 < recv(a_sd, l_n2t, sizeof(l_n2t), MSG_DONTWAIT) );

		return	T2R$__DEVLOST;
		}

	/*
	 * An XOFF of the device during the previous session (or a stray 0x13) has stopped the output, tcflush()
	 * does not resume it and the port stays open between the sessions: every next client would be queued
	 * for ever. TCOON alone resumes only a TCOOFF of our own (tco_stopped), so TCOOFF goes first: then
	 * TCOON clears the stop by an XOFF too. That is the stop of the kernel: an adapter which does XON/XOFF
	 * in its chip (FTDI, CP210x) keeps its own until the device sends XON.
	 */
	if ( a_serial->flow == T2R$K_FLOW_XONXOFF )
		{
		if ( 0 > (l_rc = tcflow(a_serial->fd, TCOOFF)) )				/* Not stopped by us: go on as it is */
			$PUTMSG_FAO(T2R$__TTYSYSWRN, a_serial->fd, &a_serial->devname, "tcflow(TCOOFF)", l_rc, errno);
		else if ( 0 > (l_rc = tcflow(a_serial->fd, TCOON)) )				/* Stopped by our TCOOFF: no session */
			{
			l_sts = $PUTMSG_FAO(T2R$__TTYSYSERR, a_serial->fd, &a_serial->devname, "tcflow(TCOON)", l_rc, errno);
			s_tty_unlock (a_serial);

			return	l_sts;
			}
		}

	clock_gettime(CLOCK_MONOTONIC_COARSE, &l_lastio);

	/*
	 * A gone client's last portion: the line may not move this long. TIOCOUTQ of an USB adapter falls by
	 * whole transfers (256 octets of usb-serial, 1280 of cdc-acm) - the air time of T2R$K_RAW_STALL_STEP
	 * octets is added: 186 sec at 110 baud, 2 sec at 9600; +1 - whole seconds are compared below.
	 */
	l_stall_sec = (a_serial->anstmo_msec + 999) / 1000 + T2R$K_RAW_STALL_SEC + 1
		+ (int) (((int64_t) a_serial->onebyte_time_usec * T2R$K_RAW_STALL_STEP + 999999) / 1000000);

	l_pfd[FD$K_NET].fd = a_sd;
	l_pfd[FD$K_TTY].fd = a_serial->fd;

	if ( a_telnet )
		s_tn_init (&l_tn);

	s_tty_relay_mark (a_serial, 1);							/* SEND BREAK comes to us now */

	while ( !g_exit_flag )
		{
		/*
		 * The line buffer is empty: TELNET decodes what the client has sent (an IAC BRK is sent to
		 * the line here), a SEND BREAK of the operator goes to the line, the negotiation answers go
		 * to the client when its buffer is empty - never inside a portion of the line data.
		 */
		if ( !l_n2t_len )
			{
			if ( a_telnet && !(1 & (l_sts = s_tn_feed (&l_tn, a_serial, a_sd, l_nin, &l_nin_off, &l_nin_len, l_n2t, &l_n2t_len))) )
				break;

			if ( !l_n2t_len && __atomic_load_n(&a_serial->brk_msec, __ATOMIC_RELAXED) )
				{
				s_tty_relay_brk (a_serial, a_sd);			/* A failure is signalled inside */

				if ( a_serial->nodev )
					{
					l_sts = T2R$__DEVLOST;
					break;
					}
				}
			}

		if ( a_telnet && !l_t2n_len && l_tn.rpl_len && !l_hup )
			{
			memcpy(l_t2n, l_tn.rpl, l_tn.rpl_len);
			l_t2n_len = l_tn.rpl_len;
			l_t2n_off = l_tn.rpl_len = 0;
			}

		l_inpend = l_n2t_len || l_nin_len;					/* The client's data is not written yet */

		/*
		 * Only the direction which has a room is read, only the one which has a data is written.
		 * After a hangup of the client (a close, a shutdown() by a takeover) the socket is left out
		 * while the last portion still goes to the line: POLLHUP is reported whatever .events are and
		 * POLLRDHUP is asked for always, a polled socket would spin the loop until a slow line has
		 * swallowed the data. macOS (T2R-HOST): no POLLRDHUP, and a socket polled with .events 0 reports
		 * nothing at all - POLLHUP is asked for while the input waits: a close, a takeover's or a reset's
		 * shutdown() are seen then; a FIN behind data not read yet is not (till the line takes the data).
		 */
		l_pfd[FD$K_NET].fd = (l_hup && l_inpend) ? -1 : a_sd;
		l_pfd[FD$K_NET].events = (l_inpend ? T2R$M_POLL_INPEND : POLLIN) | (l_t2n_len ? POLLOUT : 0) | POLLRDHUP;
		l_pfd[FD$K_TTY].events = ((l_t2n_len || l_hup) ? 0 : POLLIN) | (l_n2t_len ? POLLOUT : 0);
		l_pfd[FD$K_NET].revents = l_pfd[FD$K_TTY].revents = 0;

		if ( 0 > (l_rc = poll(l_pfd, FD$K_MAX, T2R$K_RAW_POLL_MSEC)) )
			{
			if ( errno == EINTR )
				continue;

			l_sts = $PUTMSG_FAO(T2R$__NETSYSERR, a_sd, "poll(raw)", l_rc, errno);
			break;
			}

		clock_gettime(CLOCK_MONOTONIC_COARSE, &l_now);

		if ( !l_rc )
			{
			/*
			 * The client has gone and its last portion waits for the line. POLLOUT comes only when the
			 * driver queue (a page: 4 or 64 KiB) is almost empty - a slow line is quiet for long, so the
			 * kernel output queue (TIOCOUTQ) is watched: while it gets shorter the line moves. When it does not
			 * move for <l_stall_sec> (CTS is off, an XOFF has stopped the output) waiting on would keep the line
			 * from every next client up to <idletmo>: the data is dropped.
			 */
			if ( l_hup && l_inpend )
				{
				if ( !ioctl(a_serial->fd, TIOCOUTQ, &l_outq) )
					{
					if ( (0 <= l_outq_last) && (l_outq < l_outq_last) )
						l_lastio = l_now;

					l_outq_last = l_outq;
					}

				if ( (l_lastio.tv_sec + l_stall_sec) < l_now.tv_sec )
					{
					l_sts = $PUTMSG_FAO(T2R$__RAWSTALL, a_sd, &a_serial->devname, l_stall_sec,
						l_n2t_len - l_n2t_off + l_nin_len - l_nin_off + ((0 < l_outq_last) ? l_outq_last : 0));
					l_purged = 1 & s_tty_tx_purge (a_serial);	/* A failure is signalled inside */
					break;
					}

				continue;
				}

			if ( (l_lastio.tv_sec + a_idletmo) < l_now.tv_sec )
				{
				$PUTMSG_FAO(T2R$__IDLETMO, a_sd, a_idletmo);
				l_sts = STS$K_WARN;
				break;
				}

			continue;
			}

		l_lastio = l_now;

		if ( l_pfd[FD$K_TTY].revents & (POLLERR | POLLHUP | POLLNVAL) )			/* An USB adapter has gone, ... */
			{
			l_sts = s_tty_lost (a_serial, "poll() hangup", 0);
			break;
			}

		if ( l_pfd[FD$K_NET].revents & (POLLERR | POLLNVAL) )
			{
			$PUTMSG_FAO(T2R$__NETPOLLEV, a_sd, l_rc, l_pfd[FD$K_NET].revents, errno);
			l_sts = STS$K_WARN;
			break;
			}

		/*
		 * Nobody will read the line -> client data. A close by the client is a FIN: POLLRDHUP (asked for
		 * always, with no POLLIN while the last portion waits for the line), POLLHUP comes only after a
		 * shutdown() of both directions (the takeover) or an RST. RAW has no half-close: a FIN of
		 * shutdown(SHUT_WR) ends the session too (recv() == 0 below), here the answers of the line are
		 * dropped from the FIN on, not from the end of the last portion.
		 */
		if ( l_pfd[FD$K_NET].revents & (POLLHUP | POLLRDHUP) )
			l_hup = 1, l_t2n_len = l_t2n_off = 0;

		/*
		 * Client -> line. POLLRDHUP/POLLHUP come together with the last data of a closed connection: the data is
		 * read first, the close is seen as recv() == 0 on the next round.
		 */
		if ( (!l_inpend) && (l_pfd[FD$K_NET].revents & (POLLIN | POLLHUP | POLLRDHUP)) )
			{
			if ( !(l_cnt = recv(a_sd, a_telnet ? l_nin : l_n2t, T2R$K_RAW_BUFSZ, MSG_DONTWAIT)) )
				{
				$PUTMSG_FAO(T2R$__PEERCLOSE, a_sd);
				break;
				}

			if ( 0 > l_cnt )
				{
				if ( (errno != EAGAIN) && (errno != EWOULDBLOCK) && (errno != EINTR) )
					{
					l_sts = $PUTMSG_FAO(T2R$__NETSYSERR, a_sd, "recv()", (int) l_cnt, errno);
					break;
					}
				}
			else if ( a_telnet )
				{
				l_nin_len = (int) l_cnt;
				l_nin_off = 0;

				$IFTRACE(g_trace, "[#%d] client -> <%.*s>: %d octets of Telnet", a_sd, $ASC(&a_serial->devname), l_nin_len);

				if ( !(1 & (l_sts = s_tn_feed (&l_tn, a_serial, a_sd, l_nin, &l_nin_off, &l_nin_len, l_n2t, &l_n2t_len))) )
					break;
				}
			else	{
				l_n2t_len = (int) l_cnt;
				l_n2t_off = 0;

				$IFTRACE(g_trace, "[#%d] client -> <%.*s>: %d octets", a_sd, $ASC(&a_serial->devname), l_n2t_len);
				}
			}

		if ( l_n2t_len )								/* Try at once - the line is O_NDELAY */
			{
			if ( 0 > (l_cnt = write(a_serial->fd, l_n2t + l_n2t_off, l_n2t_len - l_n2t_off)) )
				{
				if ( ((l_errno = errno) != EAGAIN) && (l_errno != EWOULDBLOCK) && (l_errno != EINTR) )
					{
					l_sts = s_tty_gone_errno (l_errno) ? s_tty_lost (a_serial, "write()", l_errno)
						: (int) $PUTMSG_FAO(T2R$__TTYSYSERR, a_serial->fd, &a_serial->devname, "write()", (int) l_cnt, l_errno);
					break;
					}
				}
			else	{
				l_n2t_off += (int) l_cnt;
				*a_net2tty += (uint64_t) l_cnt;

				if ( l_n2t_off == l_n2t_len )
					l_n2t_len = l_n2t_off = 0;
				}
			}

		/* Line -> client. VMIN = VTIME = 0: read() == 0 is "no data yet", not a hangup */
		if ( (!l_t2n_len) && (l_pfd[FD$K_TTY].revents & POLLIN) )
			{
			if ( 0 > (l_cnt = read(a_serial->fd, a_telnet ? l_tin : l_t2n, T2R$K_RAW_BUFSZ)) )
				{
				if ( ((l_errno = errno) != EAGAIN) && (l_errno != EWOULDBLOCK) && (l_errno != EINTR) )
					{
					l_sts = s_tty_gone_errno (l_errno) ? s_tty_lost (a_serial, "read()", l_errno)
						: (int) $PUTMSG_FAO(T2R$__TTYSYSERR, a_serial->fd, &a_serial->devname, "read()", (int) l_cnt, l_errno);
					break;
					}
				}
			else if ( l_cnt )
				{
				l_t2n_len = a_telnet ? s_tn_escape (l_tin, (int) l_cnt, l_t2n) : (int) l_cnt;
				l_t2n_off = 0;

				$IFTRACE(g_trace, "[#%d] <%.*s> -> client: %d octets", a_sd, $ASC(&a_serial->devname), l_t2n_len);
				}
			}

		if ( l_t2n_len && !l_hup )
			{
			if ( 0 > (l_cnt = send(a_sd, l_t2n + l_t2n_off, l_t2n_len - l_t2n_off, MSG_DONTWAIT | MSG_NOSIGNAL)) )
				{
				if ( (errno != EAGAIN) && (errno != EWOULDBLOCK) && (errno != EINTR) )
					{
					l_sts = $PUTMSG_FAO(T2R$__NETSYSERR, a_sd, "send()", (int) l_cnt, errno);
					break;
					}
				}
			else	{
				l_t2n_off += (int) l_cnt;
				*a_tty2net += (uint64_t) l_cnt;

				if ( l_t2n_off == l_t2n_len )
					l_t2n_len = l_t2n_off = 0;
				}
			}
		}

	s_tty_relay_mark (a_serial, 0);							/* SEND BREAK does it itself now */

	if ( l_purged )
		a_serial->raw_left = 0;
	else if ( *a_net2tty && !a_serial->nodev )					/* For s_tty_raw_leftover() */
		{
		a_serial->raw_left = 1;
		clock_gettime(CLOCK_MONOTONIC, &a_serial->raw_end);
		}

	s_tty_unlock (a_serial);

	return	l_sts;
}



/*
 *   DESCRIPTION: SEND BREAK of the control channel: send a BREAK to a serial line. A RAW or TELNET session
 *	holds the line for hours, so while one runs the request is handed to its thread (.brk_msec, taken by
 *	s_tty_relay_brk() when the line buffer of the session is empty: within T2R$K_RAW_POLL_MSEC on an idle
 *	line, later while a client pastes to a slow line) and its result is waited for: T2R$K_BRK_WAIT_MSEC for
 *	the session to take it (BRKTMO), T2R$K_BRK_HARD_MSEC more at most while it is being sent (BRKLATE). A
 *	request dropped by a session which ends at a takeover is handed to the next one if that one has started
 *	by then; otherwise it is sent here, if the new session does not hold the line already (DEVBUSY). Otherwise the line is taken here (a MODBUS exchange holds it for
 *	T2R$K_BRK_LOCK_MSEC at most, or DEVBUSY) and the BREAK is sent by this thread. A session which ends
 *	before it has taken the request leaves the line free: the request is sent here then.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line which a listener uses
 *	a_msec:		The duration, msec (T2R$K_BRK_MSEC_MIN .. _MAX)
 *
 *   OUTPUTS:
 *	a_relay:	1 - sent by a relay session, 0 - by this thread
 *
 *   RETURNS:
 *	T2R$__BRKSENT	- has been sent
 *	STS$K_WARN	- another SEND BREAK of the line is in progress (not signalled; the control channel has one
 *			  thread and waits for each request, so only a timed out one may be still in progress)
 *	T2R$__BRKTMO	- the session has not taken it in time, not sent (signalled)
 *	T2R$__BRKLATE	- the session has taken it, its result is not known yet: see the log (signalled)
 *	T2R$__DEVBUSY	- the line has not been taken in time (signalled)
 *	T2R$__DEVABSENT	- the device is absent (not signalled)
 *	otherwise	- see s_tty_break()
 */
int	t2r$tty_send_break (
		T2R$_SERIAL	*a_serial,
		int		a_msec,
		int		*a_relay
		)
{
int	l_rc, l_sts;
uint32_t l_gen;
struct timespec	l_now_ts, l_end_ts, l_tmo_ts = {.tv_sec = T2R$K_BRK_WAIT_MSEC / 1000, .tv_nsec = (T2R$K_BRK_WAIT_MSEC % 1000) * 1000000L},
		l_hard_ts = {.tv_sec = T2R$K_BRK_HARD_MSEC / 1000, .tv_nsec = (T2R$K_BRK_HARD_MSEC % 1000) * 1000000L};

	*a_relay = 0;

	pthread_mutex_lock(&a_serial->brklock);

	if ( a_serial->relay )
		{
		*a_relay = 1;

		if ( a_serial->brk_msec || a_serial->brk_busy )
			{
			pthread_mutex_unlock(&a_serial->brklock);

			return	STS$K_WARN;
			}

		l_gen = a_serial->brk_gen;
		__atomic_store_n(&a_serial->brk_msec, a_msec, __ATOMIC_RELAXED);	/* The session peeks at it without the lock */

		clock_gettime(CLOCK_MONOTONIC, &l_now_ts);				/* .brkcond runs by CLOCK_MONOTONIC */
		__util$add_time (&l_now_ts, &l_tmo_ts, &l_end_ts);

		__util$add_time (&l_end_ts, &l_hard_ts, &l_hard_ts);			/* The wait ends here whatever happens */

		while ( (l_gen == a_serial->brk_gen) && a_serial->relay )
			{
			/*
			 * A takeover: the old session has dropped the request at its end and the new one has
			 * started before we have got the lock back - hand the request to the new one.
			 */
			if ( !a_serial->brk_msec && !a_serial->brk_busy )
				__atomic_store_n(&a_serial->brk_msec, a_msec, __ATOMIC_RELAXED);

			if ( ETIMEDOUT != (l_rc = t2r$cond_waitmono(&a_serial->brkcond, &a_serial->brklock, &l_end_ts)) )
				continue;

			if ( !a_serial->brk_busy )					/* Not taken: cancel it */
				break;

			/*
			 * Being sent: the drain wait and the BREAK itself end in T2R$K_BRK_DRAIN_MSEC + <a_msec>;
			 * the kernel may still hang in its own drain (TCSBRKP) - the control thread does not
			 * wait for it past <l_hard_ts>, the session reports the result to its log.
			 */
			clock_gettime(CLOCK_MONOTONIC, &l_now_ts);

			if ( 0 <= __util$cmp_time (&l_now_ts, &l_hard_ts) )
				break;

			l_end_ts = l_hard_ts;
			}

		if ( l_gen != a_serial->brk_gen )					/* Done by the session */
			{
			l_sts = a_serial->brk_sts;
			pthread_mutex_unlock(&a_serial->brklock);

			return	l_sts;
			}

		if ( a_serial->brk_busy )						/* Taken, still being sent */
			{
			pthread_mutex_unlock(&a_serial->brklock);

			return	$PUTMSG_FAO(T2R$__BRKLATE, &a_serial->devname, T2R$K_BRK_WAIT_MSEC + T2R$K_BRK_HARD_MSEC);
			}

		__atomic_store_n(&a_serial->brk_msec, 0, __ATOMIC_RELAXED);

		if ( a_serial->relay )
			{
			pthread_mutex_unlock(&a_serial->brklock);

			return	$PUTMSG_FAO(T2R$__BRKTMO, &a_serial->devname, T2R$K_BRK_WAIT_MSEC);
			}

		*a_relay = 0;								/* The session has ended: do it here */
		}

	pthread_mutex_unlock(&a_serial->brklock);

	clock_gettime(CLOCK_REALTIME, &l_now_ts);					/* pthread_mutex_timedlock() runs by it */
	l_tmo_ts.tv_sec = T2R$K_BRK_LOCK_MSEC / 1000;
	l_tmo_ts.tv_nsec = (T2R$K_BRK_LOCK_MSEC % 1000) * 1000000L;
	__util$add_time (&l_now_ts, &l_tmo_ts, &l_end_ts);

	if ( (l_rc = t2r$mutex_timedlock(&a_serial->lock, &l_end_ts)) )
		return	$PUTMSG_FAO(T2R$__DEVBUSY, a_serial->fd, &a_serial->devname);

	if ( 1 & (l_sts = s_tty_reopen (a_serial)) )
		l_sts = s_tty_break (a_serial, a_msec, -1, "SEND BREAK of the operator");

	s_tty_unlock (a_serial);

	return	l_sts;
}
