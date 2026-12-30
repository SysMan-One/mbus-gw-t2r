#define	__MODULE__	"T2R-NET"
#define	__IDENT__	"V.01-06"
#define	__REV__		"01.06.00"

/*
**++
**
**  FACILITY: A yet another TCP to RTU gateway for MODBUS
**
**  ENVIRONMENT: Linux
**
**  DESCRIPTION: A set of routines related to network I/O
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
**				s_net_listener(): fixed a detection of the accept() failure (the condition
**				was always false), calloc() check, sockaddr length is reset before every
**				accept(), EINTR/error handling of poll();
**				s_net_session(): pthread_detach() - the session threads were never joined
**				(a resource leak), added the missing return statement;
**				s_net_mbap_rx(): the MBAP header is not parsed until it is received as a
**				whole (a read of an uninitialized memory), added the protocol identifier
**				and the minimal length checks, fixed the missing $LOG argument;
**				t2r$net_start_listeners(): the target device is opened BEFORE the socket
**				is published to the poll() array, the pollfd array is initialized properly,
**				the listening socket is not leaked on the error paths.
**
**	25-AUG-2026	RRL	X.00-04ECO02 / REV: 00.04.02 - Commenting only, no functional change:
**				every routine has been supplied by the standard DESCRIPTION/INPUTS/
**				OUTPUTS/RETURNS header block with the detailed parameters description.
**
**	25-AUG-2026	RRL	X.00-06 / REV: 00.06.00 - The listener lifecycle diagnostics are signalled
**				via $PUTMSG_FAO by the coded catalogue messages now: LSNRRDY, LSNRERR.
**
**	25-AUG-2026	RRL	X.00-07 / REV: 00.07.00 - The client connect/disconnect events are
**				signalled via $PUTMSG_FAO by the coded NETCONN/NETDISCN messages;
**				the duplicating "Start session" line is removed (NETCONN covers it).
**
**	14-OCT-2026	RRL	X.00-09 / REV: 00.09.00 - The "peer close connection" is an ordinary end of
**				a client session: it is logged as -I- instead of -W-; the routines still
**				return STS$K_WARN, so the session is closed as before.
**
**	14-OCT-2026	RRL	X.00-11 / REV: 00.11.00 - The logging is FAO-only: every $LOG() is replaced by
**				$PUTMSG_FAO() with a coded message (PEERCLOSE, NETSYSERR, SESSFAIL, ...);
**				the dead commented-out $LOG() in s_net_recvn() is removed.
**
**	14-OCT-2026	RRL	X.00-12 / REV: 00.12.00 - <connlm>: the listener counts its sessions (atomic) and
**				rejects one more at once (CONNLIMIT); listen() gets its own backlog
**				T2R$K_LISTEN_BACKLOG (was <connlm>); the idle timeout is <idletmo> of the
**				listener (was T2R$K_IDLE_TMO_SEC = 1200).
**
**	14-OCT-2026	RRL	X.00-12ECO01 / REV: 00.12.01 - The routine headers are brought in line with the code
**				(s_net_mbap_tx() had a copy of the s_net_mbap_rx() header, s_net_session()
**				documented a wrong parameter); LSNRABRT shows the socket before it is closed
**				(was always #-1).
**
**	14-OCT-2026	RRL	X.00-12ECO02 / REV: 00.12.02 - SO_REUSEPORT is not set on the listening sockets: a second
**				instance of the gateway was bound to the same ports silently and the kernel
**				split the clients between both processes; now its bind() fails (LSNRERR,
**				errno 98). SO_REUSEADDR is kept for a quick restart.
**
**	14-OCT-2026	RRL	X.00-13ECO01 / REV: 00.13.01 - t2r$net_stop_listeners(): DEVCLSERR was signalled
**				twice - t2r$tty_close() signals it itself.
**
**	02-NOV-2026	CLD	X.00-13ECO09 / REV: 00.13.09 - A listener is not skipped when its device is absent at
**				the start (DEVABSENT: it is opened later); the listener thread calls
**				t2r$tty_check() for every serial every T2R$K_CHECK_MSEC (a replugged USB
**				adapter of an idle line is closed and reopened); no REQFAIL for exception 10
**				(the device is absent - DEVLOST/DEVABSENT has told it once, not per request).
**
**	01-NOV-2026	CLD	X.00-14 / REV: 00.14.00 - The RAW listener mode: s_net_session() hands a RAW
**				session to t2r$tty_raw_relay(); s_net_listener() keeps one session per RAW
**				listener - a new client takes the line over (shutdown() of the old socket,
**				RAWKICK) or is rejected when <takeover> is 0 (RAWBUSY); the RAW sockets get
**				the TCP keepalive (a dead client is dropped in ~1 minute).
**
**	06-NOV-2026	CLD	V.01-01 / REV: 01.01.00 - The registry of the live sessions for the control channel
**				(T2R-CTL): s_net_sess_add()/s_net_sess_del(), t2r$net_sess_walk(),
**				t2r$net_sess_count(); a session is registered before its thread starts and
**				leaves the registry BEFORE close() of its socket (the same rule as .rawsess);
**				the sessions count the requests, answers, errors and octets, the listeners -
**				the accepted and rejected connections; a session reset by the operator does
**				not report NETPOLLEV. The data path is not changed otherwise.
**
**	17-NOV-2026	CLD	V.01-01ECO01 / REV: 01.01.01 - s_net_session(): the client socket is given to
**				t2r$tty_exec_req() - a request of a client which has gone is dropped (STS$K_WARN,
**				PEERCLOSE, not an error of the session) and the session ends at once, its <connlm>
**				slot is free; an answer which has been sent by one send() completes the exchange
**				at once (was: one more poll() for POLLOUT - an extra round, the closed client then
**				was seen as NETPOLLEV and its slot was held a bit longer); the idle time of the
**				session is counted from the end of the answer.
**
**	17-NOV-2026	CLD	V.01-01ECO02 / REV: 01.01.02 - The device name of a serial (an ASC now) goes to
**				TGTOPNERR, LSNRRDY, RAWSTART, RAWSTOP by !AC. s_sess_nr is stored atomically
**				under the registry lock and read by an atomic load: t2r$net_sess_count() takes no
**				lock (was: the registry mutex around one load).
**
**	22-NOV-2026	CLD	V.01-02 / REV: 01.02.00 - RRL: the product version V.01-02 (package 1.2.0), no code
**				change in this module.
**
**	22-NOV-2026	CLD	V.01-03 / REV: 01.03.00 - RRL: the product version V.01-03 (package 1.3.0), no code
**				change in this module.
**
**	23-NOV-2026	CLD	V.01-04 / REV: 01.04.00 - RRL: the product version V.01-04 (package 1.4.0), no code
**				change in this module.
**
**	01-DEC-2026	CLD	V.01-04ECO01 / REV: 01.04.01 - s_net_mbap_rx(): the PDU of a request is 253 octets at most
**				(MODBUS$SZ_PAYLOAD, the MBAP length field 2..254), was 256: a length field of 255..257 went to
**				the line as an RTU frame of 257..259 octets (over the 256 of MODBUS RTU; 257 - with the CRC 0x0000). s_net_sendn(): send() with
**				MSG_DONTWAIT, EAGAIN is "nothing sent yet": a client which sends requests and does not read the
**				answers held its session thread in send() for ever (a zero window is never timed out by TCP).
**				While an answer is sent the session polls for POLLOUT only, so the requests piled up behind it
**				neither spin the loop nor renew <lastio_ts>: after T2R$K_NET_TMO_SEC without progress - NETWRTMO.
**
**	01-DEC-2026	CLD	V.01-04ECO02 / REV: 01.04.02 - <g_exit_flag>, <g_trace> come from t2r_defs.h (volatile sig_atomic_t),
**				were extern int here; no change of behaviour.
**
**	04-DEC-2026	CLD	V.01-05 / REV: 01.05.00 - A TELNET listener is served as a RAW one ($T2R_RELAY()): one
**				client, the takeover, the keepalive; t2r$tty_raw_relay() is told to speak Telnet.
**
**	29-DEC-2026	CLD	V.01-06 / REV: 01.06.00 - The request pool: a MODBUS session has no thread of its own. The
**				dispatcher (s_net_listener()) polls the eventfd, the listeners and the idle MODBUS sessions; a
**				session with an event goes to the work queue, one of <workers> threads (s_net_worker(),
**				s_net_serve()) does what can be done without waiting for the network and gives it back
**				(s_net_give_back(): the return queue + the eventfd). The timeouts of the sessions are checked by
**				the dispatcher (s_net_check()); s_net_sess_end() ends a session for any owner. A RAW/TELNET
**				session keeps its thread (s_net_relay()). The MODBUS logic of an exchange is that of V.01-05.
**				A worker waits for its line: clients of a slow (or dead) line can hold all the workers, the other
**				lines wait meanwhile - <workers> above the lines in use at once. recv() never blocks (MSG_DONTWAIT).
**				At the exit the dispatcher ends every MODBUS session (RESTART: the session count comes to 0).
**
**	29-DEC-2026	CLD	V.01-06 (cont.) - The queue of a line: a worker of the pool does the network only (s_net_netio():
**				a part of a request, the rest of an answer) and puts a whole request into the queue of its line;
**				the thread of the line (s_net_line(), one per line of a MODBUS listener) runs the requests one by
**				one (s_net_exec()) and sends the answer. A slow or dead line holds only its own queue. The request
**				of a client which has gone while it was queued is dropped by the rule of the wait for the line
**				lock (V.01-01ECO01): an RST or a hangup always, a FIN after T2R$K_LOCK_SLICE_MSEC of the wait - at
**				its turn, and by the dispatcher every T2R$K_LOCK_SLICE_MSEC (s_net_line_sweep()): the <connlm> slot
**				of a client which has gone is free at once, as with the line lock wait of V.01-05.
**	30-DEC-2026	CLD	V.01-06 (cont.) - macOS hosts (T2R-HOST): the dispatcher's wake-up (eventfd, a pipe there), a client's
**				socket O_NONBLOCK (MSG_DONTWAIT alone may wait there), a client's FIN as POLLHUP ($T2R_SOCK_DEAD).
**--
*/

