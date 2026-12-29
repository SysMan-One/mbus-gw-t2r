
/*
**++
**
**  FACILITY: A yet another gateway for MODBUS (TCP 2 RTU)
**
**  ENVIRONMENT: Linux
**
**  DESCRIPTION: Data Srtuctures and constant definitions is supposed to be used across all MODBUS-TCP2RTU's modules
**
**
**  AUTHORS: StarLet Squad and Ruslan R. Laishev (AKA: BadAss sysman)
**
**  SPDX-License-Identifier: Apache-2.0
**
**  CREATION DATE:  10-AUG-2025
**
**  MODIFICATION HISTORY:
**
**	25-AUG-2026	RRL	X.00-04: $MBAP_PRINT/$RTU_PRINT do check <g_trace> before the call;
**				added T2R$K_ANSTMO_MSEC - a default answer timeout;
**				T2R$_LISTENER.target is filled as a plain ASCIIZ string now.
**
**	25-AUG-2026	RRL	X.00-04ECO01 / REV: 00.04.01 - Added T2R$K_BAUD_/DATABITS_/STOPBITS_/PORT_
**				MIN/MAX limit constants for validation of the configurable parameters.
**
**	14-OCT-2026	RRL	X.00-12 / REV: 00.12.00 - T2R$K_IDLE_TMO_SEC is replaced by T2R$K_IDLETMO_*
**				(<idletmo>), added T2R$K_CONNLM_* (<connlm>) and T2R$K_LISTEN_BACKLOG;
**				T2R$_LISTENER got .idletmo and the .sessions counter, T2R$_SESSION - the
**				back link .listener.
**
**	02-NOV-2026	CLD	X.00-13ECO07 / REV: 00.13.07 - Added T2R$K_SETTLE_MSEC (a pause after the
**				serial port set up).
**
**	02-NOV-2026	CLD	X.00-13ECO08 / REV: 00.13.08 - T2R$_SERIAL got .lategd_msec (<lategd>, the guard
**				window after a failed exchange), added T2R$K_LATEGD_MAX, T2R$K_USBGAP_MSEC.
**
**	02-NOV-2026	CLD	X.00-13ECO09 / REV: 00.13.09 - T2R$_SERIAL got .nodev and .reopen_ts (the device
**				is absent or lost, the next reopen attempt), added T2R$K_REOPEN_MSEC,
**				T2R$K_CHECK_MSEC and t2r$tty_check().
**
**	01-NOV-2026	CLD	X.00-14 / REV: 00.14.00 - The RAW (transparent) listener mode: T2R$K_MODE_*,
**				T2R$K_RAW_* constants, T2R$_LISTENER got .mode, .takeover and the current
**				raw session (.rawsess under .rawlock), t2r$tty_raw_relay().
**
**	06-NOV-2026	CLD	V.01-01 / REV: 01.01.00 - The control channel (T2R-CTL, mbus-ctl): T2R$_SESSION got
**				the registry links, a session id, the connect time and the counters
**				(requests, answers, errors, octets), the .reset mark; T2R$_LISTENER got the
**				.accepted/.rejected counters; added T2R$K_CTL_* constants, t2r$net_sess_walk(),
**				t2r$ctl_start(), t2r$ctl_stop().
**
**	07-NOV-2026	CLD	V.01-01 / REV: 01.01.00 - T2R$K_CTL_LINESZ is gone: the control channel speaks
**				AVProto TLV (src/t2r_ctlproto.h).
**
**	17-NOV-2026	CLD	V.01-01ECO01 / REV: 01.01.01 - t2r$tty_exec_req() got the socket of the client
**				(a_sd): a request of a client which has gone is dropped; added
**				T2R$K_LOCK_SLICE_MSEC.
**
**	17-NOV-2026	CLD	V.01-01ECO02 / REV: 01.01.02 - t2r$ctl_start() takes the path as an ASC;
**				T2R$_LISTENER.target and T2R$_SERIAL.devname are ASC, filled by __util$str2asc()
**				(were char [T2R$K_TTY_DEVNAME + 1]; T2R$K_TTY_DEVNAME is gone). RRL: the unused
**				IPv4_BYTES/IPv4_BYTES_FMT macros are gone.
**
**	22-NOV-2026	CLD	V.01-01ECO04 / REV: 01.01.04 - T2R$K_FLOW_*: the values of T2R$_SERIAL.flow (the
**				<flow> key of a serials record, was parsed nowhere); T2R$K_RAW_STALL_SEC, T2R$K_RAW_STALL_STEP (RAWSTALL).
**
**	22-NOV-2026	CLD	V.01-02ECO02 / REV: 01.02.02 - T2R$K_LATEGD_FLOOR: <lategd> is <iotmo> / 2 by default, not
**				less than this (a late answer to a read is not given to the next read, TheWorks 47-30).
**
**	22-NOV-2026	CLD	V.01-03 / REV: 01.03.00 - T2R$K_ANSTMO_MAX (the range of <iotmo> in the schema of the
**				settings, yaLIBCFG).
**
**	23-NOV-2026	CLD	V.01-04 / REV: 01.04.00 - T2R$K_BAUD_DEF, _DATABITS_DEF, _PARITY_DEF, _STOPBITS_DEF: what is
**				taken for a part of <chars> that is not usable (19200, 8, E, 1 - the default of the MODBUS
**				over Serial Line specification); t2r$tty_speed_ok().
**
**	25-NOV-2026	CLD	V.01-04ECO05 / REV: 01.04.05 - T2R$K_CTS_STEP_MSEC (CTSOFF);
**				.usbser, .cts_seen of T2R$_SERIAL.
**
**	25-NOV-2026	CLD	V.01-04ECO06 / REV: 01.04.06 - T2R$K_RAW_LEFT_MSEC, .raw_left, .raw_end of T2R$_SERIAL.
**
**	25-NOV-2026	CLD	V.01-04ECO07 / REV: 01.04.07 - .raw_wait of T2R$_SERIAL.
**
**	01-DEC-2026	CLD	V.01-04ECO12 / REV: 01.04.12 - <g_exit_flag>, <g_trace> are volatile sig_atomic_t (they were int: the
**				signal handler sets them, the threads read them) and are declared here, not in each module.
**
**	02-DEC-2026	CLD	V.01-04ECO13 / REV: 01.04.13 - .openerr of T2R$_SERIAL (t2r$tty_open() tells an absent device from
**				one which cannot be used).
**
**	04-DEC-2026	CLD	V.01-05 / REV: 01.05.00 - The TELNET listener mode (T2R$K_MODE_TELNET, $T2R_RELAY()) and
**				the BREAK of a line: T2R$K_BRK_*, .brklock, .brkcond, .brk_msec, .brk_busy, .brk_gen, .brk_sts,
**				.relay of T2R$_SERIAL; t2r$tty_raw_relay() takes <a_telnet>, t2r$tty_send_break().
**
**	29-DEC-2026	CLD	V.01-05ECO03 / REV: 01.05.03 - T2R$K_MAX_LISTENERS and T2R$K_MAX_SERIALS may be given before
**				this file (#ifndef): the ESP32 build (mbusgw-t2r-esp32) has no DRAM for 128 + 128 of them.
**
**	29-DEC-2026	CLD	V.01-06 / REV: 01.06.00 - The request pool: T2R$K_WORKERS_*, <g_workers>; the network buffer,
**				.netbuf, is in T2R$_SESSION (was on the stack of the session thread), .q_next - the queues.
**				The MQTT channel: T2R$_MQTT, <g_mqtt>, T2R$K_MQTT_*, t2r$mqtt_start()/_stop(), t2r$ctl_json().
**
**	29-DEC-2026	CLD	V.01-06 (cont.) - The queue of a line: .lq_head, .lq_tail, .lq_cond, .lq_on of T2R$_SERIAL;
**				<workers> are the network threads only now, T2R$K_WORKERS_DEF 2; .lq_ts of a session.
**--
*/