#include	<time.h>
#include	<stdio.h>
#include	<stdlib.h>
#include	<errno.h>
#include	<unistd.h>
#include	<poll.h>
#include	<netinet/tcp.h>
#include	<stdint.h>


#define		__FAC__	"T2R"
#define		__TFAC__ __FAC__ ": "					/* Special prefix for $TRACE			*/

#include	"utility_routines.h"
#include	"t2r_defs.h"
#include	"t2r_msgs.h"
#include	"t2r_modbus.h"




extern T2R$_LISTENER	g_listeners[];
extern int		g_listeners_nr;

extern T2R$_SERIAL	g_serials[];						/* Is used by t2r$net_stop_listeners() */
extern int		g_serials_nr;
static struct pollfd	s_pfd_lsnr[T2R$K_MAX_LISTENERS];			/* Initialized in t2r$net_start_listeners() */

static const	int	s_one = 1;

/*
 * The registry of the live sessions: a doubly linked list under a mutex. The dispatcher adds a session
 * before its thread starts, the session removes itself before close() of its socket - so a holder of
 * the lock always sees an open descriptor of a live session (and may shutdown() it, see T2R-CTL).
 */
static pthread_mutex_t	s_sess_lock = PTHREAD_MUTEX_INITIALIZER;
static T2R$_SESSION	*s_sess_head;						/* The newest session first		*/
static uint32_t		s_sess_seq;						/* The last given session id		*/
static int		s_sess_nr;						/* Sessions in the registry: written under	*/
										/* s_sess_lock, read by an atomic load	*/



/*
 *   DESCRIPTION: Put a new session into the registry and give it the next session id. Is called by the
 *	dispatcher thread before the session thread is started.
 *
 *   INPUTS:
 *	a_session:	A session context
 *
 *   OUTPUTS:
 *	a_session:	.id, .reg_next, .reg_prev
 *
 *   IMPLICIT OUTPUTS:
 *	s_sess_head, s_sess_seq, s_sess_nr
 *
 *   RETURNS:
 *	NONE
 */
static void	s_net_sess_add (
		T2R$_SESSION	*a_session
		)
{
	pthread_mutex_lock(&s_sess_lock);

	a_session->id = ++s_sess_seq;
	a_session->reg_prev = NULL;

	if ( (a_session->reg_next = s_sess_head) )
		s_sess_head->reg_prev = a_session;

	s_sess_head = a_session;
	__atomic_store_n(&s_sess_nr, s_sess_nr + 1, __ATOMIC_RELAXED);	/* One writer at a time (the lock): a plain	*/
										/* store, no read-modify-write is needed	*/

	pthread_mutex_unlock(&s_sess_lock);
}



/*
 *   DESCRIPTION: Remove a session from the registry. Must be called BEFORE close() of its socket: the
 *	control thread does shutdown() of a registered session's descriptor under the same lock.
 *
 *   INPUTS:
 *	a_session:	A session context
 *
 *   IMPLICIT OUTPUTS:
 *	s_sess_head, s_sess_nr
 *
 *   RETURNS:
 *	NONE
 */
static void	s_net_sess_del (
		T2R$_SESSION	*a_session
		)
{
	pthread_mutex_lock(&s_sess_lock);

	if ( a_session->reg_prev )
		a_session->reg_prev->reg_next = a_session->reg_next;
	else	s_sess_head = a_session->reg_next;

	if ( a_session->reg_next )
		a_session->reg_next->reg_prev = a_session->reg_prev;

	a_session->reg_next = a_session->reg_prev = NULL;
	__atomic_store_n(&s_sess_nr, s_sess_nr - 1, __ATOMIC_RELAXED);

	pthread_mutex_unlock(&s_sess_lock);
}



/*
 *   DESCRIPTION: Call a routine for every live session, the newest one first, under the registry lock.
 *	The routine may read the session and shutdown() its socket, it must not close() the socket,
 *	free the session or block for long: the dispatcher and the sessions wait for the lock meanwhile.
 *	A non-success status of the routine stops the walk.
 *
 *   INPUTS:
 *	a_actrtn:	A routine to call: a_actrtn(<session>, <a_arg>)
 *	a_arg:		An argument to be passed to the routine
 *
 *   IMPLICIT INPUTS:
 *	s_sess_head
 *
 *   RETURNS:
 *	STS$K_SUCCESS, or the status of the routine which has stopped the walk
 */
int	t2r$net_sess_walk (
		int	(*a_actrtn) (T2R$_SESSION *a_session, void *a_arg),
		void	*a_arg
		)
{
int	l_rc = STS$K_SUCCESS;

	pthread_mutex_lock(&s_sess_lock);

	for (T2R$_SESSION *l_session = s_sess_head; l_session; l_session = l_session->reg_next)
		{
		if ( !(1 & (l_rc = a_actrtn(l_session, a_arg))) )
			break;
		}

	pthread_mutex_unlock(&s_sess_lock);

	return	l_rc;
}



/*
 *   DESCRIPTION: Return the number of the live sessions (RESTART waits them to end, SHOW GATEWAY shows
 *	it). One atomic load, no lock: a value of a moment is all the callers need.
 *
 *   IMPLICIT INPUTS:
 *	s_sess_nr
 *
 *   RETURNS:
 *	the number of the sessions in the registry
 */
int	t2r$net_sess_count (void)
{
	return	__atomic_load_n(&s_sess_nr, __ATOMIC_RELAXED);
}


/*
 *   DESCRIPTION: Read a next portion of data from the session's TCP socket into the network
 *	buffer of the session. A single recv() call is performed: the routine is driven by the
 *	session's state machine and is called until <datalen> octets are accumulated.
 *
 *   INPUTS:
 *	a_session:	A context of the network session; .sd - socket, .datalen - octets still
 *			to be read, .netbuf_dsc - a descriptor of the accumulating buffer
 *
 *   OUTPUTS:
 *	a_session:	.netbuf_dsc->len is advanced by the has been read octets,
 *			.datalen is decreased accordingly
 *
 *   RETURNS:
 *	condition code; STS$K_WARN - the peer has closed the connection
 */
static int	s_net_recvn (
		T2R$_SESSION	*a_session
		)
{
int	l_rc;
T2R$_DESC	*l_netbuf_dsc = a_session->netbuf_dsc;



											/* Read a data from socket */
	/*
	 * Never blocks (V.01-06): a worker of the pool reads what the dispatcher's poll() has seen, a readiness
	 * which has gone meanwhile is "nothing yet" - the session goes back to the dispatcher
	 */
	if ( !(l_rc = recv(a_session->sd, l_netbuf_dsc->data + l_netbuf_dsc->len, a_session->datalen, MSG_NOSIGNAL | MSG_DONTWAIT)) )
		return	$PUTMSG_FAO(T2R$__PEERCLOSE, a_session->sd), STS$K_WARN;

	if ( (0 > l_rc) && ((errno == EAGAIN) || (errno == EWOULDBLOCK) || (errno == EINTR)) )
		return	STS$K_SUCCESS;

	if ( 0 > l_rc )									/* Check return status */
		return	$PUTMSG_FAO(T2R$__NETSYSERR, a_session->sd, "recv()", l_rc, errno);


	l_netbuf_dsc->len += l_rc;							/* Adjust count of data in the buffer */
	a_session->datalen -= l_rc;							/* Adjust data to be read at next iteration ? */
	a_session->nrx += (uint64_t) l_rc;						/* SHOW CONNECTIONS */


	return	STS$K_SUCCESS;
}



/*
 *   DESCRIPTION: Send a next portion of data from the network buffer of the session to the
 *	session's TCP socket. A single send() call is performed: the routine is called by the
 *	session's state machine until the whole buffer is transmitted.
 *
 *   INPUTS:
 *	a_session:	A context of the network session; .sd - socket, .datalen - octets already
 *			sent, .netbuf_dsc - a descriptor of the buffer to be transmitted
 *
 *   OUTPUTS:
 *	a_session:	.datalen is advanced by the has been sent octets
 *
 *   RETURNS:
 *	STS$K_SUCCESS	- a portion has been sent, nothing could be sent now (EAGAIN: the client does not read,
 *			  the caller waits for POLLOUT) or nothing is left (ALLSENT is signalled)
 *	STS$K_WARN	- send() has returned 0 (PEERCLOSE is signalled)
 *	T2R$__NETSYSERR	- send() failed
 */
static int	s_net_sendn (
		T2R$_SESSION	*a_session
		)
{
int	l_rc;
T2R$_DESC	*l_netbuf_dsc = a_session->netbuf_dsc;

	if ( a_session->datalen == l_netbuf_dsc->len )					/* Just to check that we need to do anything ? */
		return	$PUTMSG_FAO(T2R$__ALLSENT, a_session->sd, a_session->datalen), STS$K_SUCCESS;


											/* Send a data to socket */
	/*
	 * Never blocks: a client which does not read its answers fills the window, a blocking send() would hold
	 * the session thread (and its <connlm> slot) for ever. The rest goes out on POLLOUT (T2R$K_STATE_PDU_XMIT).
	 */
	if ( !(l_rc = send(a_session->sd, l_netbuf_dsc->data + a_session->datalen, l_netbuf_dsc->len - a_session->datalen,
			MSG_NOSIGNAL | MSG_DONTWAIT)) )
		return	$PUTMSG_FAO(T2R$__PEERCLOSE, a_session->sd), STS$K_WARN;

	if ( 0 > l_rc )									/* Check return status */
		{
		if ( (errno == EAGAIN) || (errno == EWOULDBLOCK) || (errno == EINTR) )
			return	STS$K_SUCCESS;						/* Nothing has gone yet: wait for POLLOUT */

		return	$PUTMSG_FAO(T2R$__NETSYSERR, a_session->sd, "send()", l_rc, errno);
		}


	a_session->datalen += l_rc;							/* Adjust data to be send at next iteration ? */
	a_session->ntx += (uint64_t) l_rc;						/* SHOW CONNECTIONS */

	return	STS$K_SUCCESS;
}






/*
 *   DESCRIPTION: Receive the next portion of an MBAP ADU into the session buffer. Once the 7-octet
 *	MBAP header is complete, validate the protocol identifier (0) and the length field
 *	(2..MODBUS$SZ_PAYLOAD + 1: unit + function code + 252 octets of data at most) and set the number of octets which are still to be read.
 *
 *   INPUTS:
 *	a_session:	A session context: .sd, .datalen, .netbuf_dsc
 *
 *   OUTPUTS:
 *	a_session:	.netbuf_dsc->len and .datalen are updated
 *
 *   RETURNS:
 *	T2R$__FULLMBAP	- a whole ADU is in the buffer
 *	STS$K_SUCCESS	- more data is expected
 *	STS$K_WARN	- the peer has closed the connection
 *	T2R$__BADPROTO, T2R$__PDUSHORT, T2R$__PDULONG, T2R$__NETSYSERR - an error
 */
static int	s_net_mbap_rx (
		T2R$_SESSION	*a_session
		)
{
int	l_rc, l_len;
MODBUS_ADU_T	*l_mbaph;
T2R$_DESC	*l_netbuf_dsc = a_session->netbuf_dsc;

	a_session->datalen = l_netbuf_dsc->len ? a_session->datalen : MODBUS$SZ_MINMBAP;

	if ( !(1 & (l_rc = s_net_recvn(a_session))) )
		return	l_rc;

	/*
	 * A peer is free to deliver the header by pieces, so we do not touch any field of the MBAP
	 * until a whole header is in the buffer - otherwise we would parse an uninitialized memory.
	 */
	if ( l_netbuf_dsc->len < MODBUS$SZ_MINMBAP )
		return	STS$K_SUCCESS;							/* Keep reading the rest of the header */

	l_mbaph = (MODBUS_ADU_T *) l_netbuf_dsc->data;

	if ( ntohs(l_mbaph->proto) )							/* 0 - is the MODBUS protocol identifier */
		return	$PUTMSG_FAO(T2R$__BADPROTO, a_session->sd, ntohs(l_mbaph->proto));

	l_len = ntohs(l_mbaph->len);							/* Get length of the MBAP data part */

	if ( 2 > l_len )								/* Unit + at least a function code */
		return	$PUTMSG_FAO(T2R$__PDUSHORT, a_session->sd, l_len);

	l_len -= 1;									/* Unit field is already there */

	/*
	 * MODBUS: a PDU is 253 octets at most - the RTU frame (unit + PDU + CRC16) must fit into 256 octets.
	 */
	if ( l_len > MODBUS$SZ_PAYLOAD )
		return	$PUTMSG_FAO(T2R$__PDULONG, a_session->sd, l_len, MODBUS$SZ_PAYLOAD);

	if ( l_netbuf_dsc->len == (l_len + MODBUS$SZ_MINMBAP) )			     	/* Is the whole MODBAS PDU in the buffer already ? */
		return	T2R$__FULLMBAP;

	if ( l_netbuf_dsc->len ==  MODBUS$SZ_MINMBAP )					/* Did we get whole MBAP Header ? */
		a_session->datalen = l_len;

	return	STS$K_SUCCESS;
}





/*
 *   DESCRIPTION: Send the next portion of the MBAP answer from the session buffer to the TCP
 *	client (see s_net_sendn()).
 *
 *   INPUTS:
 *	a_session:	A session context: .sd, .datalen - octets already sent, .netbuf_dsc
 *
 *   OUTPUTS:
 *	a_session:	.datalen is advanced
 *
 *   RETURNS:
 *	STS$K_SUCCESS, or the failure status of s_net_sendn() (STS$K_WARN, T2R$__NETSYSERR)
 */
static inline int	s_net_mbap_tx (
		T2R$_SESSION	*a_session
		)
{
	return	s_net_sendn(a_session);
}



/*
 *   DESCRIPTION: Serve a session of a RAW or TELNET listener: relay the octets between the client and the
 *	serial line (t2r$tty_raw_relay(), with the Telnet framing for TELNET) and report the counters. At the end the session drops
 *	itself as the current one of the listener - under .rawlock and BEFORE the caller closes the
 *	socket: the dispatcher does shutdown() of the current session's socket on a takeover, so it
 *	must never see a closed (and maybe already reused) descriptor number.
 *
 *   INPUTS:
 *	a_session:	A session context: .sd, .sk, .target, .listener
 *
 *   IMPLICIT OUTPUTS:
 *	a_session->listener->rawsess
 *
 *   RETURNS:
 *	the status of t2r$tty_raw_relay()
 */
static int	s_net_raw_session (
		T2R$_SESSION	*a_session
		)
{
int	l_rc;
T2R$_LISTENER	*l_listener = a_session->listener;

	$PUTMSG_FAO(T2R$__RAWSTART, a_session->sd, &a_session->sk.sin_addr, ntohs(a_session->sk.sin_port), &a_session->target->devname);

	/* The relay updates the counters as it goes: SHOW CONNECTIONS sees them live */
	l_rc = t2r$tty_raw_relay (a_session->target, a_session->sd, l_listener->idletmo, (l_listener->mode == T2R$K_MODE_TELNET),
		&a_session->nrx, &a_session->ntx);

	$PUTMSG_FAO(T2R$__RAWSTOP, a_session->sd, &a_session->target->devname, a_session->nrx, a_session->ntx);

	pthread_mutex_lock(&l_listener->rawlock);

	if ( l_listener->rawsess == a_session )						/* Not taken over by a newer one */
		l_listener->rawsess = NULL;

	pthread_mutex_unlock(&l_listener->rawlock);

	return	l_rc;
}





/*
 * The request pool (V.01-06). A MODBUS session has no thread of its own: the dispatcher (s_net_listener())
 * polls the sockets of the idle sessions, a session with an event goes to the work queue, one of <g_workers>
 * worker threads (s_net_worker()) takes it and does the network part without waiting - reads what has come,
 * sends the rest of an answer. A whole request goes to the queue of its line: the thread of the line (s_net_line())
 * runs it on the line and sends the answer. Then the session goes back to the dispatcher (the return queue + a
 * write to the eventfd s_evfd, which the dispatcher polls too). A session is owned by one of them at a time: its
 * MODBUS state and buffer need no lock. A RAW/TELNET session keeps a thread of its own
 * (s_net_relay()): its relay waits for the line and the client at once.
 */
typedef struct	t2r_workbuf_t {						/* A line thread's RTU request and answer: the heap,	*/
	struct { int sz, len; char data [2 * MODBUS$SZ_MAXPDU]; } req, resp;	/* not its stack (ESP32: small stacks)	*/
} T2R$_WORKBUF;

typedef struct	t2r_linearg_t {						/* The argument of the thread of a line	*/
	T2R$_SERIAL	*serial;
	T2R$_WORKBUF	wb;
} T2R$_LINEARG;

static pthread_mutex_t	s_pool_lock = PTHREAD_MUTEX_INITIALIZER;		/* The work, line and return queues	*/
static pthread_cond_t	s_pool_cond = PTHREAD_COND_INITIALIZER;			/* A job is in the work queue		*/
static T2R$_SESSION	*s_jobq_head, *s_jobq_tail;				/* Dispatcher -> workers, FIFO		*/
static T2R$_SESSION	*s_retq_head;						/* Workers -> dispatcher		*/
static int		s_evfd = -1, s_evwr = -1;				/* The dispatcher's wake-up: a session is back (T2R-HOST: an eventfd, macOS a pipe) */
static int		s_pool_closed;						/* The dispatcher has gone: a session is ended,	*/
										/* not given back (under s_pool_lock)	*/