#ifndef	__MODBUS_TCP2RTU_DEFS__
#define __MODBUS_TCP2RTU_DEFS__	1

#include	<netinet/in.h>
#include	<arpa/inet.h>
#include	<termios.h>
#include	<pthread.h>
#include	<signal.h>

#include	"utility_routines.h"					/* Starlet's Utility/General purpose routines */
#include	"starlet.h"						/* FAO: fao_prm_t for the $PUTMSG_FAO parameters */
#include	"t2r_modbus.h"




#ifdef __cplusplus
extern "C" {
#endif




enum {
	T2R$K_STATE_IDLE = 0,

	T2R$K_STATE_READY,						/* Idle session context has been created */

	T2R$K_STATE_PDU_RECV,						/* Receiving whole MODBUS's PDU */
	T2R$K_STATE_PDU_ENQD,						/* Received MODBUS PDU is enqueued for processing */

	T2R$K_STATE_PDU_XMIT,						/* We have got an answer from RTU leg and sending answer MODBUS PDU */
	T2R$K_STATE_SHUT,						/* Session should be closed */

	T2R$K_STATE_EOL
};


#define		T2R$SZ_BUFF	2048
#ifndef	T2R$K_MAX_LISTENERS							/* A small target may set its own	*/
#define		T2R$K_MAX_LISTENERS	128
#endif
#ifndef	T2R$K_MAX_SERIALS
#define		T2R$K_MAX_SERIALS	128
#endif
#define		T2R$K_IDLETMO_DEF	60				/* Idle session timeout, seconds: <idletmo>	*/
#define		T2R$K_IDLETMO_MIN	1
#define		T2R$K_IDLETMO_MAX	86400
#define		T2R$K_CONNLM_DEF	32				/* Sessions per listener: <connlm>		*/
#define		T2R$K_WORKERS_DEF	2				/* <workers>: the network threads of the pool	*/
#define		T2R$K_WORKERS_MIN	1
#define		T2R$K_WORKERS_MAX	64
#define		T2R$K_CONNLM_MIN	1
#define		T2R$K_CONNLM_MAX	512
#define		T2R$K_LISTEN_BACKLOG	64				/* listen() queue of not yet accepted connections */
#define		T2R$K_NET_TMO_SEC	300				/* A timeout for reading data from network socket */
#define		T2R$K_ANSTMO_MSEC	1000				/* A default timeout to wait an answer on the RTU leg */
#define		T2R$K_ANSTMO_MAX	3600000				/* <iotmo> of a serial, msec: 1..this		*/
#define		T2R$K_SETTLE_MSEC	50				/* A pause after the serial port set up, then TCIOFLUSH */
#define		T2R$K_REOPEN_MSEC	1000				/* An absent or lost device is reopened this often	*/
#define		T2R$K_CHECK_MSEC	1000				/* The idle lines are checked for a hangup this often	*/
#define		T2R$K_LOCK_SLICE_MSEC	500				/* A waiter of the line checks its client this often	*/
#define		T2R$K_LATEGD_MAX	60000				/* <lategd>, msec; the default is <iotmo> / 2	*/
#define		T2R$K_LATEGD_FLOOR	100				/* ... but not less than this, msec		*/
#define		T2R$K_USBGAP_MSEC	20				/* A gap inside of an answer from an USB adapter: 16 msec
									   of the FTDI latency_timer plus a margin */

/*
 * The control channel (T2R-CTL): a local AF_UNIX socket, one AVProto TLV request per connection,
 * see src/t2r_ctlproto.h (the protocol), src/t2r_ctl.c and the mbus-ctl utility.
 */
#define		T2R$K_CTL_SOCK		"/var/run/mbusgw-t2r.sock"	/* The default path: /CONTROL=<path> or NONE	*/
#define		T2R$K_CTL_MODE		0660				/* Socket rights: the owner and the group only	*/
#define		T2R$K_CTL_TMO_MSEC	5000				/* A client must send its request in this time	*/
#define		T2R$K_CTL_POLL_MSEC	1000				/* <g_exit_flag> check interval			*/
#define		T2R$K_CTL_DRAIN_SEC	10				/* RESTART: wait the sessions to end at most	*/

/*
 * The RAW (transparent) mode of a listener: octets are relayed as is between a single TCP client
 * and the serial line, no MODBUS framing at all.
 */
enum	{
	T2R$K_MODE_MODBUS = 0,						/* MODBUS TCP (MBAP) <-> MODBUS RTU, the default */
	T2R$K_MODE_RAW,							/* A transparent octet stream TCP <-> serial line */
	T2R$K_MODE_TELNET						/* RAW with the Telnet framing (RFC 854): IAC BRK is a BREAK */
};

#define	$T2R_RELAY(mode)	((mode) != T2R$K_MODE_MODBUS)		/* RAW or TELNET: a single client relay of octets */

/*
 * The flow control of a serial line, <flow> of a serials record. The values index s_flow_tbl[] of T2R-MAIN.
 * Linux termios has no DSR/DTR flow control, so there is no such value.
 */
enum	{
	T2R$K_FLOW_NONE = 0,						/* No flow control, the default */
	T2R$K_FLOW_XONXOFF,						/* IXON | IXOFF: in-band XON (0x11) / XOFF (0x13) */
	T2R$K_FLOW_RTSCTS						/* CRTSCTS: the RTS/CTS hardware handshake */
};

#define		T2R$K_RAW_BUFSZ		4096				/* A relay buffer per direction, octets		*/
#define		T2R$K_RAW_POLL_MSEC	1000				/* <g_exit_flag> and <idletmo> check interval	*/
#define		T2R$K_RAW_STALL_SEC	10				/* A gone client's data: the line may not move this + <iotmo> */
#define		T2R$K_RAW_STALL_STEP	2048				/* ... + the air time of this: TIOCOUTQ of an USB adapter falls by URBs */
#define		T2R$K_RAW_LEFT_MSEC	5000				/* A RAW session waits for CTS at the start, at most	*/
#define		T2R$K_CTS_STEP_MSEC	5				/* CTS is off: check it again after this	*/
#define		T2R$K_RAW_KAIDLE	30				/* TCP keepalive: idle seconds before probing	*/
#define		T2R$K_RAW_KAINTVL	10				/* TCP keepalive: seconds between probes	*/
#define		T2R$K_RAW_KACNT		3				/* TCP keepalive: unanswered probes = dead peer	*/

/*
 * The BREAK of a serial line: by IAC BRK of a TELNET client or by SEND BREAK of the control channel.
 * The kernel takes the duration in 100 msec units (TCSBRKP): a value is rounded up to them.
 */
#define		T2R$K_BRK_MSEC_DEF	300				/* The duration of a BREAK, msec		*/
#define		T2R$K_BRK_MSEC_MIN	100
#define		T2R$K_BRK_MSEC_MAX	5000
#define		T2R$K_BRK_DRAIN_MSEC	2000				/* The output must leave the line before it, at most */
#define		T2R$K_BRK_LOCK_MSEC	3000				/* SEND BREAK on a line busy with a MODBUS exchange */
#define		T2R$K_BRK_WAIT_MSEC	(T2R$K_RAW_POLL_MSEC + 2000)	/* SEND BREAK: a relay session must take it in this */
#define		T2R$K_BRK_HARD_MSEC	(T2R$K_BRK_DRAIN_MSEC + T2R$K_BRK_MSEC_MAX + 1000)	/* ... and send it in this more */

/*
 * Limits for validation of the has been configured parameters of a serial line and a listener
 */
#define		T2R$K_BAUD_MIN		50				/* Slowest POSIX line rate			*/
#define		T2R$K_BAUD_MAX		4000000				/* B4000000 - fastest one			*/
#define		T2R$K_DATABITS_MIN	5				/* CS5						*/
#define		T2R$K_DATABITS_MAX	8				/* CS8						*/
#define		T2R$K_STOPBITS_MIN	1
#define		T2R$K_STOPBITS_MAX	2

#define		T2R$K_BAUD_DEF		19200				/* <chars> not usable: the default of the MODBUS	*/
#define		T2R$K_DATABITS_DEF	8				/* over Serial Line specification, 19200 8 E 1	*/
#define		T2R$K_PARITY_DEF	'E'
#define		T2R$K_STOPBITS_DEF	1
#define		T2R$K_PORT_MIN		1				/* TCP port range				*/
#define		T2R$K_PORT_MAX		65535


#define		T2R$K_TS_FNCODE	(MODBUS$K_FN_READ_HOLDING_REGISTERS)
#define		T2R$K_TS_BASE_REG0	8135
#define		T2R$K_TS_UNIT		135

typedef struct	t2r$_desc {
	int	sz,
		len;
	char	data[0];
} T2R$_DESC;

#define	$DESCRIPTOR_S(dsc_name, dsc_sz) struct {int sz; int len; char data[dsc_sz];} dsc_name;  dsc_name.sz = dsc_sz; dsc_name.len = 0;

enum {
	__SERIAL_RS485 = 0,
	__SERIAL_ADDTS
};

enum {
	T2R$M_SERIAL_RS485 = (1 << __SERIAL_RS485),			/* RS485 specific initialization */
	T2R$M_SERIAL_ADDTS = (1 << __SERIAL_ADDTS),			/* Add TimeStamp at end of response PDU */

};

typedef struct	t2r$_serial {
		int	state;						/* Session state, see T2R$K_STATE_* constants */
	pthread_mutex_t	lock;						/* Coordinate an access between multiple TCP clients */

		int	fd;						/* I/O descriptor for serial device */
	struct timespec						/* See <pdutmo> */
			inter_pdu_ts;

	ASC		devname;					/* "COM1", "/dev/ttyS0" (__util$str2asc(): sts NUL-terminated, for open()) */


		int	flags;						/* Optional RS485 specific initialization */

		int	baud,						/* Bits-per-second rate of serial line */
			stopbits,
			databits,
			parity,
			flow;						/* T2R$K_FLOW_* */

		int	anstmo_msec,					/* A time to wait an answer for has been sent request */
			inter_pdu_usec,					/* A delay before and after PDU on RTU */
			onebyte_time_usec,				/* Estimated time to send byte over serial line in nanoseconds */
			lategd_msec;					/* A guard window after a failed exchange: <lategd> */

		int	usbser,						/* A port of the usb-serial core, see s_tty_is_usbserial() */
			cts_seen;					/* CTS has been seen on: an "off" of it can be trusted */
		int	nodev;						/* The device is absent or lost: .fd = -1, reopen by .devname */
		int	openerr;					/* errno of the last failed s_tty_open(), 0 - it has opened */
		int	raw_left;					/* A RAW session may have left its output, see s_tty_raw_leftover() */
	struct timespec	raw_end,					/* CLOCK_MONOTONIC of the end of that session */
			raw_wait;					/* - of the end of the last wait for CTS at a start */
	struct timespec	reopen_ts;					/* CLOCK_MONOTONIC of the next reopen attempt */

	/*
	 * SEND BREAK of the control channel, see t2r$tty_send_break(): a relay session holds .lock for
	 * hours, so the request is handed to its thread under .brklock and its result is waited for.
	 */
	pthread_mutex_t	brklock;					/* Guards the fields below			*/
	pthread_cond_t	brkcond;					/* .brk_gen has changed or .relay has gone	*/
		int	relay,						/* A RAW/TELNET session runs on the line	*/
			brk_msec,					/* A request for the session, msec; 0 - none	*/
			brk_busy,					/* The session has taken it and is sending it	*/
			brk_sts;					/* The status of the last one sent by the session */
		uint32_t brk_gen;					/* +1 for every request done by the session	*/

		uint8_t	ts_unit_nr,
			ts_fncode;

		uint16_t ts_base_reg0;

	struct termios	savedtios,
			tios;

	/*
	 * The queue of the line (T2R-NET, V.01-06): the MODBUS sessions with a whole request wait here for the thread of
	 * the line (s_net_line()); a slow or dead line holds only its own queue. Under s_pool_lock of T2R-NET.
	 */
	struct t2r$__session *lq_head, *lq_tail;
	pthread_cond_t	lq_cond;					/* A session is in the queue		*/
		int	lq_on;						/* The thread of the line runs		*/
} T2R$_SERIAL;



typedef struct	t2r$_listener {
		int	fd,						/* Network socket descriptor */
			proto,						/* IPPROTO_TCP or IPPROTO_UDP */
			iotmo,
			connlm,						/* Connection limit on this listener */
			idletmo,					/* Idle session timeout, seconds */
			sessions,					/* Active sessions, __atomic_*() only */
			mode,						/* T2R$K_MODE_MODBUS, _RAW or _TELNET */
			takeover;					/* RAW/TELNET: a new client kicks the current one */
	uint32_t	accepted,					/* Connections accepted / rejected since the start, */
			rejected;					/* written by the dispatcher thread only	*/
	struct sockaddr_in sk;						/* Socket address structure: TCP, 0.0.0.0:502 */
	ASC		target;						/* "COM1", "/dev/ttyS0" (__util$str2asc()) */

	T2R$_SERIAL	*serial;					/* A context to has been defined serial device */

	pthread_mutex_t	rawlock;					/* RAW: guards .rawsess */
	struct t2r$__session *rawsess;					/* RAW: the current session, NULL - none */
} T2R$_LISTENER;





typedef struct	t2r$__session {
		int	state;						/* Session state, see T2R$K_STATE_* constants */

	struct timespec	lastio_ts;					/* Timestamp of last I/O operation on the session */

		int	sd;						/* Network socket descriptor */
	struct sockaddr_in sk;						/* Socket address structure */

		void	*netbuf_dsc;					/* A descriptor of buffer for network I/O: &.netbuf */
		int	datalen;					/* A size of data to be read from the network */

	/*
	 * The request pool (T2R-NET, V.01-06): a MODBUS session belongs either to the dispatcher (its socket is
	 * polled) or to one worker (queued, or a request in work) - never to both, so the fields below and
	 * the MODBUS state above need no lock. The buffer lives in the session: a request may come by pieces,
	 * each piece read by another worker.
	 */
	struct {
		int	sz, len;					/* As T2R$_DESC				*/
		char	data [2 * MODBUS$SZ_MAXPDU];
		} netbuf;
	struct t2r$__session *q_next;					/* The work, line or return queue	*/
	struct timespec	lq_ts;						/* Put into the line queue: CLOCK_MONOTONIC	*/


	T2R$_SERIAL	*target;
	T2R$_LISTENER	*listener;					/* The listener which has accepted the session */

	/*
	 * The registry of the live sessions (T2R-NET, see t2r$net_sess_walk()): what the control channel
	 * shows and resets. The counters have a single writer - the session's own thread - and are only
	 * read by the control thread under the registry lock: no atomics (a 32-bit CPU has no cheap 64-bit
	 * ones), a torn read may at worst glitch a displayed number once.
	 */
	struct t2r$__session *reg_next,					/* The registry list, under the registry lock	*/
			*reg_prev;
		uint32_t id;						/* A session id: 1, 2, 3 ... never reused	*/
		time_t	start;						/* CLOCK_REALTIME of the accept()		*/
		int	reset;						/* Is reset by the operator (RESET CONNECTIONS)	*/
		uint64_t nreq,						/* MODBUS: whole requests received		*/
			nans,						/* MODBUS: answers sent (exceptions too)	*/
			nerr,						/* MODBUS: exception answers + failed requests	*/
			nrx,						/* Octets from the client (RAW: to the line)	*/
			ntx;						/* Octets to the client (RAW: from the line)	*/
} T2R$_SESSION;


int	t2r$net_start_listeners (void);
int	t2r$net_stop_listeners (void);
int	t2r$net_sess_walk (int (*a_actrtn) (T2R$_SESSION *a_session, void *a_arg), void *a_arg);
int	t2r$net_sess_count (void);

int	t2r$ctl_start (const ASC *a_path);
int	t2r$ctl_stop (void);
int	t2r$ctl_json (char *a_req, size_t a_reqlen, char **a_ans, size_t *a_anslen, int *a_restart);


/*
 * Set by the signal handler of T2R-MAIN (SIGTERM/SIGINT/SIGQUIT, SIGUSR1), read by every thread: volatile sig_atomic_t, so that
 * each test reads the memory. Defined in T2R-MAIN (g_trace - in MBUS-CTL too, for the dump macros below).
 */
extern	volatile sig_atomic_t	g_exit_flag, g_trace;

extern	int	g_workers;						/* <workers>: the threads of the request pool (T2R-NET)	*/

/*
 * The MQTT channel (T2R-MQTT, V.01-06): the <mqtt> group of the settings file
 */
#define		T2R$K_MQTT_KEEPALIVE_DEF	30				/* Seconds					*/
#define		T2R$K_MQTT_STATUS_DEF		60				/* SHOW GATEWAY to <prefix>/<id>/state, seconds	*/
#define		T2R$K_MQTT_REQMAX		1024				/* The longest command (a JSON object)		*/

typedef struct	t2r_mqtt_t {
	int	enabled;						/* The <mqtt> group is in the settings	*/
	ASC	uri,							/* mqtt://host[:port] (ESP32: mqtts:// too)	*/
		id,							/* The client id and the topic level	*/
		prefix,							/* The first topic level, "t2r"		*/
		user, pass;
	int	keepalive, status;					/* Seconds; status 0 - no periodic state	*/
} T2R$_MQTT;

extern	T2R$_MQTT	g_mqtt;

int	t2r$mqtt_start (void);
int	t2r$mqtt_stop (void);

/*
 *  Both dump macros do check <g_trace> BEFORE the call: the routines convert a whole PDU
 *  to a hex string, so we do not want to pay for it (and to touch the data) in a silent mode.
 */
#define	$MBAP_PRINT(a_pref,a_data,a_datalen)	do { if ( g_trace ) \
		t2r$mbap_print(__MODULE__, __FUNCTION__, __LINE__, a_pref, a_data, a_datalen); } while (0)