static T2R$_SESSION	**s_polled;						/* The sessions of the dispatcher, ...	*/
static int		s_polled_nr, s_polled_max;				/* ... their number, the room (sum of <connlm>)	*/
static struct pollfd	*s_pfd_all;						/* The eventfd, the listeners, the sessions	*/



/*
 *   DESCRIPTION: The end of a session: NETDISCN, out of the registry (BEFORE close(), see t2r$net_sess_walk()),
 *	close() of the socket, the <connlm> slot of the listener is free, the context is freed. Is called by the
 *	owner of the session: the dispatcher, a worker, a line thread, or the relay thread.
 *
 *   INPUTS:
 *	a_session:	A session context
 *
 *   RETURNS:
 *	NONE
 */
static void	s_net_sess_end (
		T2R$_SESSION	*a_session
		)
{
	$PUTMSG_FAO(T2R$__NETDISCN, a_session->sd, &a_session->sk.sin_addr, ntohs(a_session->sk.sin_port));

	s_net_sess_del (a_session);

	close(a_session->sd);
	__atomic_sub_fetch(&a_session->listener->sessions, 1, __ATOMIC_RELEASE);	/* Free a slot of <connlm> */
	free(a_session);
}



/*
 *   DESCRIPTION: A detached thread of a RAW or TELNET session: the relay between the client and the line
 *	(s_net_raw_session()), then the end of the session.
 *
 *   INPUTS:
 *	a_arg:		T2R$_SESSION * - the session context (allocated by s_net_listener(), freed here)
 *
 *   RETURNS:
 *	NULL - is required by the pthread API only
 */
static void *	s_net_relay (
		void	*a_arg
		)
{
	pthread_detach(pthread_self());						/* Nobody joins us: release the TCB at exit */

	s_net_raw_session ((T2R$_SESSION *) a_arg);
	s_net_sess_end ((T2R$_SESSION *) a_arg);

	return	NULL;
}



/*
 *   DESCRIPTION: Give a session back to the dispatcher: the return queue, then a write to the eventfd - the
 *	dispatcher's poll() wakes up at once.
 *
 *   INPUTS:
 *	a_session:	A session context
 *
 *   IMPLICIT OUTPUTS:
 *	s_retq_head
 *
 *   RETURNS:
 *	NONE
 */
static void	s_net_give_back (
		T2R$_SESSION	*a_session
		)
{
int	l_rc;

	pthread_mutex_lock(&s_pool_lock);

	if ( s_pool_closed )							/* The exit: nobody polls it any more	*/
		{
		pthread_mutex_unlock(&s_pool_lock);
		s_net_sess_end (a_session);

		return;
		}

	a_session->q_next = s_retq_head;
	s_retq_head = a_session;

	pthread_mutex_unlock(&s_pool_lock);

	if ( 0 > (l_rc = t2r$wake_post(s_evwr)) && (errno != EAGAIN) )		/* EAGAIN: the counter is full, */
		$PUTMSG_FAO(T2R$__SYSERR, "write(eventfd)", l_rc, errno);	/* it is readable anyway		*/
}



/*
 *   DESCRIPTION: Send (the rest of) the answer of a session without blocking; a whole answer ends the exchange:
 *	READY, <idletmo> from now.
 *
 *   INPUTS:
 *	a_session:	A session in PDU_XMIT: .netbuf - the MBAP answer, .datalen - octets already sent
 *
 *   OUTPUTS:
 *	a_session:	.datalen, .state, .lastio_ts, .nans
 *
 *   RETURNS:
 *	STS$K_SUCCESS	- sent, or a part is left (EAGAIN: the rest on POLLOUT, by the dispatcher)
 *	other		- the session is to be ended (s_net_mbap_tx())
 */
static int	s_net_xmit (
		T2R$_SESSION	*a_session
		)
{
int	l_rc;
T2R$_DESC *l_netbuf_dsc = (T2R$_DESC *) &a_session->netbuf;

	if ( (a_session->datalen != l_netbuf_dsc->len) && !(1 & (l_rc = s_net_mbap_tx (a_session))) )
		return	l_rc;

	if ( a_session->datalen != l_netbuf_dsc->len )				/* EAGAIN: the rest on POLLOUT	*/
		return	STS$K_SUCCESS;

	$MBAP_PRINT("Sent", l_netbuf_dsc->data, l_netbuf_dsc->len);

	a_session->nans++;
	a_session->state = T2R$K_STATE_READY;
	a_session->datalen = l_netbuf_dsc->len = 0;
	clock_gettime(CLOCK_MONOTONIC_COARSE, &a_session->lastio_ts);		/* <idletmo> from the answer	*/

	return	STS$K_SUCCESS;
}



/*
 *   DESCRIPTION: Serve one network event of a MODBUS session, for a worker of the pool: never a wait. In READY or
 *	PDU_RECV - one recv() of what has come; a whole MBAP request is for the queue of the line (PDU_ENQD). In PDU_XMIT
 *	(POLLOUT) - the rest of the answer. A part of a request or of an answer goes back to the dispatcher with its
 *	state. The line is never waited for here: a slow line holds only its own queue (s_net_line()).
 *
 *   INPUTS:
 *	a_session:	A session context with an event: POLLIN (READY, PDU_RECV) or POLLOUT (PDU_XMIT)
 *
 *   OUTPUTS:
 *	a_session:	.state, .netbuf, .datalen, .lastio_ts, the counters
 *
 *   RETURNS:
 *	T2R$__FULLMBAP	- a whole request: to the queue of the line
 *	STS$K_SUCCESS	- the session goes on: give it back to the dispatcher
 *	other		- the session is to be ended (a peer close, an error; signalled)
 */
static int	s_net_netio (
		T2R$_SESSION	*a_session
		)
{
int	l_rc;

	switch ( a_session->state )
		{
		case	T2R$K_STATE_READY:
			a_session->state = T2R$K_STATE_PDU_RECV;

			/* FALLTHRU */
		case	T2R$K_STATE_PDU_RECV:
			if ( T2R$__FULLMBAP != (l_rc = s_net_mbap_rx(a_session)) )
				{
				if ( (1 & l_rc) && !a_session->netbuf.len )		/* Nothing has come: idle again,	*/
					a_session->state = T2R$K_STATE_READY;	/* <idletmo>, not T2R$K_NET_TMO_SEC	*/

				return	l_rc;					/* A part has come, or an error	*/
				}

			$MBAP_PRINT("Rcvd", a_session->netbuf.data, a_session->netbuf.len);

			a_session->nreq++;
			a_session->state = T2R$K_STATE_PDU_ENQD;

			return	T2R$__FULLMBAP;

		case	T2R$K_STATE_PDU_XMIT:
			return	s_net_xmit (a_session);

		default:
			return	$PUTMSG_FAO(T2R$__SYSERR, "s_net_netio(state)", a_session->state, 0);
		}
}



/*
 *   DESCRIPTION: Has the client of a session in a line queue gone? The rule of the wait for the line lock (s_tty_peer_gone()
 *	of T2R-TTY, V.01-01ECO01): an RST, a hangup or an error of the socket always; a FIN only after T2R$K_LOCK_SLICE_MSEC
 *	of the wait (a half-closed client which waits for its answer on a quick line gets it). Data in the socket (a request
 *	sent ahead) is not a verdict. Nothing is read: a peek.
 *
 *   INPUTS:
 *	a_session:	A session in PDU_ENQD: .sd, .lq_ts - since when it waits
 *
 *   RETURNS:
 *	1 - gone, 0 - not (yet)
 */
static int	s_net_client_gone (
		T2R$_SESSION	*a_session
		)
{
struct pollfd	l_pfd = {.fd = a_session->sd, .events = POLLIN};
struct timespec	l_now;
int64_t	l_waited;
int	l_rc;
uint8_t	l_octet;

	if ( 0 >= poll(&l_pfd, 1, 0) )
		return	0;							/* Nothing has come (an error of poll() - not a verdict) */

	if ( $T2R_SOCK_DEAD(l_pfd.revents) )
		return	1;

	if ( !(l_rc = (int) recv(a_session->sd, &l_octet, sizeof(l_octet), MSG_PEEK | MSG_DONTWAIT)) )
		{
		clock_gettime(CLOCK_MONOTONIC, &l_now);
		l_waited = ((int64_t) l_now.tv_sec - a_session->lq_ts.tv_sec) * 1000LL + (l_now.tv_nsec - a_session->lq_ts.tv_nsec) / 1000000L;

		return	l_waited >= T2R$K_LOCK_SLICE_MSEC;			/* A FIN: gone or half-closed	*/
		}

	return	(0 > l_rc) && (errno != EAGAIN) && (errno != EWOULDBLOCK) && (errno != EINTR);
}



/*
 *   DESCRIPTION: For the dispatcher, every T2R$K_LOCK_SLICE_MSEC: the sessions of the line queues whose clients have gone
 *	(s_net_client_gone()) leave their queues and end - their <connlm> slots are free at once, not when their turn comes
 *	(as a waiter of the line lock of V.01-05 noticed it within a slice). The sessions end after s_pool_lock is released.
 *
 *   IMPLICIT INPUTS/OUTPUTS:
 *	g_serials[].lq_head, .lq_tail
 *
 *   RETURNS:
 *	NONE
 */
static void	s_net_line_sweep (void)
{
T2R$_SESSION *l_gone = NULL, *l_prev, *l_s, *l_next;

	pthread_mutex_lock(&s_pool_lock);

	for (int i = 0; i < g_serials_nr; i++)
		{
		for (l_prev = NULL, l_s = g_serials[i].lq_head; l_s; l_s = l_next)
			{
			l_next = l_s->q_next;

			if ( !s_net_client_gone(l_s) )
				{
				l_prev = l_s;
				continue;
				}

			if ( l_prev )						/* Out of the queue ...		*/
				l_prev->q_next = l_next;
			else	g_serials[i].lq_head = l_next;

			if ( g_serials[i].lq_tail == l_s )
				g_serials[i].lq_tail = l_prev;

			l_s->q_next = l_gone;					/* ... into the list to end	*/
			l_gone = l_s;
			}
		}

	pthread_mutex_unlock(&s_pool_lock);

	for ( ; l_gone; l_gone = l_next)
		{
		l_next = l_gone->q_next;
		$PUTMSG_FAO(T2R$__PEERCLOSE, l_gone->sd);
		s_net_sess_end (l_gone);
		}
}



/*
 *   DESCRIPTION: Run the request of a session on its line, for the thread of the line: MBAP -> RTU, t2r$tty_exec_req()
 *	(the wait for the line and its answer), RTU -> MBAP, then the answer is sent without blocking (the rest, if any,
 *	on POLLOUT by the dispatcher and a worker). The MODBUS logic of an exchange is that of V.01-05.
 *
 *   INPUTS:
 *	a_session:	A session in PDU_ENQD: .netbuf - a whole MBAP request
 *	a_wb:		The buffers of the line thread for the RTU request and answer
 *
 *   OUTPUTS:
 *	a_session:	.state, .netbuf, .datalen, .lastio_ts, the counters
 *
 *   RETURNS:
 *	STS$K_SUCCESS	- the session goes on: give it back to the dispatcher
 *	other		- the session is to be ended (the client has gone, an error; signalled)
 */
static int	s_net_exec (
		T2R$_SESSION	*a_session,
		T2R$_WORKBUF	*a_wb
		)
{
int	l_rc;
T2R$_DESC *l_netbuf_dsc = (T2R$_DESC *) &a_session->netbuf;
uint8_t	l_excode;

	/*
	 * A client which has gone while its request was in the queue is not served - the line is not used for an answer
	 * nobody will read, the session ends (s_net_client_gone(): the rule of the wait for the line lock)
	 */
	if ( s_net_client_gone(a_session) )
		return	$PUTMSG_FAO(T2R$__PEERCLOSE, a_session->sd), STS$K_WARN;

	a_wb->req.sz = a_wb->resp.sz = sizeof(a_wb->req.data);
	a_wb->req.len = a_wb->resp.len = 0;

	if ( !(1 & (l_rc = t2r$mbap_2_rtu_pdu ((void *) l_netbuf_dsc, (void *) &a_wb->req)) ) )
		return	a_session->nerr++, l_rc;

	if ( !(1 & (l_rc = t2r$tty_exec_req (a_session->target, a_session->sd, (void *) &a_wb->req, (void *) &a_wb->resp, &l_excode))) )
		{
		if ( l_rc != STS$K_WARN )						/* WARN: the client has gone, nothing to count */
			a_session->nerr++;

		return	l_rc;
		}

	if ( l_excode )
		a_session->nerr++;							/* An exception answer is an error too */

	if ( l_excode && (l_excode != MODBUS$K_EXCEPTION_GW_NO_PATH) )
		$PUTMSG_FAO(T2R$__REQFAIL, a_session->sd, l_excode, l_excode);

	if ( !(1 & (l_rc = t2r$rtu_pdu_2_mbap ((void *) &a_wb->resp, (void *) l_netbuf_dsc)) ) )
		return	l_rc;

	a_session->datalen = 0;							/* Set "sent octets" to zero */
	a_session->state = T2R$K_STATE_PDU_XMIT;
	clock_gettime(CLOCK_MONOTONIC_COARSE, &a_session->lastio_ts);		/* T2R$K_NET_TMO_SEC for the rest from now */
	$MBAP_PRINT("Sending", l_netbuf_dsc->data, l_netbuf_dsc->len);

	return	s_net_xmit (a_session);						/* Try to send the answer at once */
}



/*
 *   DESCRIPTION: Put a session with a whole request into the queue of its line and wake the thread of the line.
 *
 *   INPUTS:
 *	a_session:	A session in PDU_ENQD, owned by the caller
 *
 *   IMPLICIT OUTPUTS:
 *	a_session->target->lq_head, .lq_tail
 *
 *   RETURNS:
 *	NONE
 */
static void	s_net_line_enqueue (
		T2R$_SESSION	*a_session
		)
{
T2R$_SERIAL *l_serial = a_session->target;

	a_session->q_next = NULL;

	pthread_mutex_lock(&s_pool_lock);

	if ( s_pool_closed )							/* The exit: nobody serves it any more	*/
		{
		pthread_mutex_unlock(&s_pool_lock);
		s_net_sess_end (a_session);

		return;
		}

	clock_gettime(CLOCK_MONOTONIC, &a_session->lq_ts);			/* The wait for the line from now	*/

	if ( l_serial->lq_tail )
		l_serial->lq_tail->q_next = a_session;
	else	l_serial->lq_head = a_session;

	l_serial->lq_tail = a_session;

	pthread_cond_signal(&l_serial->lq_cond);
	pthread_mutex_unlock(&s_pool_lock);
}



/*
 *   DESCRIPTION: The thread of a serial line: takes the sessions of its queue one by one (FIFO: the clients of the
 *	line take turns), runs their requests on the line (s_net_exec()), gives them back to the dispatcher or ends
 *	them. The loop ends on <g_exit_flag> (checked every T2R$K_CHECK_MSEC while the queue is empty).
 *
 *   INPUTS:
 *	a_arg:		T2R$_LINEARG * - the line and its RTU buffers (allocated by t2r$net_start_listeners(), freed here)
 *
 *   RETURNS:
 *	NULL - is required by the pthread API only
 */
static void *	s_net_line (
		void	*a_arg
		)
{
T2R$_LINEARG *l_la = a_arg;
T2R$_SERIAL *l_serial = l_la->serial;
T2R$_SESSION *l_session;
struct timespec	l_now_ts, l_end_ts;
const struct timespec l_tmo_ts = {.tv_sec = T2R$K_CHECK_MSEC / 1000, .tv_nsec = (T2R$K_CHECK_MSEC % 1000) * 1000000L};
int	l_rc;

	pthread_detach(pthread_self());

	while ( !g_exit_flag )
		{
		pthread_mutex_lock(&s_pool_lock);

		if ( !l_serial->lq_head )
			{
			clock_gettime(CLOCK_REALTIME, &l_now_ts);			/* The condition runs by CLOCK_REALTIME */
			__util$add_time (&l_now_ts, &l_tmo_ts, &l_end_ts);
			pthread_cond_timedwait(&l_serial->lq_cond, &s_pool_lock, &l_end_ts);
			}

		if ( (l_session = l_serial->lq_head) )
			{
			if ( !(l_serial->lq_head = l_session->q_next) )
				l_serial->lq_tail = NULL;
			}

		pthread_mutex_unlock(&s_pool_lock);

		if ( !l_session )
			continue;

		if ( 1 & (l_rc = s_net_exec(l_session, &l_la->wb)) )
			s_net_give_back (l_session);
		else	{
			$IFTRACE(g_trace, "[#%d] state: %d,  condition code: %#x", l_session->sd, l_session->state, l_rc);
			s_net_sess_end (l_session);
			}
		}

	free(l_la);

	return	NULL;
}



/*
 *   DESCRIPTION: A worker of the request pool: takes a session from the work queue, serves its network event
 *	(s_net_netio()): a whole request goes to the queue of its line, else the session goes back to the
 *	dispatcher - or ends. The loop ends on <g_exit_flag> (checked
 *	every T2R$K_CHECK_MSEC while the queue is empty).
 *
 *   INPUTS:
 *	a_arg:		Unused
 *
 *   IMPLICIT INPUTS:
 *	s_jobq_head, g_exit_flag
 *
 *   RETURNS:
 *	NULL - is required by the pthread API only
 */
static void *	s_net_worker (
		void	*a_arg
		)
{
T2R$_SESSION *l_session;
struct timespec	l_now_ts, l_end_ts;
const struct timespec l_tmo_ts = {.tv_sec = T2R$K_CHECK_MSEC / 1000, .tv_nsec = (T2R$K_CHECK_MSEC % 1000) * 1000000L};
int	l_rc;

	pthread_detach(pthread_self());

	while ( !g_exit_flag )
		{
		pthread_mutex_lock(&s_pool_lock);

		if ( !s_jobq_head )
			{
			clock_gettime(CLOCK_REALTIME, &l_now_ts);			/* The condition runs by CLOCK_REALTIME */
			__util$add_time (&l_now_ts, &l_tmo_ts, &l_end_ts);
			pthread_cond_timedwait(&s_pool_cond, &s_pool_lock, &l_end_ts);
			}

		if ( (l_session = s_jobq_head) )
			{
			if ( !(s_jobq_head = l_session->q_next) )
				s_jobq_tail = NULL;
			}

		pthread_mutex_unlock(&s_pool_lock);

		if ( !l_session )
			continue;

		if ( T2R$__FULLMBAP == (l_rc = s_net_netio(l_session)) )
			s_net_line_enqueue (l_session);				/* A whole request: to its line	*/
		else if ( 1 & l_rc )
			s_net_give_back (l_session);
		else	{
			$IFTRACE(g_trace, "[#%d] state: %d,  condition code: %#x", l_session->sd, l_session->state, l_rc);
			s_net_sess_end (l_session);
			}
		}

	return	NULL;
}