void	t2r$mbap_print (const char *a__mod, const char *a__fi, const int a__li,
			const char *a_pref, const char *a_data, int a_datalen);


#define	$RTU_PRINT(a_pref,a_data,a_datalen,a_crc)	do { if ( g_trace ) \
		t2r$rtu_print(__MODULE__, __FUNCTION__, __LINE__, a_pref, a_data, a_datalen, a_crc); } while (0)

void	t2r$rtu_print (const char *a__mod, const char *a__fi, const int a__li,
		const char *a_pref, const void *a_data, int a_datalen, uint16_t a_crc);

int	t2r$tty_open(T2R$_SERIAL *);
int	t2r$tty_close(T2R$_SERIAL *);
int	t2r$tty_exec_req(T2R$_SERIAL *, int a_sd, void *a_req_dsc, void *a_resp_dsc, uint8_t *a_excode);
int	t2r$tty_check(T2R$_SERIAL *);
int	t2r$tty_speed_ok(int a_speed);
int	t2r$tty_raw_relay(T2R$_SERIAL *, int a_sd, int a_idletmo, int a_telnet, uint64_t *a_net2tty, uint64_t *a_tty2net);
int	t2r$tty_send_break(T2R$_SERIAL *, int a_msec, int *a_relay);

#ifdef __cplusplus
}
#endif

#endif	/*	__MODBUS_TCP2RTU_DEFS__	*/