/*
 *   DESCRIPTION: Put a session with an event into the work queue and wake one worker.
 *
 *   INPUTS:
 *	a_session:	A session context, taken off the dispatcher's table
 *
 *   IMPLICIT OUTPUTS:
 *	s_jobq_head, s_jobq_tail
 *
 *   RETURNS:
 *	NONE
 */
static void	s_net_enqueue (
		T2R$_SESSION	*a_session
		)
{
	a_session->q_next = NULL;

	pthread_mutex_lock(&s_pool_lock);

	if ( s_jobq_tail )
		s_jobq_tail->q_next = a_session;
	else	s_jobq_head = a_session;

	s_jobq_tail = a_session;

	pthread_cond_signal(&s_pool_cond);
	pthread_mutex_unlock(&s_pool_lock);
}



/*
 *   DESCRIPTION: The dispatcher's part of a session poll: the timeouts (the idle <idletmo> of the listener in
 *	READY, T2R$K_NET_TMO_SEC for a part of a request or an answer), a hangup or an error of the socket (the end of
 *	the session), an event - to the work queue.
 *
 *   INPUTS:
 *	a_session:	A session of the dispatcher's table
 *	a_revents:	Its .revents of the last poll(), 0 - none (a timeout of poll())
 *	a_now:		CLOCK_MONOTONIC_COARSE
 *
 *   RETURNS:
 *	STS$K_SUCCESS	- the session stays in the table
 *	STS$K_WARN	- it has gone to the work queue
 *	STS$K_ERROR	- it has ended
 */
static int	s_net_check (
		T2R$_SESSION		*a_session,
		short			a_revents,
	const	struct timespec		*a_now
		)
{
	if ( $T2R_SOCK_DEAD(a_revents) )					/* T2R-HOST: macOS's FIN is a POLLHUP too */
		{
		if ( !a_session->reset )						/* T2R-CTL has told CTLRESET already */
			$PUTMSG_FAO(T2R$__NETPOLLEV, a_session->sd, 1, a_revents, 0);

		return	s_net_sess_end (a_session), STS$K_ERROR;
		}

	if ( a_revents & (POLLIN | POLLOUT) )
		{
		clock_gettime(CLOCK_MONOTONIC_COARSE, &a_session->lastio_ts);
		s_net_enqueue (a_session);

		return	STS$K_WARN;
		}

	if ( a_session->state == T2R$K_STATE_READY )
		{
		if ( (a_session->lastio_ts.tv_sec + a_session->listener->idletmo) >= a_now->tv_sec )
			return	STS$K_SUCCESS;

		$PUTMSG_FAO(T2R$__IDLETMO, a_session->sd, a_session->listener->idletmo);
		}
	else	{
		if ( (a_session->lastio_ts.tv_sec + T2R$K_NET_TMO_SEC) >= a_now->tv_sec )
			return	STS$K_SUCCESS;

		if ( a_session->state == T2R$K_STATE_PDU_XMIT )
			$PUTMSG_FAO(T2R$__NETWRTMO, a_session->sd, a_session->netbuf.len - a_session->datalen, T2R$K_NET_TMO_SEC);
		else	$PUTMSG_FAO(T2R$__NETRDTMO, a_session->sd, a_session->datalen, T2R$K_NET_TMO_SEC);
		}

	return	s_net_sess_end (a_session), STS$K_ERROR;
}



/*
 *   DESCRIPTION: Admit a new client of a RAW listener: one session at a time. If there is a current
 *	session, it is either shut down (shutdown(SHUT_RDWR) wakes its relay, it releases the line
 *	and exits by itself; the new session waits for the line in t2r$tty_raw_relay()) - when
 *	<takeover> is on, or the new client is rejected (RAWBUSY). An admitted session becomes the
 *	current one and its socket gets the TCP keepalive: a client which has gone without a FIN (a
 *	crash, a reverted VM, a cut cable) is detected in ~T2R$K_RAW_KAIDLE + KAINTVL * KACNT seconds.
 *
 *   INPUTS:
 *	a_listener:	The RAW listener
 *	a_session:	The new session: .sd, .sk
 *
 *   IMPLICIT OUTPUTS:
 *	a_listener->rawsess
 *
 *   RETURNS:
 *	STS$K_SUCCESS	- admitted, the caller starts the session thread
 *	T2R$__RAWBUSY	- rejected, the caller closes the socket
 */
static int	s_net_raw_admit (
		T2R$_LISTENER	*a_listener,
		T2R$_SESSION	*a_session
		)
{
int	l_rc;
static const int	l_kaidle = T2R$K_RAW_KAIDLE, l_kaintvl = T2R$K_RAW_KAINTVL, l_kacnt = T2R$K_RAW_KACNT;

	pthread_mutex_lock(&a_listener->rawlock);

	if ( a_listener->rawsess )
		{
		if ( !a_listener->takeover )
			{
			pthread_mutex_unlock(&a_listener->rawlock);

			return	$PUTMSG_FAO(T2R$__RAWBUSY, a_session->sd, &a_session->sk.sin_addr, ntohs(a_session->sk.sin_port));
			}

		/* The old session clears .rawsess under the lock before close(): its .sd is still its own */
		$PUTMSG_FAO(T2R$__RAWKICK, a_listener->rawsess->sd, &a_session->sk.sin_addr, ntohs(a_session->sk.sin_port), a_session->sd);

		if ( (l_rc = shutdown(a_listener->rawsess->sd, SHUT_RDWR)) )
			$PUTMSG_FAO(T2R$__NETSYSWRN, a_listener->rawsess->sd, "shutdown()", l_rc, errno);
		}

	a_listener->rawsess = a_session;

	pthread_mutex_unlock(&a_listener->rawlock);

	if ( (l_rc = setsockopt(a_session->sd, SOL_SOCKET, SO_KEEPALIVE, &s_one, sizeof(s_one)))
		|| (l_rc = setsockopt(a_session->sd, IPPROTO_TCP, TCP_KEEPIDLE, &l_kaidle, sizeof(l_kaidle)))
		|| (l_rc = setsockopt(a_session->sd, IPPROTO_TCP, TCP_KEEPINTVL, &l_kaintvl, sizeof(l_kaintvl)))
		|| (l_rc = setsockopt(a_session->sd, IPPROTO_TCP, TCP_KEEPCNT, &l_kacnt, sizeof(l_kacnt))) )
		$PUTMSG_FAO(T2R$__NETSYSWRN, a_session->sd, "setsockopt(keepalive)", l_rc, errno);

	return	STS$K_SUCCESS;
}





/*
 *   DESCRIPTION: A thread routine of the dispatcher. One poll() waits for: the eventfd (a worker has given a
 *	session back), the listening sockets (a new client) and the sockets of the MODBUS sessions it holds (a
 *	request, the room for the rest of an answer). A session with an event goes to the work queue
 *	(s_net_check()); the returned ones come back to the table. A new client of a MODBUS listener beyond its
 *	<connlm> (active sessions) is rejected at once (CONNLIMIT), else it is put into the table; a client of a
 *	RAW/TELNET listener gets a thread of its own (s_net_relay()). The serial lines are checked every
 *	T2R$K_CHECK_MSEC (t2r$tty_check()). The loop is terminated by <g_exit_flag> or by a persistent poll() error.
 *
 *   INPUTS:
 *	a_arg:		Unused, is required by the pthread API only
 *
 *   IMPLICITE INPUTS:
 *	s_pfd_lsnr, s_evfd, s_retq_head, g_listeners, g_listeners_nr, g_exit_flag
 *
 *   IMPLICITE OUTPUTS:
 *	s_polled, s_polled_nr, g_listeners[].sessions
 *
 *   RETURNS:
 *	NULL - is required by the pthread API only
 */
static void *	s_net_listener( void *a_arg)
{
int	l_rc, l_sd, l_nfds, l_keep;
struct sockaddr_in	l_sk = {0};
socklen_t l_slen;
T2R$_SESSION	*l_session, *l_back;
pthread_t	l_tid;
struct timespec	l_now_ts, l_check_ts = {0}, l_sweep_ts = {0};
int64_t	l_tmo;
const struct timespec l_period_ts = {.tv_sec = T2R$K_CHECK_MSEC / 1000, .tv_nsec = (T2R$K_CHECK_MSEC % 1000) * 1000000L},
	l_slice_ts = {.tv_sec = T2R$K_LOCK_SLICE_MSEC / 1000, .tv_nsec = (T2R$K_LOCK_SLICE_MSEC % 1000) * 1000000L};

	while ( !g_exit_flag )
		{
		/*
		 * The sessions the workers have given back: into the table again
		 */
		pthread_mutex_lock(&s_pool_lock);
		l_back = s_retq_head;
		s_retq_head = NULL;
		pthread_mutex_unlock(&s_pool_lock);

		for ( ; l_back; l_back = l_session)
			{
			l_session = l_back->q_next;
			s_polled[s_polled_nr++] = l_back;				/* Room: sum of <connlm>, see start */
			}

		/*
		 * The poll() table: [0] - the eventfd, [1 .. g_listeners_nr] - the listeners, then the sessions
		 */
		s_pfd_all[0].fd = s_evfd;
		s_pfd_all[0].events = POLLIN;

		for (int i = 0; i < g_listeners_nr; i++)
			s_pfd_all[1 + i] = s_pfd_lsnr[i];

		l_nfds = 1 + g_listeners_nr;

		for (int i = 0; i < s_polled_nr; i++, l_nfds++)
			{
			s_pfd_all[l_nfds].fd = s_polled[i]->sd;
			s_pfd_all[l_nfds].events = (s_polled[i]->state == T2R$K_STATE_PDU_XMIT) ? POLLOUT : POLLIN;
			s_pfd_all[l_nfds].revents = 0;
			}

		/*
		 * Up to the next sweep of the line queues, at most a slice: an event just before it does not put it off
		 */
		clock_gettime(CLOCK_MONOTONIC, &l_now_ts);
		l_tmo = ((int64_t) l_sweep_ts.tv_sec - l_now_ts.tv_sec) * 1000LL + (l_sweep_ts.tv_nsec - l_now_ts.tv_nsec) / 1000000L;
		l_tmo = (l_tmo < 0) ? 0 : (l_tmo > T2R$K_LOCK_SLICE_MSEC) ? T2R$K_LOCK_SLICE_MSEC : l_tmo;

		if ( 0 > (l_rc = poll(s_pfd_all, l_nfds, (int) l_tmo)) )
			{
			if ( errno == EINTR )
				continue;

			$PUTMSG_FAO(T2R$__SYSERR, "poll(dispatcher)", l_rc, errno);
			break;								/* A persistent error would give a busy loop */
			}

		if ( l_rc && (s_pfd_all[0].revents & POLLIN) && (0 > t2r$wake_drain(s_evfd)) && (errno != EAGAIN) )
			$PUTMSG_FAO(T2R$__SYSERR, "read(eventfd)", -1, errno);

		clock_gettime(CLOCK_MONOTONIC, &l_now_ts);

		if ( 0 <= __util$cmp_time (&l_now_ts, &l_sweep_ts) )		/* The gone clients of the line queues	*/
			{
			__util$add_time (&l_now_ts, &l_slice_ts, &l_sweep_ts);
			s_net_line_sweep ();
			}

		/*
		 * The serial lines: a hangup of an idle one (an USB adapter has gone), the reopen of an
		 * absent one - see t2r$tty_check().
		 */
		if ( 0 <= __util$cmp_time (&l_now_ts, &l_check_ts) )
			{
			__util$add_time (&l_now_ts, &l_period_ts, &l_check_ts);

			for (int i = 0; i < g_serials_nr; i++ )
				t2r$tty_check (&g_serials[i]);
			}

		/*
		 * The sessions of the table: an event - to a worker, a timeout or a hangup - the end; the table is
		 * packed as it goes (.revents of a timeout of poll() are 0 - only the timeouts are checked)
		 */
		clock_gettime(CLOCK_MONOTONIC_COARSE, &l_now_ts);

		l_keep = 0;

		for (int i = 0; i < s_polled_nr; i++)
			{
			if ( 1 & s_net_check (s_polled[i], l_rc ? s_pfd_all[1 + g_listeners_nr + i].revents : 0, &l_now_ts) )
				s_polled[l_keep++] = s_polled[i];
			}

		s_polled_nr = l_keep;

		if ( !l_rc )
			continue;							/* Timeout - .revents are not updated */


		/*
		 * Run over all listeners and check for POLLIN (TCP-connection request)
		 */
		for (int i = 0; i < g_listeners_nr; i++ )
			{
			if ( !(s_pfd_all[1 + i].revents & POLLIN) )			/* Is there any connection request ? */
				continue;

			l_slen = sizeof(l_sk);						/* accept() updates it - reset before every call */

			if ( 0 > (l_sd = accept(s_pfd_lsnr[i].fd, (struct sockaddr *) &l_sk, &l_slen)) )
				{
				$PUTMSG_FAO(T2R$__NETSYSERR, s_pfd_lsnr[i].fd, "accept()", l_sd, errno);
				continue;
				}

			$PUTMSG_FAO(T2R$__NETCONN, l_sd, &l_sk.sin_addr, ntohs(l_sk.sin_port), s_pfd_lsnr[i].fd);

			if ( 0 > t2r$sock_nbio(l_sd) )					/* T2R-HOST, macOS: MSG_DONTWAIT alone may wait */
				$PUTMSG_FAO(T2R$__NETSYSWRN, l_sd, "fcntl(O_NONBLOCK)", -1, errno);

			/*
			 * <connlm> - a limit of the simultaneous sessions of the listener. Only this thread does
			 * increment the counter, so the check-then-increment is safe; the sessions do decrement it
			 * at their end. A RAW listener is limited by its .rawsess instead: the old session may still be
			 * leaving after a takeover. The table of the dispatcher has room for the sum of <connlm>.
			 */
			if ( !$T2R_RELAY(g_listeners[i].mode)
				&& (g_listeners[i].connlm <= __atomic_load_n(&g_listeners[i].sessions, __ATOMIC_ACQUIRE)) )
				{
				$PUTMSG_FAO(T2R$__CONNLIMIT, l_sd, &l_sk.sin_addr, ntohs(l_sk.sin_port), g_listeners[i].connlm);
				close(l_sd);
				g_listeners[i].rejected++;
				continue;
				}

			if ( (l_rc = setsockopt(l_sd, IPPROTO_TCP, TCP_NODELAY, (char *) &s_one, sizeof(s_one))) )
				$PUTMSG_FAO(T2R$__NETSYSWRN, l_sd, "setsockopt(TCP_NODELAY)", l_rc, errno);

			if ( !(l_session = calloc(1, sizeof(T2R$_SESSION))) )
				{
				close(l_sd);
				$PUTMSG_FAO(T2R$__SYSERR, "calloc(session)", 0, errno);
				continue;
				}

			l_session->sd = l_sd;
			l_session->sk = l_sk;
			l_session->target = g_listeners[i].serial;
			l_session->listener = &g_listeners[i];
			l_session->start = time(NULL);
			l_session->netbuf.sz = sizeof(l_session->netbuf.data);
			l_session->netbuf_dsc = &l_session->netbuf;
			l_session->state = T2R$K_STATE_READY;
			clock_gettime(CLOCK_MONOTONIC_COARSE, &l_session->lastio_ts);

			if ( $T2R_RELAY(g_listeners[i].mode) && !(1 & s_net_raw_admit(&g_listeners[i], l_session)) )
				{
				close(l_sd);
				free(l_session);
				g_listeners[i].rejected++;
				continue;
				}

			__atomic_add_fetch(&g_listeners[i].sessions, 1, __ATOMIC_ACQ_REL);	/* Before the session can end */
			g_listeners[i].accepted++;
			s_net_sess_add (l_session);					/* Before the session can end too */

			if ( !$T2R_RELAY(g_listeners[i].mode) )				/* MODBUS: into the table, no thread */
				{
				s_polled[s_polled_nr++] = l_session;
				continue;
				}

			if ( (l_rc = pthread_create(&l_tid, NULL, s_net_relay, l_session)) )	/* RAW/TELNET: its own thread */
				{
				$PUTMSG_FAO(T2R$__SESSFAIL, l_sd, &l_sk.sin_addr, ntohs(l_sk.sin_port), l_rc);

				pthread_mutex_lock(&g_listeners[i].rawlock);		/* RAW: never leave a dangling .rawsess */

				if ( g_listeners[i].rawsess == l_session )
					g_listeners[i].rawsess = NULL;

				pthread_mutex_unlock(&g_listeners[i].rawlock);

				s_net_sess_end (l_session);
				}
			}
		}

	/*
	 * The exit (or a persistent poll() error): every MODBUS session ends here - those of the table, of the work
	 * queue, of the queues of the lines and of the return queue; one a worker or a line thread holds now is ended
	 * by it (s_net_give_back(), s_net_line_enqueue(): s_pool_closed).
	 * RESTART waits for t2r$net_sess_count() to come to 0.
	 */
	pthread_mutex_lock(&s_pool_lock);

	s_pool_closed = 1;
	l_back = s_retq_head;
	l_session = s_jobq_head;
	s_retq_head = s_jobq_head = s_jobq_tail = NULL;

	pthread_mutex_unlock(&s_pool_lock);

	for (T2R$_SESSION *l_next; l_back; l_back = l_next)
		l_next = l_back->q_next, s_polled[s_polled_nr++] = l_back;

	for (T2R$_SESSION *l_next; l_session; l_session = l_next)
		l_next = l_session->q_next, s_polled[s_polled_nr++] = l_session;

	pthread_mutex_lock(&s_pool_lock);					/* The queues of the lines	*/

	for (int i = 0; i < g_serials_nr; i++)
		{
		for (T2R$_SESSION *l_next, *l_s = g_serials[i].lq_head; l_s; l_s = l_next)
			l_next = l_s->q_next, s_polled[s_polled_nr++] = l_s;

		g_serials[i].lq_head = g_serials[i].lq_tail = NULL;
		}

	pthread_mutex_unlock(&s_pool_lock);

	for (int i = 0; i < s_polled_nr; i++)
		s_net_sess_end (s_polled[i]);

	s_polled_nr = 0;

	return	NULL;
}



/*
 *   DESCRIPTION: Close all the has been opened listening sockets, then close all the has been
 *	opened serial devices (once per device). Is called at the exit path of the main routine.
 *	The dispatcher and the session threads are not joined: they terminate on <g_exit_flag>.
 *
 *   INPUTS:
 *	NONE
 *
 *   OUTPUTS:
 *	NONE
 *
 *   IMPLICITE INPUTS:
 *	g_listeners, g_listeners_nr, g_serials_nr
 *
 *   IMPLICITE OUTPUTS:
 *	s_pfd_lsnr, g_serials
 *
 *   RETURNS:
 *	STS$K_SUCCESS (always; a close error of a device is signalled only)
 */
int t2r$net_stop_listeners (void)
{
	for (int i = 0; i < g_listeners_nr; i++ )
		{
		if ( 0 > s_pfd_lsnr[i].fd )						/* This one has not been started */
			continue;

		$PUTMSG_FAO(T2R$__LSNRABRT, s_pfd_lsnr[i].fd, &g_listeners[i].sk.sin_addr, ntohs(g_listeners[i].sk.sin_port));

		close(s_pfd_lsnr[i].fd);
		s_pfd_lsnr[i].fd = -1;
		}

	/*
	 * Serial devices are closed over the table of serials: a few listeners are allowed to share
	 * a single serial device, so a per-listener close would try to close it more than once.
	 */
	for (int i = 0; i < g_serials_nr; i++ )
		{
		if ( g_serials[i].state == T2R$K_STATE_IDLE )
			continue;

		t2r$tty_close (&g_serials[i]);						/* A failure is signalled inside */
		}

	return	STS$K_SUCCESS;
}


/*
 *   DESCRIPTION: Start the network subsystem: for every record of the listeners table open a
 *	TCP socket, bind it to the has been configured address:port, listen() with
 *	T2R$K_LISTEN_BACKLOG, open the target serial device, publish the socket to the poll()
 *	array of the dispatcher and finally start the dispatcher thread. A listener whose bind()/
 *	listen() fails or whose target device cannot be opened is skipped with a diagnostic.
 *
 *   INPUTS:
 *	NONE
 *
 *   OUTPUTS:
 *	NONE
 *
 *   IMPLICITE INPUTS:
 *	g_listeners, g_listeners_nr
 *
 *   IMPLICITE OUTPUTS:
 *	s_pfd_lsnr, g_listeners[].fd, g_serials (the opened devices)
 *
 *   RETURNS:
 *	STS$K_SUCCESS
 *	T2R$__NOLSNRUP	- no one listener has been started
 *	T2R$__SYSERR	- socket() or pthread_create() failed
 */
int t2r$net_start_listeners (void)
{
int	l_rc = STS$K_ERROR, l_sd, l_one = 1, l_count, l_lines;
T2R$_LISTENER	*l_listener;
const socklen_t l_slen = sizeof(struct sockaddr_in);
pthread_t	l_tid;


	for (int i = 0; i < T2R$K_MAX_LISTENERS; i++)				/* poll() ignores a negative descriptor */
		s_pfd_lsnr[i].fd = -1;

	l_count = 0;

	for (int i = 0; i < g_listeners_nr; i++)
		{
		l_listener = &g_listeners[i];
		l_listener->fd = -1;						/* Not started (yet): SHOW GATEWAY */


		if ( 0 > (l_sd = socket(AF_INET, ((l_listener->proto == IPPROTO_UDP) ? SOCK_DGRAM : SOCK_STREAM), 0)) )
				return	$PUTMSG_FAO(T2R$__SYSERR, "socket()", l_sd, errno);

		if( 0 > setsockopt(l_sd, SOL_SOCKET, SO_REUSEADDR, (char *)&l_one, sizeof(l_one))  )
			$PUTMSG_FAO(T2R$__NETSYSWRN, l_sd, "setsockopt(SO_REUSEADDR)", -1, errno);

		if ( 0 > bind(l_sd, (struct sockaddr*) &l_listener->sk, l_slen) )
			{
			close(l_sd);
			$PUTMSG_FAO(T2R$__LSNRERR, &l_listener->sk.sin_addr, ntohs(l_listener->sk.sin_port),
				"bind()", errno);

			continue;
			}

		if ( 0 > (l_rc = listen(l_sd, T2R$K_LISTEN_BACKLOG)) )
			{
			close(l_sd);
			$PUTMSG_FAO(T2R$__LSNRERR, &l_listener->sk.sin_addr, ntohs(l_listener->sk.sin_port),
				"listen()", errno);

			continue;
			}

		/*
		 * A target device is opened BEFORE the socket is published to the poll() array:
		 * we do not want to accept clients for a leg which does not work. An absent device
		 * (DEVABSENT: an USB adapter not plugged in yet) is not fatal - it is opened later.
		 */
		if ( !(1 & (l_rc = t2r$tty_open (l_listener->serial))) && (l_rc != T2R$__DEVABSENT) )
			{
			close(l_sd);							/* Don't leak the descriptor */
			$PUTMSG_FAO(T2R$__TGTOPNERR, &l_listener->sk.sin_addr, ntohs(l_listener->sk.sin_port), &l_listener->serial->devname);

			continue;
			}


		l_listener->fd = l_sd;
		s_pfd_lsnr[i].fd = l_sd;
		s_pfd_lsnr[i].events = POLLIN;


		l_count++;

		$PUTMSG_FAO(T2R$__LSNRRDY, s_pfd_lsnr[i].fd, &l_listener->sk.sin_addr,
			ntohs(l_listener->sk.sin_port), &l_listener->serial->devname);
		}


	if ( !l_count )
		return	$PUTMSG_FAO(T2R$__NOLSNRUP);

	/*
	 * The request pool: the dispatcher's table has room for every MODBUS session the listeners admit (the sum
	 * of <connlm>), its poll() table - for them, the listeners and the eventfd; then the workers
	 */
	for (int i = 0; i < g_listeners_nr; i++)
		s_polled_max += $T2R_RELAY(g_listeners[i].mode) ? 0 : g_listeners[i].connlm;

	if ( !(s_polled = calloc(s_polled_max + 1, sizeof(T2R$_SESSION *)))
		|| !(s_pfd_all = calloc(1 + g_listeners_nr + s_polled_max, sizeof(struct pollfd))) )
		return	$PUTMSG_FAO(T2R$__SYSERR, "calloc(dispatcher)", 0, errno);

	if ( 0 > (l_rc = t2r$wake_open(&s_evfd, &s_evwr)) )
		return	$PUTMSG_FAO(T2R$__SYSERR, "eventfd()", l_rc, errno);

	for (int i = l_count = 0; i < g_workers; i++)
		{
		if ( (l_rc = pthread_create(&l_tid, NULL, s_net_worker, NULL)) )
			$PUTMSG_FAO(T2R$__POOLERR, i, l_rc);	/* Worker #i	*/
		else	l_count++;
		}

	if ( !l_count )
		return	$PUTMSG_FAO(T2R$__SYSERR, "pthread_create(worker)", l_rc, l_rc);

	/*
	 * A thread for every line a MODBUS listener serves: its queue, its RTU buffers. Without it the requests of the line
	 * would wait for ever: a failure is fatal.
	 */
	for (int i = l_lines = 0; i < g_listeners_nr; i++)
		{
		T2R$_SERIAL	*l_serial = g_listeners[i].serial;
		T2R$_LINEARG	*l_la;

		if ( $T2R_RELAY(g_listeners[i].mode) || (0 > g_listeners[i].fd) || l_serial->lq_on )
			continue;

		if ( !(l_la = calloc(1, sizeof(T2R$_LINEARG))) )
			return	$PUTMSG_FAO(T2R$__SYSERR, "calloc(line)", 0, errno);

		l_la->serial = l_serial;

		if ( (l_rc = pthread_cond_init(&l_serial->lq_cond, NULL)) )
			return	free(l_la), $PUTMSG_FAO(T2R$__SYSERR, "pthread_cond_init(line)", l_rc, l_rc);

		if ( (l_rc = pthread_create(&l_tid, NULL, s_net_line, l_la)) )
			return	free(l_la), $PUTMSG_FAO(T2R$__SYSERR, "pthread_create(line)", l_rc, l_rc);

		l_serial->lq_on = 1;
		l_lines++;
		}

	$PUTMSG_FAO(T2R$__POOLSTART, l_count, l_lines, s_polled_max);

	if ( (l_rc = pthread_create(&l_tid, NULL, s_net_listener, NULL)) )
		return	$PUTMSG_FAO(T2R$__SYSERR, "pthread_create(listener)", l_rc, errno);



	return	STS$K_SUCCESS;
}
