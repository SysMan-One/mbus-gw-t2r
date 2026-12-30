#define	__MODULE__	"T2R-CTL"
#define	__IDENT__	"V.01-06"
#define	__REV__		"01.06.00"

/*
**++
**
**  FACILITY: A yet another TCP to RTU gateway for MODBUS
**
**  ENVIRONMENT: Linux
**
**  DESCRIPTION: The control channel of the gateway: a local AF_UNIX stream socket (/CONTROL=<path>,
**	default T2R$K_CTL_SOCK, rights T2R$K_CTL_MODE), served by one thread of its own. Nothing is
**	opened to the network: who may control the gateway is decided by the rights of the socket file.
**
**	The protocol is the StarLet AVProto TLV, one request per connection; the PDU, the command codes
**	and the tags are described in src/t2r_ctlproto.h, the client is mbus-ctl (src/mbus_ctl.c):
**
**	    the client sends ONE PDU:	magic "MBUSCTL", u_csr = T2R$K_CTL_CMD_*, the arguments as TLVs
**	    the gateway answers:	ONE PDU: u_csr = the status (the low bit - success), the same u_seq,
**					the data as the records (REC=GATEWAY/LISTENER/LINE/CONN/RESET/CHECK)
**					and REASON on a failure; then closes the connection.
**
**	A PDU with a wrong magic or too long is not answered: the connection is closed at once.
**
**	The commands (see s_ctl_cmds[]):
**		SHOW_GATEWAY		- GATEWAY + LISTENER records
**		SHOW_LINES		- LINE records (the serial lines)
**		SHOW_CONNECTIONS	- LISTENER + CONN records (the TCP clients and their counters)
**		RESET_CONNECTIONS	- ALL | ID | ADDR [PORT]: shutdown() of the client sockets
**		RESTART_GATEWAY		- check the settings by a child "/CHECK" run, then re-exec
**		SEND_BREAK		- DEVICE | LINE [BRKMSEC]: a BREAK to a serial line (T2R-TTY)
**
**	How it is plugged into the gateway: main() calls t2r$ctl_start() after the listeners are up and
**	t2r$ctl_stop() at the exit; the sessions are seen through the registry of T2R-NET
**	(t2r$net_sess_walk()); RESTART raises <g_restart_flag> and <g_exit_flag>, main() does the rest.
**	The data path (T2R-NET sessions, T2R-TTY) does not know about this module at all: SEND BREAK calls
**	t2r$tty_send_break(), which hands the request to a RAW/TELNET session of the line itself.
**
**  AUTHORS: StarLet Squad and Ruslan R. Laishev (AKA: BadAss SysMan)
**
**  SPDX-License-Identifier: Apache-2.0
**
**  CREATION DATE:  06-NOV-2026
**
**  MODIFICATION HISTORY:
**
**	06-NOV-2026	CLD	V.01-01 / REV: 01.01.00 - Initial revision.
**
**	07-NOV-2026	CLD	V.01-01 / REV: 01.01.00 - The protocol is the AVProto TLV (src/t2r_ctlproto.h),
**				the text request lines and the HELP request are gone.
**
**	17-NOV-2026	CLD	V.01-01ECO02 / REV: 01.01.02 - t2r$ctl_start() takes the path as an ASC and gives it
**				to CTLREADY/CTLBUSY/CTLERR as it is (!AC); s_ctl_path is an ASC (its sts is kept
**				NUL-terminated for lstat()/unlink()/chmod()), SHOW GATEWAY sends it by its length.
**
**	19-NOV-2026	RRL	Reduce usage of  strlen() and ASCIZ.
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
**	25-NOV-2026	CLD	V.01-04ECO04 / REV: 01.04.04 - t2r$ctl_start(): s_ctl_path is copied by the known
**				length of the path: __util$str2asc() looks for the NUL in up to 254 octets, sun_path has 108
**				(-Wstringop-overread of GCC 14); no change of behaviour.
**
**	29-NOV-2026	CLD	V.01-04ECO05 / REV: 01.04.05 - s_ctl_putaz(): strlen() and a cut, was strnlen() with a bound
**				of 512 - GCC (-O1 -fsanitize=address) warned -Wstringop-overread for a 7-octet literal.
**
**	01-DEC-2026	CLD	V.01-04ECO06 / REV: 01.04.06 - <g_exit_flag>, <g_trace> come from t2r_defs.h (volatile sig_atomic_t),
**				were extern int here; no change of behaviour.
**
**	04-DEC-2026	CLD	V.01-05 / REV: 01.05.00 - SEND_BREAK (s_ctl_send_break(), t2r$tty_send_break() of T2R-TTY): a
**				BREAK to a serial line, chosen by its device or line number; the MODE of a TELNET listener.
**
**	07-DEC-2026	RRL	V.01-05ECO01 / REV: 01.05.01 - s_ctl_fail(): a cut REASON is at most sizeof(l_text) - 1
**				octets (was sizeof(l_text): the NUL of vsnprintf() went out with it), a failed vsnprintf()
**				gives an empty REASON (TheWorks 49-100).
**
**	29-DEC-2026	CLD	V.01-06 / REV: 01.06.00 - The core of the commands is apart from the channel: s_ctl_exec() runs a
**				command (one at a time, s_ctl_exec_lock: the TLV thread and the MQTT channel), the answer is TLV
**				or JSON (T2R$_CTL_ANS.json: s_ctl_put()/s_ctl_rec() append "name":value, s_ctl_tags[] - the tags
**				by name); t2r$ctl_json() takes a JSON request, makes the TLV request of it and gives the JSON
**				answer - the MQTT channel (T2R-MQTT) uses it. The TLV channel is not changed.
**
**	29-DEC-2026	CLD	V.01-06 (cont.) - JSON: the fields of a command which answers without a record (SEND BREAK)
**				go into a record "result" (they were dropped: "records" was empty). A number of a JSON request out of the range of
**				its tag (WORD 0..65535, LONGWORD 0..4294967295, no negative) is refused - it was cut to the field.
**	30-DEC-2026	CLD	V.01-06 (cont.) - The settings check of RESTART runs the program by t2r$self_exe() (macOS: no /proc).
**--
*/

#include	<stdio.h>
#include	<stdlib.h>
#include	<stdint.h>
#include	<inttypes.h>
#include	<stdarg.h>
#include	<string.h>
#include	<strings.h>
#include	<errno.h>
#include	<unistd.h>
#include	<poll.h>
#include	<spawn.h>
#include	<time.h>
#include	<sys/types.h>
#include	<sys/stat.h>
#include	<sys/socket.h>
#include	<sys/un.h>
#include	<sys/wait.h>


#define		__FAC__	"T2R"
#define		__TFAC__ __FAC__ ": "					/* Special prefix for $TRACE			*/

#include	"utility_routines.h"
#include	"t2r_defs.h"
#include	"t2r_msgs.h"
#include	"t2r_ctlproto.h"


extern int	g_restart_flag;					/* <g_exit_flag>, <g_trace> - t2r_defs.h */
extern time_t	g_start_time;
extern const ASC g_t2r_ident, g_t2r_rev;
extern ASC	g_settings;

extern T2R$_LISTENER	g_listeners[];
extern int		g_listeners_nr;
extern T2R$_SERIAL	g_serials[];
extern int		g_serials_nr;

extern char	**environ;


static	int		s_ctl_sd = -1;						/* The listening AF_UNIX socket		*/
static	pthread_t	s_ctl_tid;						/* The control thread, joined at the stop	*/
static	ASC		s_ctl_path;						/* < sizeof(sun_path): sts stays NUL-terminated */


/*
 * An answer is composed in memory as one AVProto PDU of T2R$K_CTL_ANSSZ octets, then sent at once:
 * the registry lock is never held over a write to a slow client.
 */
typedef struct	t2r_ctl_ans_t {
	AVPROTO_PDU	*pdu;							/* T2R$K_CTL_ANSSZ octets		*/
	int		cut;							/* Flag: No room for one more record	*/

	/*
	 * V.01-06: the same answer as JSON (the MQTT channel, t2r$ctl_json()): .pdu is NULL then, every
	 * s_ctl_put() appends "name":value to the record object of the last s_ctl_rec()
	 */
	char		*json;							/* T2R$K_CTL_JSONSZ octets, or NULL: TLV	*/
	size_t		jlen;							/* Octets in .json			*/
	int		jrecs;							/* Records opened			*/
	int		restart;						/* RESTART GATEWAY is accepted: the caller	*/
										/* raises the flags after the answer	*/
	int		jcount;							/* COUNT has been put (RESET): .count	*/
	uint32_t	count;
	unsigned	jreasonlen;						/* REASON of a failure, top level	*/
	char		jreason [T2R$K_CTL_RECMAX / 2];
} T2R$_CTL_ANS;

#define	T2R$K_CTL_JSONSZ	16384					/* The longest JSON answer (MQTT payload)	*/
#define	T2R$K_CTL_JSONREC	1024					/* Room kept for one record + the tail	*/
#define	T2R$K_CTL_JSONANS	(T2R$K_CTL_JSONSZ + T2R$K_CTL_JSONREC + 6 * (T2R$K_CTL_RECMAX / 2) + 64)	/* Records +	*/
										/* the envelope + REASON escaped at its longest	*/

static pthread_mutex_t	s_ctl_exec_lock = PTHREAD_MUTEX_INITIALIZER;	/* One command at a time: TLV or MQTT	*/

/*
 * The tags of the protocol by name and type: the keys of a JSON request and answer (t2r_ctlproto.h)
 */
typedef struct	t2r_ctl_tagdef_t {
	uint16_t	tag, type;
	const char	*name;
} T2R$_CTL_TAGDEF;

static const T2R$_CTL_TAGDEF	s_ctl_tags [] = {
	{T2R$K_CTL_TAG_REC, TAG$K_WORD, "rec"},		{T2R$K_CTL_TAG_REASON, TAG$K_BBLOCK, "reason"},
	{T2R$K_CTL_TAG_TEXT, TAG$K_BBLOCK, "text"},	{T2R$K_CTL_TAG_COUNT, TAG$K_LONGWORD, "count"},
	{T2R$K_CTL_TAG_ALL, TAG$K_LONGWORD, "all"},	{T2R$K_CTL_TAG_CUT, TAG$K_WORD, "cut"},
	{T2R$K_CTL_TAG_IDENT, TAG$K_BBLOCK, "ident"},	{T2R$K_CTL_TAG_REV, TAG$K_BBLOCK, "rev"},
	{T2R$K_CTL_TAG_ARCH, TAG$K_BBLOCK, "arch"},	{T2R$K_CTL_TAG_PID, TAG$K_LONGWORD, "pid"},
	{T2R$K_CTL_TAG_STARTED, TAG$K_QWORD, "started"}, {T2R$K_CTL_TAG_NOW, TAG$K_QWORD, "now"},
	{T2R$K_CTL_TAG_SETTINGS, TAG$K_BBLOCK, "settings"}, {T2R$K_CTL_TAG_CONTROL, TAG$K_BBLOCK, "control"},
	{T2R$K_CTL_TAG_LINES, TAG$K_LONGWORD, "lines"},	{T2R$K_CTL_TAG_LISTENERS, TAG$K_LONGWORD, "listeners"},
	{T2R$K_CTL_TAG_UP, TAG$K_LONGWORD, "up"},	{T2R$K_CTL_TAG_CONNECTIONS, TAG$K_LONGWORD, "connections"},
	{T2R$K_CTL_TAG_LSN, TAG$K_LONGWORD, "lsn"},	{T2R$K_CTL_TAG_ADDR, TAG$K_LONGWORD, "addr"},
	{T2R$K_CTL_TAG_PORT, TAG$K_WORD, "port"},	{T2R$K_CTL_TAG_MODE, TAG$K_WORD, "mode"},
	{T2R$K_CTL_TAG_TARGET, TAG$K_BBLOCK, "target"},	{T2R$K_CTL_TAG_STATE, TAG$K_WORD, "state"},
	{T2R$K_CTL_TAG_CONNLM, TAG$K_LONGWORD, "connlm"}, {T2R$K_CTL_TAG_IDLETMO, TAG$K_LONGWORD, "idletmo"},
	{T2R$K_CTL_TAG_SESSIONS, TAG$K_LONGWORD, "sessions"}, {T2R$K_CTL_TAG_ACCEPTED, TAG$K_LONGWORD, "accepted"},
	{T2R$K_CTL_TAG_REJECTED, TAG$K_LONGWORD, "rejected"}, {T2R$K_CTL_TAG_LINE, TAG$K_LONGWORD, "line"},
	{T2R$K_CTL_TAG_DEVICE, TAG$K_BBLOCK, "device"},	{T2R$K_CTL_TAG_BAUD, TAG$K_LONGWORD, "baud"},
	{T2R$K_CTL_TAG_DATABITS, TAG$K_WORD, "databits"}, {T2R$K_CTL_TAG_PARITY, TAG$K_WORD, "parity"},
	{T2R$K_CTL_TAG_STOPBITS, TAG$K_WORD, "stopbits"}, {T2R$K_CTL_TAG_IOTMO, TAG$K_LONGWORD, "iotmo"},
	{T2R$K_CTL_TAG_LATEGD, TAG$K_LONGWORD, "lategd"}, {T2R$K_CTL_TAG_RS485, TAG$K_WORD, "rs485"},
	{T2R$K_CTL_TAG_ADDTS, TAG$K_WORD, "addts"},	{T2R$K_CTL_TAG_ID, TAG$K_LONGWORD, "id"},
	{T2R$K_CTL_TAG_SD, TAG$K_LONGWORD, "sd"},	{T2R$K_CTL_TAG_SINCE, TAG$K_QWORD, "since"},
	{T2R$K_CTL_TAG_RESET, TAG$K_WORD, "reset"},	{T2R$K_CTL_TAG_NREQ, TAG$K_QWORD, "nreq"},
	{T2R$K_CTL_TAG_NANS, TAG$K_QWORD, "nans"},	{T2R$K_CTL_TAG_NERR, TAG$K_QWORD, "nerr"},
	{T2R$K_CTL_TAG_NRX, TAG$K_QWORD, "nrx"},	{T2R$K_CTL_TAG_NTX, TAG$K_QWORD, "ntx"},
	{T2R$K_CTL_TAG_BRKMSEC, TAG$K_LONGWORD, "brkmsec"}, {T2R$K_CTL_TAG_RELAY, TAG$K_WORD, "relay"},
};

static const char	*s_ctl_recnames [T2R$K_CTL_REC_MAX] = {
	[T2R$K_CTL_REC_GATEWAY] = "gateway", [T2R$K_CTL_REC_LISTENER] = "listener", [T2R$K_CTL_REC_LINE] = "line",
	[T2R$K_CTL_REC_CONN] = "connection", [T2R$K_CTL_REC_RESET] = "reset", [T2R$K_CTL_REC_CHECK] = "check" };



/*
 *   DESCRIPTION: Find a tag of the protocol by its id or by its name (a key of JSON, any case).
 *
 *   INPUTS:
 *	a_tag:		A tag id, or 0 - by the name
 *	a_name, a_len:	The name (with a_tag == 0)
 *
 *   RETURNS:
 *	The definition, NULL - unknown
 */
static const T2R$_CTL_TAGDEF *	s_ctl_tagdef (
		unsigned	a_tag,
	const	char		*a_name,
		size_t		a_len
		)
{
	for (size_t i = 0; i < $ARRSZ(s_ctl_tags); i++)
		{
		if ( a_tag ? (s_ctl_tags[i].tag == a_tag)
			: ((strlen(s_ctl_tags[i].name) == a_len) && !strncasecmp(s_ctl_tags[i].name, a_name, a_len)) )
			return	&s_ctl_tags[i];
		}

	return	NULL;
}



/*
 *   DESCRIPTION: Append to the JSON answer: text as it is, or a JSON string (quoted, escaped). Once there is no
 *	room the answer is cut.
 *
 *   INPUTS:
 *	a_ans:		An answer in JSON
 *	a_str, a_len:	The text
 *	a_quote:	1 - as a JSON string
 *
 *   RETURNS:
 *	NONE
 */
static void	s_ctl_jput (
		T2R$_CTL_ANS	*a_ans,
	const	char		*a_str,
		size_t		a_len,
		int		a_quote
		)
{
size_t	l_need = a_quote ? 2 : 0, l_n;
char	*l_p;

	for (size_t i = 0; i < a_len; i++)					/* The room first: all or nothing,	*/
		l_need += !a_quote ? 1 : ((a_str[i] == '"') || (a_str[i] == '\\')) ? 2	/* never a string cut in the middle */
			: ((unsigned char) a_str[i] < 0x20) ? 6 : 1;

	if ( (a_ans->jlen + l_need + 1) >= T2R$K_CTL_JSONSZ )
		{
		a_ans->cut = 1;
		return;
		}

	l_p = a_ans->json + a_ans->jlen;

	if ( a_quote )
		*l_p++ = '"';

	for (size_t i = 0; i < a_len; i++)
		{
		if ( a_quote && ((a_str[i] == '"') || (a_str[i] == '\\')) )
			*l_p++ = '\\', *l_p++ = a_str[i];
		else if ( a_quote && ((unsigned char) a_str[i] < 0x20) )
			l_n = (size_t) snprintf(l_p, 7, "\\u%04x", (unsigned char) a_str[i]), l_p += l_n;
		else	*l_p++ = a_str[i];
		}

	if ( a_quote )
		*l_p++ = '"';

	*l_p = '\0';
	a_ans->jlen = (size_t) (l_p - a_ans->json);
}



/*
 *   DESCRIPTION: Append to the envelope of a JSON answer (t2r$ctl_json()) within its room: snprintf() tells the length
 *	it would have written, the room is what counts.
 *
 *   INPUTS:
 *	a_buf, a_cap:	The answer buffer and its size
 *	a_len:		Octets in it
 *	a_fmt, ...:	A format and its arguments
 *
 *   OUTPUTS:
 *	a_len:		Advanced by what has been written (the NUL is kept)
 *
 *   RETURNS:
 *	NONE
 */
static void	s_ctl_jcat (
		char		*a_buf,
		size_t		a_cap,
		size_t		*a_len,
	const	char		*a_fmt,
		...
		)
{
va_list	l_ap;
int	l_n;
size_t	l_room = (a_cap > *a_len) ? a_cap - *a_len : 0;

	if ( l_room < 2 )
		return;

	va_start(l_ap, a_fmt);
	l_n = vsnprintf(a_buf + *a_len, l_room, a_fmt, l_ap);
	va_end(l_ap);

	if ( l_n > 0 )
		*a_len += $MIN((size_t) l_n, l_room - 1);
}



/*
 *   DESCRIPTION: One field of a record as JSON: "name":value. ADDR is "a.b.c.d", PARITY - "N"/"E"/"O", a BBLOCK - a
 *	string, a number - a number.
 *
 *   INPUTS:
 *	a_ans:		An answer in JSON
 *	a_tag, a_type:	The tag
 *	a_val, a_valsz:	Its value (a number - in the host byte order)
 *
 *   RETURNS:
 *	NONE
 */
static void	s_ctl_jfield (
		T2R$_CTL_ANS	*a_ans,
		unsigned	a_tag,
		unsigned	a_type,
	const	void		*a_val,
		unsigned	a_valsz
		)
{
const T2R$_CTL_TAGDEF *l_def = s_ctl_tagdef(a_tag, NULL, 0);
char	l_num [32];
uint64_t l_v = 0;
uint32_t l_l;
uint16_t l_w;
int	l_n;
size_t	l_save;

	if ( !l_def )
		return;

	l_save = a_ans->jlen;							/* A field is whole or not at all	*/

	if ( a_ans->json[a_ans->jlen - 1] != '{' )
		s_ctl_jput(a_ans, ",", 1, 0);

	s_ctl_jput(a_ans, l_def->name, strlen(l_def->name), 1);
	s_ctl_jput(a_ans, ":", 1, 0);

	if ( a_type == TAG$K_BBLOCK )
		s_ctl_jput(a_ans, a_val, a_valsz, 1);
	else	{
		if ( a_type == TAG$K_WORD )
			memcpy(&l_w, a_val, sizeof(l_w)), l_v = l_w;
		else if ( a_type == TAG$K_LONGWORD )
			memcpy(&l_l, a_val, sizeof(l_l)), l_v = l_l;
		else	memcpy(&l_v, a_val, sizeof(l_v));

		if ( a_tag == T2R$K_CTL_TAG_ADDR )
			l_n = snprintf(l_num, sizeof(l_num), "\"%u.%u.%u.%u\"", (unsigned) (l_v >> 24) & 0xff, (unsigned) (l_v >> 16) & 0xff,
				(unsigned) (l_v >> 8) & 0xff, (unsigned) l_v & 0xff);
		else if ( a_tag == T2R$K_CTL_TAG_PARITY )
			l_n = snprintf(l_num, sizeof(l_num), "\"%c\"", (char) l_v);
		else	l_n = snprintf(l_num, sizeof(l_num), "%" PRIu64, l_v);

		s_ctl_jput(a_ans, l_num, (size_t) l_n, 0);
		}

	if ( a_ans->cut )							/* No "name": without its value	*/
		{
		a_ans->jlen = l_save;
		a_ans->json[l_save] = '\0';
		}
}



/*
 *   DESCRIPTION: Append one TLV to the answer. Once the answer is cut, nothing more is put.
 *
 *   INPUTS:
 *	a_ans:		An answer
 *	a_tag:		A tag id, T2R$K_CTL_TAG_*
 *	a_type:		TAG$K_WORD/LONGWORD/QWORD/BBLOCK
 *	a_val:		The value (a number - in the host byte order)
 *	a_valsz:	The size of the value
 *
 *   OUTPUTS:
 *	a_ans:		.pdu; .cut if there is no room
 *
 *   RETURNS:
 *	NONE
 */
static void	s_ctl_put (
		T2R$_CTL_ANS	*a_ans,
		unsigned	a_tag,
		unsigned	a_type,
	const	void		*a_val,
		unsigned	a_valsz
		)
{
	if ( a_ans->cut )
		return;

	if ( a_ans->json )							/* MQTT: the REC tag is s_ctl_rec()'s,	*/
		{								/* REASON and COUNT are of the answer	*/
		if ( a_tag == T2R$K_CTL_TAG_REASON )
			{
			a_ans->jreasonlen = $MIN(a_valsz, (unsigned) sizeof(a_ans->jreason));
			memcpy(a_ans->jreason, a_val, a_ans->jreasonlen);
			}
		else if ( (a_tag == T2R$K_CTL_TAG_COUNT) && (a_valsz == sizeof(uint32_t)) )
			{
			memcpy(&a_ans->count, a_val, sizeof(uint32_t));
			a_ans->jcount = 1;
			}
		else if ( a_tag != T2R$K_CTL_TAG_REC )
			{
			/*
			 * A command which answers by fields alone, with no record (SEND BREAK: device, brkmsec, relay): a record
			 * "result" holds them - JSON has no place for a field outside an object of "records"
			 */
			if ( !a_ans->jrecs )
				{
				static const char l_result [] = "{\"rec\":\"result\"";

				a_ans->jrecs++;
				s_ctl_jput(a_ans, l_result, sizeof(l_result) - 1, 0);
				}

			s_ctl_jfield(a_ans, a_tag, a_type, a_val, a_valsz);
			}

		return;
		}

	if ( !(1 & __tlv$put(a_ans->pdu, T2R$K_CTL_ANSSZ, a_tag, a_type, (void *) a_val, a_valsz)) )
		a_ans->cut = 1;
}


/*
 *   DESCRIPTION: The typed forms of s_ctl_put(): a WORD, a LONGWORD, a QWORD, a text (at most
 *	T2R$K_CTL_RECMAX / 2 octets).
 */
static inline void	s_ctl_putw (T2R$_CTL_ANS *a_ans, unsigned a_tag, uint16_t a_val)
{
	s_ctl_put(a_ans, a_tag, TAG$K_WORD, &a_val, sizeof(a_val));
}

static inline void	s_ctl_putl (T2R$_CTL_ANS *a_ans, unsigned a_tag, uint32_t a_val)
{
	s_ctl_put(a_ans, a_tag, TAG$K_LONGWORD, &a_val, sizeof(a_val));
}

static inline void	s_ctl_putq (T2R$_CTL_ANS *a_ans, unsigned a_tag, uint64_t a_val)
{
	s_ctl_put(a_ans, a_tag, TAG$K_QWORD, &a_val, sizeof(a_val));
}

static inline void	s_ctl_putaz (T2R$_CTL_ANS *a_ans, unsigned a_tag, const char *a_val)
{
const size_t	l_len = strlen(a_val);

	s_ctl_put(a_ans, a_tag, TAG$K_BBLOCK, a_val, (unsigned) ((l_len > (T2R$K_CTL_RECMAX / 2)) ? (T2R$K_CTL_RECMAX / 2) : l_len));
}

static inline void	s_ctl_putac (T2R$_CTL_ANS *a_ans, unsigned a_tag, const ASC *a_val)
{
const int	l_len = $MIN( $ASCLEN(a_val), (T2R$K_CTL_RECMAX / 2) );

	s_ctl_put(a_ans, a_tag, TAG$K_BBLOCK, $ASCPTR(a_val), l_len);
}


/*
 *   DESCRIPTION: Start a record: the REC tag. With less than T2R$K_CTL_RECMAX octets of room (and the
 *	room for CUT and REASON) the answer is cut here: whole records only.
 *
 *   INPUTS:
 *	a_ans:		An answer
 *	a_rec:		T2R$K_CTL_REC_*
 *
 *   OUTPUTS:
 *	a_ans:		.cut
 *
 *   RETURNS:
 *	NONE
 */
static void	s_ctl_rec (
		T2R$_CTL_ANS	*a_ans,
		uint16_t	a_rec
		)
{
	if ( a_ans->json )							/* MQTT: close the last record, open one */
		{
		if ( (a_ans->jlen + T2R$K_CTL_JSONREC) >= T2R$K_CTL_JSONSZ )
			a_ans->cut = 1;

		if ( a_ans->cut )
			return;

		const char *l_open = a_ans->jrecs ? "},{\"rec\":" : "{\"rec\":";
		const char *l_name = ((a_rec < T2R$K_CTL_REC_MAX) && s_ctl_recnames[a_rec]) ? s_ctl_recnames[a_rec] : "?";

		a_ans->jrecs++;
		s_ctl_jput(a_ans, l_open, strlen(l_open), 0);
		s_ctl_jput(a_ans, l_name, strlen(l_name), 1);

		return;
		}

	if ( (sizeof(AVPROTO_HDR) + be32toh(a_ans->pdu->r_hdr.u_len) + 2 * T2R$K_CTL_RECMAX) > T2R$K_CTL_ANSSZ )
		a_ans->cut = 1;

	s_ctl_putw(a_ans, T2R$K_CTL_TAG_REC, a_rec);
}



/*
 *   DESCRIPTION: Put the REASON of a failure (snprintf() style: the protocol data, not a message of
 *	the log).
 *
 *   INPUTS:
 *	a_ans:		An answer
 *	a_fmt, ...:	A format and its arguments
 *
 *   RETURNS:
 *	STS$K_ERROR - for "return s_ctl_fail(...)"
 */
static int	s_ctl_fail (
		T2R$_CTL_ANS	*a_ans,
	const	char	*a_fmt,
		...
		)
{
va_list	l_ap;
char	l_text[T2R$K_CTL_RECMAX / 2];
int	l_cut = a_ans->cut, l_len;

	va_start(l_ap, a_fmt);
	l_len = vsnprintf(l_text, sizeof(l_text), a_fmt, l_ap);
	va_end(l_ap);

	l_len = $RANGE(l_len, 0, (int) sizeof(l_text) - 1);			/* vsnprintf() tells the whole length	*/
										/* (or -1): no NUL goes to REASON	*/

	a_ans->cut = 0;								/* The room for it is kept by s_ctl_rec() */
	s_ctl_put(a_ans, T2R$K_CTL_TAG_REASON, TAG$K_BBLOCK, l_text, (unsigned) l_len);
	a_ans->cut = l_cut;

	return	STS$K_ERROR;
}



/*
 *   DESCRIPTION: Get a number argument of a request: a WORD, LONGWORD or QWORD TLV. __tlv$lookup(),
 *	not __tlv$get(): the wire length must be checked against the type (StarLet 1.6 does not).
 *
 *   INPUTS:
 *	a_req:		The request PDU
 *	a_reqsz:	Its real size
 *	a_tag:		A tag id
 *
 *   OUTPUTS:
 *	a_val:		The value
 *
 *   RETURNS:
 *	STS$K_SUCCESS, STS$K_WARN - absent, STS$K_ERROR - not a number or ill-formed
 */
static int	s_ctl_getnum (
		void		*a_req,
		unsigned	a_reqsz,
		unsigned	a_tag,
		uint64_t	*a_val
		)
{
int	l_rc;
unsigned	l_type = 0, l_len = 0;
void	*l_p = NULL;
uint16_t	l_w;
uint32_t	l_l;
uint64_t	l_q;

	if ( !(1 & (l_rc = __tlv$lookup(a_req, a_reqsz, NULL, a_tag, &l_type, &l_p, &l_len))) )
		return	l_rc;

	if ( (l_type == TAG$K_WORD) && (l_len == sizeof(l_w)) )
		memcpy(&l_w, l_p, sizeof(l_w)), *a_val = be16toh(l_w);
	else if ( (l_type == TAG$K_LONGWORD) && (l_len == sizeof(l_l)) )
		memcpy(&l_l, l_p, sizeof(l_l)), *a_val = be32toh(l_l);
	else if ( (l_type == TAG$K_QWORD) && (l_len == sizeof(l_q)) )
		memcpy(&l_q, l_p, sizeof(l_q)), *a_val = be64toh(l_q);
	else	return	STS$K_ERROR;

	return	STS$K_SUCCESS;
}



/* The MODE field of a listener mode: T2R$K_MODE_* -> T2R$K_CTL_MODE_* */
static inline uint16_t	s_ctl_mode (int a_mode)
{
	return	(a_mode == T2R$K_MODE_RAW) ? T2R$K_CTL_MODE_RAW : (a_mode == T2R$K_MODE_TELNET) ? T2R$K_CTL_MODE_TELNET : T2R$K_CTL_MODE_MODBUS;
}



/*
 *   DESCRIPTION: Put the ADDR and PORT fields of a socket address.
 *
 *   INPUTS:
 *	a_ans:		An answer
 *	a_sk:		A socket address
 *
 *   RETURNS:
 *	NONE
 */
static void	s_ctl_put_addr (
		T2R$_CTL_ANS	*a_ans,
	const struct sockaddr_in *a_sk
		)
{
	s_ctl_putl(a_ans, T2R$K_CTL_TAG_ADDR, ntohl(a_sk->sin_addr.s_addr));
	s_ctl_putw(a_ans, T2R$K_CTL_TAG_PORT, ntohs(a_sk->sin_port));
}



/*
 *   DESCRIPTION: Put a LISTENER record per listener.
 *
 *   INPUTS:
 *	a_ans:		An answer
 *
 *   IMPLICIT INPUTS:
 *	g_listeners, g_listeners_nr
 *
 *   RETURNS:
 *	NONE
 */
static void	s_ctl_put_listeners (
		T2R$_CTL_ANS	*a_ans
		)
{
T2R$_LISTENER	*l_lsnr;

	for (int i = 0; i < g_listeners_nr; i++)
		{
		l_lsnr = &g_listeners[i];

		s_ctl_rec(a_ans, T2R$K_CTL_REC_LISTENER);
		s_ctl_putl(a_ans, T2R$K_CTL_TAG_LSN, (uint32_t) i);
		s_ctl_put_addr(a_ans, &l_lsnr->sk);
		s_ctl_putw(a_ans, T2R$K_CTL_TAG_MODE, s_ctl_mode(l_lsnr->mode));
		s_ctl_putac(a_ans, T2R$K_CTL_TAG_TARGET, &l_lsnr->target);
		s_ctl_putw(a_ans, T2R$K_CTL_TAG_STATE, (0 <= l_lsnr->fd) ? T2R$K_CTL_STATE_UP : T2R$K_CTL_STATE_DOWN);
		s_ctl_putl(a_ans, T2R$K_CTL_TAG_CONNLM, (uint32_t) l_lsnr->connlm);
		s_ctl_putl(a_ans, T2R$K_CTL_TAG_IDLETMO, (uint32_t) l_lsnr->idletmo);
		s_ctl_putl(a_ans, T2R$K_CTL_TAG_SESSIONS, (uint32_t) __atomic_load_n(&l_lsnr->sessions, __ATOMIC_ACQUIRE));
		s_ctl_putl(a_ans, T2R$K_CTL_TAG_ACCEPTED, l_lsnr->accepted);
		s_ctl_putl(a_ans, T2R$K_CTL_TAG_REJECTED, l_lsnr->rejected);
		}
}



/*
 *   DESCRIPTION: A t2r$net_sess_walk() routine of SHOW CONNECTIONS: put a CONN record of a session.
 *
 *   INPUTS:
 *	a_session:	A session (the registry lock is held)
 *	a_arg:		T2R$_CTL_ANS * - the answer
 *
 *   RETURNS:
 *	STS$K_SUCCESS - go on
 */
static int	s_ctl_conn_rec (
		T2R$_SESSION	*a_session,
		void		*a_arg
		)
{
T2R$_CTL_ANS	*l_ans = a_arg;

	s_ctl_rec(l_ans, T2R$K_CTL_REC_CONN);
	s_ctl_putl(l_ans, T2R$K_CTL_TAG_ID, a_session->id);
	s_ctl_putl(l_ans, T2R$K_CTL_TAG_SD, (uint32_t) a_session->sd);
	s_ctl_putl(l_ans, T2R$K_CTL_TAG_LSN, (uint32_t) (a_session->listener - g_listeners));
	s_ctl_putw(l_ans, T2R$K_CTL_TAG_MODE, s_ctl_mode(a_session->listener->mode));
	s_ctl_put_addr(l_ans, &a_session->sk);
	s_ctl_putq(l_ans, T2R$K_CTL_TAG_SINCE, (uint64_t) a_session->start);
	s_ctl_putw(l_ans, T2R$K_CTL_TAG_RESET, (uint16_t) !!a_session->reset);
	s_ctl_putq(l_ans, T2R$K_CTL_TAG_NREQ, a_session->nreq);
	s_ctl_putq(l_ans, T2R$K_CTL_TAG_NANS, a_session->nans);
	s_ctl_putq(l_ans, T2R$K_CTL_TAG_NERR, a_session->nerr);
	s_ctl_putq(l_ans, T2R$K_CTL_TAG_NRX, a_session->nrx);
	s_ctl_putq(l_ans, T2R$K_CTL_TAG_NTX, a_session->ntx);

	return	STS$K_SUCCESS;
}



/*
 *   DESCRIPTION: SHOW CONNECTIONS - the listeners and the TCP clients with their counters.
 *
 *   INPUTS:
 *	a_ans:		An answer
 *	a_req, a_reqsz:	The request PDU (no arguments)
 *
 *   RETURNS:
 *	STS$K_SUCCESS
 */
static int	s_ctl_show_conn (
		T2R$_CTL_ANS	*a_ans,
		void		*a_req,
		unsigned	a_reqsz
		)
{
	s_ctl_put_listeners(a_ans);
	t2r$net_sess_walk(s_ctl_conn_rec, a_ans);

	return	STS$K_SUCCESS;
}



/*
 *   DESCRIPTION: A t2r$net_sess_walk() routine of SHOW LINES: count the sessions of every serial line.
 *
 *   INPUTS:
 *	a_session:	A session (the registry lock is held)
 *	a_arg:		int [T2R$K_MAX_SERIALS] - the counters
 *
 *   RETURNS:
 *	STS$K_SUCCESS - go on
 */
static int	s_ctl_line_count (
		T2R$_SESSION	*a_session,
		void		*a_arg
		)
{
int	l_idx = (int) (a_session->target - g_serials);

	if ( $ISINRANGE(l_idx, 0, g_serials_nr - 1) )
		((int *) a_arg)[l_idx]++;

	return	STS$K_SUCCESS;
}



/*
 *   DESCRIPTION: SHOW LINES - the serial lines: settings, state, users.
 *
 *   INPUTS:
 *	a_ans:		An answer
 *	a_req, a_reqsz:	The request PDU (no arguments)
 *
 *   IMPLICIT INPUTS:
 *	g_serials, g_serials_nr, g_listeners, g_listeners_nr
 *
 *   RETURNS:
 *	STS$K_SUCCESS
 */
static int	s_ctl_show_lines (
		T2R$_CTL_ANS	*a_ans,
		void		*a_req,
		unsigned	a_reqsz
		)
{
int	l_sessions[T2R$K_MAX_SERIALS] = {0}, l_lsnrs;
uint16_t	l_state;
T2R$_SERIAL	*l_serial;

	t2r$net_sess_walk(s_ctl_line_count, l_sessions);

	for (int i = 0; i < g_serials_nr; i++)
		{
		l_serial = &g_serials[i];

		l_lsnrs = 0;

		for (int j = 0; j < g_listeners_nr; j++)
			l_lsnrs += (g_listeners[j].serial == l_serial);

		if ( l_serial->state == T2R$K_STATE_IDLE )
			l_state = T2R$K_CTL_STATE_CLOSED;			/* No listener has opened it */
		else	l_state = l_serial->nodev ? T2R$K_CTL_STATE_ABSENT : T2R$K_CTL_STATE_OPEN;

		s_ctl_rec(a_ans, T2R$K_CTL_REC_LINE);
		s_ctl_putl(a_ans, T2R$K_CTL_TAG_LINE, (uint32_t) i);
		s_ctl_putac(a_ans,T2R$K_CTL_TAG_DEVICE, &l_serial->devname);
		s_ctl_putl(a_ans, T2R$K_CTL_TAG_BAUD, (uint32_t) l_serial->baud);
		s_ctl_putw(a_ans, T2R$K_CTL_TAG_DATABITS, (uint16_t) l_serial->databits);
		s_ctl_putw(a_ans, T2R$K_CTL_TAG_PARITY, (uint16_t) l_serial->parity);
		s_ctl_putw(a_ans, T2R$K_CTL_TAG_STOPBITS, (uint16_t) l_serial->stopbits);
		s_ctl_putl(a_ans, T2R$K_CTL_TAG_IOTMO, (uint32_t) l_serial->anstmo_msec);
		s_ctl_putl(a_ans, T2R$K_CTL_TAG_LATEGD, (uint32_t) l_serial->lategd_msec);
		s_ctl_putw(a_ans, T2R$K_CTL_TAG_RS485, (uint16_t) !!(l_serial->flags & T2R$M_SERIAL_RS485));
		s_ctl_putw(a_ans, T2R$K_CTL_TAG_ADDTS, (uint16_t) !!(l_serial->flags & T2R$M_SERIAL_ADDTS));
		s_ctl_putw(a_ans, T2R$K_CTL_TAG_STATE, l_state);
		s_ctl_putl(a_ans, T2R$K_CTL_TAG_LISTENERS, (uint32_t) l_lsnrs);
		s_ctl_putl(a_ans, T2R$K_CTL_TAG_SESSIONS, (uint32_t) l_sessions[i]);
		}

	return	STS$K_SUCCESS;
}



/*
 *   DESCRIPTION: SHOW GATEWAY - the revision, the process, the uptime and the listeners.
 *
 *   INPUTS:
 *	a_ans:		An answer
 *	a_req, a_reqsz:	The request PDU (no arguments)
 *
 *   RETURNS:
 *	STS$K_SUCCESS
 */
static int	s_ctl_show_gw (
		T2R$_CTL_ANS	*a_ans,
		void		*a_req,
		unsigned	a_reqsz
		)
{
uint32_t	l_up = 0;

	for (int i = 0; i < g_listeners_nr; i++)
		l_up += (0 <= g_listeners[i].fd);

	s_ctl_rec(a_ans, T2R$K_CTL_REC_GATEWAY);
	s_ctl_putac(a_ans, T2R$K_CTL_TAG_IDENT, &g_t2r_ident);
	s_ctl_putac(a_ans, T2R$K_CTL_TAG_REV, &g_t2r_rev);
	s_ctl_putaz(a_ans, T2R$K_CTL_TAG_ARCH, __ARCH__NAME__);
	s_ctl_putl(a_ans, T2R$K_CTL_TAG_PID, (uint32_t) getpid());
	s_ctl_putq(a_ans, T2R$K_CTL_TAG_STARTED, (uint64_t) g_start_time);
	s_ctl_putq(a_ans, T2R$K_CTL_TAG_NOW, (uint64_t) time(NULL));
	s_ctl_putac(a_ans, T2R$K_CTL_TAG_SETTINGS, &g_settings);
	s_ctl_putac(a_ans, T2R$K_CTL_TAG_CONTROL, &s_ctl_path);
	s_ctl_putl(a_ans, T2R$K_CTL_TAG_LINES, (uint32_t) g_serials_nr);
	s_ctl_putl(a_ans, T2R$K_CTL_TAG_LISTENERS, (uint32_t) g_listeners_nr);
	s_ctl_putl(a_ans, T2R$K_CTL_TAG_UP, l_up);
	s_ctl_putl(a_ans, T2R$K_CTL_TAG_CONNECTIONS, (uint32_t) t2r$net_sess_count());

	s_ctl_put_listeners(a_ans);

	return	STS$K_SUCCESS;
}



/*
 * RESET CONNECTIONS: what is to be reset
 */
typedef struct	t2r_ctl_sel_t {
	int		all;							/* ALL				*/
	uint32_t	id;							/* A session id, 0 - not given	*/
	struct in_addr	addr;							/* A client address ...		*/
	int		port;							/* ... and its port, 0 - any	*/
	int		count;							/* Has been reset		*/
	T2R$_CTL_ANS	*ans;
} T2R$_CTL_SEL;



/*
 *   DESCRIPTION: A t2r$net_sess_walk() routine of RESET CONNECTIONS: shutdown() the socket of a matching
 *	session. Its thread wakes up and ends the session as on a client's hangup (the MODBUS one after
 *	the exchange in progress, if any); it closes the socket itself, after it has left the registry.
 *
 *   INPUTS:
 *	a_session:	A session (the registry lock is held)
 *	a_arg:		T2R$_CTL_SEL * - the selection
 *
 *   OUTPUTS:
 *	a_session:	.reset = 1
 *
 *   RETURNS:
 *	STS$K_SUCCESS - go on
 */
static int	s_ctl_reset_one (
		T2R$_SESSION	*a_session,
		void		*a_arg
		)
{
T2R$_CTL_SEL	*l_sel = a_arg;
int	l_rc;

	if ( a_session->reset )							/* Is leaving already */
		return	STS$K_SUCCESS;

	if ( !l_sel->all )
		{
		if ( l_sel->id && (l_sel->id != a_session->id) )
			return	STS$K_SUCCESS;

		if ( !l_sel->id && ((l_sel->addr.s_addr != a_session->sk.sin_addr.s_addr)
			|| (l_sel->port && (l_sel->port != ntohs(a_session->sk.sin_port)))) )
			return	STS$K_SUCCESS;
		}

	a_session->reset = 1;

	$PUTMSG_FAO(T2R$__CTLRESET, a_session->sd, &a_session->sk.sin_addr, ntohs(a_session->sk.sin_port), a_session->id);

	if ( (l_rc = shutdown(a_session->sd, SHUT_RDWR)) )
		$PUTMSG_FAO(T2R$__NETSYSWRN, a_session->sd, "shutdown()", l_rc, errno);

	s_ctl_rec(l_sel->ans, T2R$K_CTL_REC_RESET);
	s_ctl_putl(l_sel->ans, T2R$K_CTL_TAG_ID, a_session->id);
	s_ctl_put_addr(l_sel->ans, &a_session->sk);
	l_sel->count++;

	return	STS$K_SUCCESS;
}



/*
 *   DESCRIPTION: RESET CONNECTIONS - drop the TCP clients. The arguments: ALL, or ID, or ADDR with an
 *	optional PORT.
 *
 *   INPUTS:
 *	a_ans:		An answer
 *	a_req, a_reqsz:	The request PDU
 *
 *   RETURNS:
 *	STS$K_SUCCESS, STS$K_ERROR - no or bad selector, nothing matches
 */
static int	s_ctl_reset_conn (
		T2R$_CTL_ANS	*a_ans,
		void		*a_req,
		unsigned	a_reqsz
		)
{
T2R$_CTL_SEL	l_sel = {.ans = a_ans};
uint64_t	l_val = 0;
int	l_rc;
char	l_ip[INET_ADDRSTRLEN] = "?";

	if ( (1 & (l_rc = s_ctl_getnum(a_req, a_reqsz, T2R$K_CTL_TAG_ALL, &l_val))) && l_val )
		l_sel.all = 1;
	else if ( (l_rc == STS$K_ERROR) )
		return	s_ctl_fail(a_ans, "bad ALL argument");
	else if ( 1 & (l_rc = s_ctl_getnum(a_req, a_reqsz, T2R$K_CTL_TAG_ID, &l_val)) )
		{
		if ( !l_val || (l_val > UINT32_MAX) )
			return	s_ctl_fail(a_ans, "bad connection id %" PRIu64, l_val);

		l_sel.id = (uint32_t) l_val;
		}
	else if ( (l_rc == STS$K_ERROR) )
		return	s_ctl_fail(a_ans, "bad ID argument");
	else if ( 1 & (l_rc = s_ctl_getnum(a_req, a_reqsz, T2R$K_CTL_TAG_ADDR, &l_val)) )
		{
		if ( l_val > UINT32_MAX )
			return	s_ctl_fail(a_ans, "bad address");

		l_sel.addr.s_addr = htonl((uint32_t) l_val);

		if ( 1 & (l_rc = s_ctl_getnum(a_req, a_reqsz, T2R$K_CTL_TAG_PORT, &l_val)) )
			{
			if ( !$ISINRANGE(l_val, T2R$K_PORT_MIN, T2R$K_PORT_MAX) )
				return	s_ctl_fail(a_ans, "bad port %" PRIu64, l_val);

			l_sel.port = (int) l_val;
			}
		else if ( l_rc == STS$K_ERROR )
			return	s_ctl_fail(a_ans, "bad PORT argument");
		}
	else	return	s_ctl_fail(a_ans, "which connection? Give an id, an address, address:port or ALL");

	t2r$net_sess_walk(s_ctl_reset_one, &l_sel);

	if ( !l_sel.count )
		{
		if ( l_sel.id )
			return	s_ctl_fail(a_ans, "no connection matches <%" PRIu32 ">", l_sel.id);

		inet_ntop(AF_INET, &l_sel.addr, l_ip, sizeof(l_ip));

		return	l_sel.port ? s_ctl_fail(a_ans, "no connection matches <%s:%d>", l_ip, l_sel.port)
			: s_ctl_fail(a_ans, "no connection matches <%s>", l_ip);
		}

	s_ctl_putl(a_ans, T2R$K_CTL_TAG_COUNT, (uint32_t) l_sel.count);

	return	STS$K_SUCCESS;
}



/*
 *   DESCRIPTION: Check the settings file by a child run of the same program: "<image> /SETTINGS=<file>
 *	/CHECK" parses the settings exactly as a start does and exits with its status. The live tables
 *	of the gateway are not touched at all. The WARNING/ERROR/FATAL lines of the child are put into
 *	the answer as CHECK records: the operator sees why.
 *
 *   INPUTS:
 *	a_ans:		An answer
 *
 *   IMPLICIT INPUTS:
 *	g_settings
 *
 *   RETURNS:
 *	STS$K_SUCCESS - the settings are good, a failure status otherwise
 */
static int	s_ctl_check_settings (
		T2R$_CTL_ANS	*a_ans
		)
{
int	l_rc, l_pipe[2], l_status = -1, l_len = 0;
pid_t	l_pid;
char	l_settings[ASC$K_SZ + 16], l_out[8192], *l_line, *l_nl;
char	*l_argv[] = { (char *) "mbusgw-t2r", l_settings, (char *) "/check", NULL };
posix_spawn_file_actions_t	l_fa;
struct pollfd	l_pfd;

	snprintf(l_settings, sizeof(l_settings), "/settings=%.*s", $ASC(&g_settings));

	if ( pipe(l_pipe) )
		return	$PUTMSG_FAO(T2R$__CTLSYSWRN, "pipe()", -1, errno), s_ctl_fail(a_ans, "pipe() failed");

	/* posix_spawn(), not fork(): the gateway is multithreaded */
	posix_spawn_file_actions_init(&l_fa);
	posix_spawn_file_actions_addclose(&l_fa, l_pipe[0]);
	posix_spawn_file_actions_adddup2(&l_fa, l_pipe[1], STDOUT_FILENO);
	posix_spawn_file_actions_adddup2(&l_fa, l_pipe[1], STDERR_FILENO);

	l_rc = posix_spawn(&l_pid, t2r$self_exe(), &l_fa, NULL, l_argv, environ);

	posix_spawn_file_actions_destroy(&l_fa);
	close(l_pipe[1]);

	if ( l_rc )
		{
		close(l_pipe[0]);
		$PUTMSG_FAO(T2R$__CTLSYSWRN, "posix_spawn(/proc/self/exe)", l_rc, l_rc);
		return	s_ctl_fail(a_ans, "cannot run the settings check, error %d", l_rc);
		}

	/* Collect the output until EOF, at most T2R$K_CTL_TMO_MSEC between the portions */
	l_pfd.fd = l_pipe[0];
	l_pfd.events = POLLIN;

	while ( 0 < poll(&l_pfd, 1, T2R$K_CTL_TMO_MSEC) )
		{
		if ( 0 >= (l_rc = read(l_pipe[0], l_out + l_len, sizeof(l_out) - 1 - l_len)) )
			break;

		if ( (l_len += l_rc) >= (int) sizeof(l_out) - 1 )
			break;							/* Enough to tell the reason */
		}

	l_out[l_len] = '\0';
	close(l_pipe[0]);

	if ( 0 > waitpid(l_pid, &l_status, 0) )
		$PUTMSG_FAO(T2R$__CTLSYSWRN, "waitpid()", -1, errno);

	for (l_line = l_out; l_line && *l_line; l_line = l_nl)
		{
		if ( (l_nl = strchr(l_line, '\n')) )
			*(l_nl++) = '\0';

		if ( strstr(l_line, "-W-") || strstr(l_line, "-E-") || strstr(l_line, "-F-") )
			{
			s_ctl_rec(a_ans, T2R$K_CTL_REC_CHECK);
			s_ctl_putaz(a_ans, T2R$K_CTL_TAG_TEXT, l_line);
			}
		}

	if ( WIFEXITED(l_status) && (WEXITSTATUS(l_status) == EXIT_SUCCESS) )
		return	STS$K_SUCCESS;

	$PUTMSG_FAO(T2R$__CTLCHKFAIL, l_status);

	return	s_ctl_fail(a_ans, "the settings check has failed, the gateway goes on as it is");
}



/*
 *   DESCRIPTION: RESTART GATEWAY - check the settings, answer, then let main() restart the process
 *	(the same PID: systemd and procd see nothing, the listeners and the lines are opened anew).
 *
 *   INPUTS:
 *	a_ans:		An answer
 *	a_req, a_reqsz:	The request PDU (no arguments)
 *
 *   IMPLICIT OUTPUTS:
 *	a_ans->restart: the caller raises the flags after the answer
 *
 *   RETURNS:
 *	STS$K_SUCCESS, or the status of the settings check
 */
static int	s_ctl_restart_gw (
		T2R$_CTL_ANS	*a_ans,
		void		*a_req,
		unsigned	a_reqsz
		)
{
int	l_rc;

	if ( !(1 & (l_rc = s_ctl_check_settings(a_ans))) )
		return	l_rc;

	$PUTMSG_FAO(T2R$__CTLRESTART);

	a_ans->restart = 1;							/* The flags are raised after the answer */

	return	STS$K_SUCCESS;
}



/*
 *   DESCRIPTION: Does a device name given by the operator name this serial line: the whole <device>
 *	("/dev/ttyUSB1") or its last part ("ttyUSB1"). The last part is there for the DCL style command line of
 *	mbus-ctl, where a word starting with "/" is a qualifier.
 *
 *   INPUTS:
 *	a_devname:	The <device> of a line
 *	a_name:		The given name, not NUL-terminated
 *	a_len:		Its length
 *
 *   RETURNS:
 *	1 - yes, 0 - no
 */
static int	s_ctl_devmatch (
	const	ASC	*a_devname,
	const	void	*a_name,
		unsigned a_len
		)
{
unsigned	l_dlen = $ASCLEN(a_devname);
const char	*l_dev = $ASCPTR(a_devname);

	if ( (l_dlen == a_len) && !memcmp(l_dev, a_name, a_len) )
		return	1;

	return	(l_dlen > a_len) && (l_dev[l_dlen - a_len - 1] == '/') && !memcmp(l_dev + l_dlen - a_len, a_name, a_len)
		&& !memchr(a_name, '/', a_len);
}



/*
 *   DESCRIPTION: SEND BREAK - a BREAK to a serial line (t2r$tty_send_break()): for a console of a router
 *	or of a VAX behind a RAW listener, whose client cannot send it. The line: DEVICE (its name as in
 *	<serials> or the last part of it, s_ctl_devmatch()) or LINE (its number in SHOW LINES); BRKMSEC - the duration, T2R$K_BRK_MSEC_DEF if absent.
 *	The control thread waits for the BREAK: T2R$K_BRK_WAIT_MSEC at most.
 *
 *   INPUTS:
 *	a_ans:		An answer
 *	a_req, a_reqsz:	The request PDU
 *
 *   IMPLICIT INPUTS:
 *	g_serials, g_serials_nr
 *
 *   RETURNS:
 *	STS$K_SUCCESS (the answer has DEVICE, BRKMSEC and RELAY), STS$K_ERROR - see REASON
 */
static int	s_ctl_send_break (
		T2R$_CTL_ANS	*a_ans,
		void		*a_req,
		unsigned	a_reqsz
		)
{
int	l_rc, l_relay = 0, l_idx = -1;
unsigned	l_type = 0, l_len = 0;
void	*l_p = NULL;
uint64_t	l_val = 0, l_msec = T2R$K_BRK_MSEC_DEF;
T2R$_SERIAL	*l_serial;

	if ( 1 & __tlv$lookup(a_req, a_reqsz, NULL, T2R$K_CTL_TAG_DEVICE, &l_type, &l_p, &l_len) )
		{
		if ( (l_type != TAG$K_BBLOCK) || !l_len )
			return	s_ctl_fail(a_ans, "bad DEVICE argument");

		for (int i = 0; i < g_serials_nr; i++)
			{
			if ( !s_ctl_devmatch(&g_serials[i].devname, l_p, l_len) )
				continue;

			if ( 0 <= l_idx )
				return	s_ctl_fail(a_ans, "<%.*s> names more than one line, give the whole device or the line number",
					(int) $MIN(l_len, 128), (char *) l_p);
			l_idx = i;
			}

		if ( 0 > l_idx )
			return	s_ctl_fail(a_ans, "no serial line <%.*s>, see SHOW LINES", (int) $MIN(l_len, 128), (char *) l_p);
		}
	else if ( 1 & (l_rc = s_ctl_getnum(a_req, a_reqsz, T2R$K_CTL_TAG_LINE, &l_val)) )
		{
		if ( l_val >= (uint64_t) g_serials_nr )
			return	s_ctl_fail(a_ans, "no serial line %" PRIu64 ", see SHOW LINES", l_val);

		l_idx = (int) l_val;
		}
	else if ( l_rc == STS$K_ERROR )
		return	s_ctl_fail(a_ans, "bad LINE argument");
	else	return	s_ctl_fail(a_ans, "which line? Give a device or a line number");

	if ( !(1 & (l_rc = s_ctl_getnum(a_req, a_reqsz, T2R$K_CTL_TAG_BRKMSEC, &l_msec))) && (l_rc == STS$K_ERROR) )
		return	s_ctl_fail(a_ans, "bad BRKMSEC argument");

	if ( !$ISINRANGE(l_msec, T2R$K_BRK_MSEC_MIN, T2R$K_BRK_MSEC_MAX) )
		return	s_ctl_fail(a_ans, "duration %" PRIu64 " msec is out of %d..%d", l_msec, T2R$K_BRK_MSEC_MIN, T2R$K_BRK_MSEC_MAX);

	l_serial = &g_serials[l_idx];

	if ( l_serial->state == T2R$K_STATE_IDLE )
		return	s_ctl_fail(a_ans, "line <%.*s> is not used by any listener", $ASC(&l_serial->devname));

	l_rc = t2r$tty_send_break (l_serial, (int) l_msec, &l_relay);

	if ( l_rc == T2R$__BRKSENT )
		{
		s_ctl_putac(a_ans, T2R$K_CTL_TAG_DEVICE, &l_serial->devname);
		s_ctl_putl(a_ans, T2R$K_CTL_TAG_BRKMSEC, (uint32_t) (((l_msec + 99) / 100) * 100));
		s_ctl_putw(a_ans, T2R$K_CTL_TAG_RELAY, (uint16_t) l_relay);

		return	STS$K_SUCCESS;
		}

	if ( l_rc == STS$K_WARN )
		return	s_ctl_fail(a_ans, "a BREAK is being sent to <%.*s> already", $ASC(&l_serial->devname));

	if ( l_rc == T2R$__DEVABSENT )
		return	s_ctl_fail(a_ans, "device <%.*s> is absent", $ASC(&l_serial->devname));

	if ( l_rc == T2R$__DEVBUSY )
		return	s_ctl_fail(a_ans, "line <%.*s> is busy (a MODBUS exchange, a session which starts), try again", $ASC(&l_serial->devname));

	if ( l_rc == T2R$__BRKNODRAIN )
		return	s_ctl_fail(a_ans, "line <%.*s> has not sent its output (CTS off? an XOFF?), no BREAK", $ASC(&l_serial->devname));

	if ( l_rc == T2R$__BRKLATE )
		return	s_ctl_fail(a_ans, "the session of <%.*s> has taken the BREAK but not finished it, see the log of the gateway", $ASC(&l_serial->devname));

	if ( l_rc == T2R$__BRKTMO )
		return	s_ctl_fail(a_ans, "the session of <%.*s> has not taken the BREAK in time, try again", $ASC(&l_serial->devname));

	return	s_ctl_fail(a_ans, "the BREAK to <%.*s> has failed, status %d, see the log of the gateway", $ASC(&l_serial->devname), l_rc);
}



/*
 * The commands: a code of u_csr -> a routine
 */
typedef struct	t2r_ctl_cmd_t {
	uint32_t	code;							/* T2R$K_CTL_CMD_*			*/
	const char	*name;							/* For the trace			*/
	int		(*rtn) (T2R$_CTL_ANS *a_ans, void *a_req, unsigned a_reqsz);
} T2R$_CTL_CMD;

static const T2R$_CTL_CMD	s_ctl_cmds [] = {
	{ T2R$K_CTL_CMD_SHOW_GATEWAY,		"SHOW GATEWAY",		s_ctl_show_gw },
	{ T2R$K_CTL_CMD_SHOW_LINES,		"SHOW LINES",		s_ctl_show_lines },
	{ T2R$K_CTL_CMD_SHOW_CONNECTIONS,	"SHOW CONNECTIONS",	s_ctl_show_conn },
	{ T2R$K_CTL_CMD_RESET_CONNECTIONS,	"RESET CONNECTIONS",	s_ctl_reset_conn },
	{ T2R$K_CTL_CMD_RESTART_GATEWAY,	"RESTART GATEWAY",	s_ctl_restart_gw },
	{ T2R$K_CTL_CMD_SEND_BREAK,		"SEND BREAK",		s_ctl_send_break },
};



/*
 *   DESCRIPTION: Run one command, for any channel (TLV of mbus-ctl, JSON of MQTT): one at a time (the commands
 *	were written for the single control thread).
 *
 *   INPUTS:
 *	a_ans:		The answer (TLV or JSON)
 *	a_csr:		The command code, T2R$K_CTL_CMD_*
 *	a_req, a_reqsz:	The request PDU (its arguments)
 *
 *   OUTPUTS:
 *	a_name:		The name of the command, if not NULL ("?" - unknown)
 *
 *   RETURNS:
 *	The status of the command
 */
static int	s_ctl_exec (
		T2R$_CTL_ANS	*a_ans,
		unsigned	a_csr,
		void		*a_req,
		unsigned	a_reqsz,
	const	char		**a_name
		)
{
const T2R$_CTL_CMD *l_cmd = NULL;
int	l_rc;

	for (size_t i = 0; (i < $ARRSZ(s_ctl_cmds)) && !l_cmd; i++)
		l_cmd = (s_ctl_cmds[i].code == a_csr) ? &s_ctl_cmds[i] : NULL;

	if ( a_name )
		*a_name = l_cmd ? l_cmd->name : "?";

	if ( !l_cmd )
		return	s_ctl_fail(a_ans, "unknown command code %u", a_csr);

	$IFTRACE(g_trace, "Control request: %s, %u octets of arguments", l_cmd->name, a_reqsz - (unsigned) sizeof(AVPROTO_HDR));

	pthread_mutex_lock(&s_ctl_exec_lock);
	l_rc = l_cmd->rtn(a_ans, a_req, a_reqsz);
	pthread_mutex_unlock(&s_ctl_exec_lock);

	return	l_rc;
}



/*
 *   DESCRIPTION: The next "key":value of a flat JSON object: a string (\" \\ \/ \n \t \r unescaped in place),
 *	an integer, true/false/null. Nested objects and arrays are not taken.
 *
 *   INPUTS:
 *	a_pp:		The position in the text (anywhere before the key: '{', ',' and blanks are skipped)
 *	a_end:		The end of the text
 *
 *   OUTPUTS:
 *	a_pp:		After the value
 *	a_key, a_klen:	The key
 *	a_str, a_slen:	A string value (NULL - a number)
 *	a_num:		A number value (true - 1, false/null - 0)
 *
 *   RETURNS:
 *	STS$K_SUCCESS, STS$K_WARN - the end of the object, STS$K_ERROR - not the JSON this routine takes
 */
static int	s_ctl_jnext (
		char		**a_pp,
		char		*a_end,
		char		**a_key,
		size_t		*a_klen,
		char		**a_str,
		size_t		*a_slen,
		int64_t		*a_num
		)
{
char	*l_p = *a_pp, *l_q, *l_w;
int	l_neg = 0;

	while ( (l_p < a_end) && ((*l_p == ' ') || (*l_p == '\t') || (*l_p == '\r') || (*l_p == '\n') || (*l_p == ',') || (*l_p == '{')) )
		l_p++;

	if ( (l_p >= a_end) || (*l_p == '}') || !*l_p )
		return	*a_pp = l_p, STS$K_WARN;

	if ( *l_p != '"' )
		return	STS$K_ERROR;

	for (l_q = ++l_p; (l_q < a_end) && (*l_q != '"'); l_q++) ;

	if ( l_q >= a_end )
		return	STS$K_ERROR;

	*a_key = l_p;
	*a_klen = (size_t) (l_q - l_p);

	for (l_p = l_q + 1; (l_p < a_end) && ((*l_p == ' ') || (*l_p == '\t')); l_p++) ;

	if ( (l_p >= a_end) || (*l_p++ != ':') )
		return	STS$K_ERROR;

	for ( ; (l_p < a_end) && ((*l_p == ' ') || (*l_p == '\t')); l_p++) ;

	*a_str = NULL;
	*a_num = 0;

	if ( (l_p < a_end) && (*l_p == '"') )					/* A string: unescaped in place	*/
		{
		for (l_w = *a_str = ++l_p; (l_p < a_end) && (*l_p != '"'); )
			{
			if ( (*l_p == '\\') && ((l_p + 1) < a_end) )
				{
				l_p++;
				*l_w++ = (*l_p == 'n') ? '\n' : (*l_p == 't') ? '\t' : (*l_p == 'r') ? '\r' : *l_p;
				l_p++;
				}
			else	*l_w++ = *l_p++;
			}

		if ( l_p >= a_end )
			return	STS$K_ERROR;

		*a_slen = (size_t) (l_w - *a_str);
		*a_pp = l_p + 1;

		return	STS$K_SUCCESS;
		}

	if ( ((a_end - l_p) >= 4) && (!strncmp(l_p, "true", 4) || !strncmp(l_p, "null", 4)) )
		return	*a_num = (*l_p == 't'), *a_pp = l_p + 4, STS$K_SUCCESS;

	if ( ((a_end - l_p) >= 5) && !strncmp(l_p, "false", 5) )
		return	*a_pp = l_p + 5, STS$K_SUCCESS;

	if ( (l_p < a_end) && (*l_p == '-') )
		l_neg = 1, l_p++;

	if ( (l_p >= a_end) || (*l_p < '0') || (*l_p > '9') )
		return	STS$K_ERROR;

	for (int i = 0; (l_p < a_end) && (*l_p >= '0') && (*l_p <= '9'); l_p++, i++)
		{
		if ( i >= 18 )							/* int64_t: no overflow		*/
			return	STS$K_ERROR;

		*a_num = *a_num * 10 + (*l_p - '0');
		}

	*a_num = l_neg ? -*a_num : *a_num;
	*a_pp = l_p;

	return	STS$K_SUCCESS;
}



/*
 *   DESCRIPTION: The control channel in JSON (the MQTT channel, T2R-MQTT): a request object -> the same TLV request
 *	mbus-ctl sends -> the same command -> the answer object. A request:
 *
 *		{"cmd": "show connections", "req": "42", "id": 5}
 *
 *	"cmd" - a command by its name (SHOW GATEWAY, SHOW LINES, SHOW CONNECTIONS, RESET CONNECTIONS, RESTART
 *	GATEWAY, SEND BREAK; any case, "_" for a space), "req" - any text, given back as it is; the other keys are
 *	the tags of t2r_ctlproto.h by name (id, addr "a.b.c.d", port, all, line, device, brkmsec). The answer:
 *
 *		{"req": "42", "cmd": "SHOW CONNECTIONS", "sts": 1, "ok": true, "records": [{"rec": "connection", ...}],
 *		 "count": 2, "cut": true, "reason": "..."}
 *
 *	(count, cut, reason - when there are). RESTART GATEWAY is not done here: <a_restart> tells the caller to raise
 *	the flags when the answer is out.
 *
 *   INPUTS:
 *	a_req, a_reqlen:	The request text (is changed: the strings are unescaped in place)
 *
 *   OUTPUTS:
 *	a_ans, a_anslen:	The answer, NUL-terminated, malloc()-ed: the caller frees it
 *	a_restart:		1 - RESTART GATEWAY has been accepted
 *
 *   RETURNS:
 *	STS$K_SUCCESS - an answer is there (whatever the status of the command), STS$K_ERROR - no memory
 */
int	t2r$ctl_json (
		char		*a_req,
		size_t		a_reqlen,
		char		**a_ans,
		size_t		*a_anslen,
		int		*a_restart
		)
{
struct	{								/* The heap, not the stack (ESP32: the task of esp-mqtt) */
	union	{
		AVPROTO_PDU	pdu;
		uint8_t		raw[T2R$K_CTL_REQSZ];
		} req;
	T2R$_CTL_ANS	ans;
	} *l_wk;
char	*l_p = a_req, *l_end = a_req + a_reqlen, *l_key, *l_str, l_cmdname [64], l_reqid [64] = "", l_ip [16];
size_t	l_klen, l_slen, l_len;
int64_t	l_num;
int	l_rc = STS$K_SUCCESS, l_sts, l_csr = 0, l_n;
const T2R$_CTL_TAGDEF *l_def;
const char *l_name = "?";
uint16_t l_w;
uint32_t l_l;
uint64_t l_q;
struct in_addr	l_in;

	*a_restart = 0;
	*a_ans = NULL;

	if ( !(l_wk = calloc(1, sizeof(*l_wk))) )
		return	STS$K_ERROR;

	if ( !(l_wk->ans.json = malloc(T2R$K_CTL_JSONSZ)) || !(*a_ans = malloc(T2R$K_CTL_JSONANS)) )
		{
		free(l_wk->ans.json);
		free(l_wk);

		return	STS$K_ERROR;
		}

	l_wk->ans.json[0] = '\0';
	__tlv$hset(&l_wk->req.pdu, (const unsigned char *) T2R$K_CTL_MAGIC, 0, 0);

	/*
	 * The request: "cmd" -> the command code, "req" - kept, a known tag -> a TLV of the request
	 */
	while ( 1 & (l_sts = s_ctl_jnext(&l_p, l_end, &l_key, &l_klen, &l_str, &l_slen, &l_num)) )
		{
		if ( (l_klen == 3) && !strncasecmp(l_key, "req", 3) )
			{
			if ( l_str )
				{
				for (l_n = 0; (l_n < (int) l_slen) && (l_n < (int) sizeof(l_reqid) - 1); l_n++)	/* No quote, no	*/
					l_reqid[l_n] = ((l_str[l_n] == '"') || (l_str[l_n] == '\\')	/* escape: it goes	*/
						|| ((unsigned char) l_str[l_n] < 0x20)) ? '_' : l_str[l_n];	/* back as it is	*/
				l_reqid[l_n] = '\0';
				}
			else	snprintf(l_reqid, sizeof(l_reqid), "%" PRId64, l_num);

			continue;
			}

		if ( (l_klen == 3) && !strncasecmp(l_key, "cmd", 3) && l_str )
			{
			l_n = (int) $MIN(l_slen, sizeof(l_cmdname) - 1);

			for (int i = 0; i < l_n; i++)
				l_cmdname[i] = (l_str[i] == '_') ? ' ' : l_str[i];

			l_cmdname[l_n] = '\0';

			for (size_t i = 0; i < $ARRSZ(s_ctl_cmds); i++)
				if ( !strcasecmp(s_ctl_cmds[i].name, l_cmdname) )
					l_csr = (int) s_ctl_cmds[i].code;

			if ( !l_csr )
				l_rc = s_ctl_fail(&l_wk->ans, "unknown command <%s>", l_cmdname);

			continue;
			}

		if ( !(l_def = s_ctl_tagdef(0, l_key, l_klen)) )
			{
			l_rc = s_ctl_fail(&l_wk->ans, "unknown argument <%.*s>", (int) l_klen, l_key);
			continue;
			}

		if ( (l_def->tag == T2R$K_CTL_TAG_ADDR) && l_str )		/* "a.b.c.d" -> the number	*/
			{
			snprintf(l_ip, sizeof(l_ip), "%.*s", (int) $MIN(l_slen, sizeof(l_ip) - 1), l_str);

			if ( !inet_aton(l_ip, &l_in) )
				{
				l_rc = s_ctl_fail(&l_wk->ans, "bad address <%s>", l_ip);
				continue;
				}

			l_str = NULL;
			l_num = (int64_t) ntohl(l_in.s_addr);
			}

		if ( (l_def->type == TAG$K_BBLOCK) != (l_str != NULL) )
			{
			l_rc = s_ctl_fail(&l_wk->ans, "<%s> must be %s", l_def->name, l_str ? "a number" : "a string");
			continue;
			}

		if ( (l_def->type == TAG$K_WORD) ? ((l_num < 0) || (l_num > 0xFFFF))	/* Not cut to the field: refused	*/
			: (l_def->type == TAG$K_LONGWORD) ? ((l_num < 0) || (l_num > 0xFFFFFFFFLL)) : (l_num < 0) )
			{
			l_rc = s_ctl_fail(&l_wk->ans, "<%s> %" PRId64 " is out of range", l_def->name, l_num);
			continue;
			}

		if ( l_def->type == TAG$K_BBLOCK )
			l_sts = __tlv$put(&l_wk->req.pdu, sizeof(l_wk->req), l_def->tag, TAG$K_BBLOCK, l_str, (unsigned) l_slen);
		else if ( l_def->type == TAG$K_WORD )
			l_w = (uint16_t) l_num, l_sts = __tlv$put(&l_wk->req.pdu, sizeof(l_wk->req), l_def->tag, TAG$K_WORD, &l_w, sizeof(l_w));
		else if ( l_def->type == TAG$K_LONGWORD )
			l_l = (uint32_t) l_num, l_sts = __tlv$put(&l_wk->req.pdu, sizeof(l_wk->req), l_def->tag, TAG$K_LONGWORD, &l_l, sizeof(l_l));
		else	l_q = (uint64_t) l_num, l_sts = __tlv$put(&l_wk->req.pdu, sizeof(l_wk->req), l_def->tag, TAG$K_QWORD, &l_q, sizeof(l_q));

		if ( !(1 & l_sts) )
			l_rc = s_ctl_fail(&l_wk->ans, "the request is too long");
		}

	if ( l_sts == STS$K_ERROR )
		l_rc = s_ctl_fail(&l_wk->ans, "not a flat JSON object");
	else if ( (1 & l_rc) && !l_csr )
		l_rc = s_ctl_fail(&l_wk->ans, "no \"cmd\" in the request");

	if ( 1 & l_rc )
		{
		l_rc = s_ctl_exec(&l_wk->ans, (unsigned) l_csr, &l_wk->req.pdu, (unsigned) (sizeof(AVPROTO_HDR) + be32toh(l_wk->req.pdu.r_hdr.u_len)), &l_name);

		*a_restart = (1 & l_rc) && l_wk->ans.restart;			/* Of this answer only			*/
		}

	/*
	 * The answer object around the records, within T2R$K_CTL_JSONANS octets whatever the lengths are
	 */
	l_len = 0;
	s_ctl_jcat(*a_ans, T2R$K_CTL_JSONANS, &l_len, "{\"req\":\"%s\",\"cmd\":\"%s\",\"sts\":%d,\"ok\":%s,\"records\":[", l_reqid, l_name,
		l_rc, (1 & l_rc) ? "true" : "false");
	s_ctl_jcat(*a_ans, T2R$K_CTL_JSONANS, &l_len, "%.*s%s]", (int) l_wk->ans.jlen, l_wk->ans.json, l_wk->ans.jrecs ? "}" : "");

	if ( l_wk->ans.jcount )
		s_ctl_jcat(*a_ans, T2R$K_CTL_JSONANS, &l_len, ",\"count\":%" PRIu32, l_wk->ans.count);

	if ( l_wk->ans.cut )
		s_ctl_jcat(*a_ans, T2R$K_CTL_JSONANS, &l_len, ",\"cut\":true");

	if ( l_wk->ans.jreasonlen )
		{
		l_wk->ans.jlen = 0;						/* The reason through the escaping	*/
		l_wk->ans.cut = 0;
		s_ctl_jput(&l_wk->ans, l_wk->ans.jreason, l_wk->ans.jreasonlen, 1);
		s_ctl_jcat(*a_ans, T2R$K_CTL_JSONANS, &l_len, ",\"reason\":%s", l_wk->ans.jlen ? l_wk->ans.json : "\"?\"");
		}

	if ( (l_len + 2) > T2R$K_CTL_JSONANS )					/* Always closed: the room is kept	*/
		l_len = T2R$K_CTL_JSONANS - 2;

	(*a_ans)[l_len++] = '}';
	(*a_ans)[l_len] = '\0';

	*a_anslen = l_len;
	free(l_wk->ans.json);
	free(l_wk);

	return	STS$K_SUCCESS;
}



/*
 *   DESCRIPTION: Read exactly <a_len> octets from the client; a client which stays silent for
 *	T2R$K_CTL_TMO_MSEC is dropped.
 *
 *   INPUTS:
 *	a_sd:		A client socket
 *	a_len:		The octets to read
 *
 *   OUTPUTS:
 *	a_buf:		The data
 *
 *   RETURNS:
 *	STS$K_SUCCESS, STS$K_WARN - a timeout or the client has gone
 */
static int	s_ctl_recvn (
		int	a_sd,
		void	*a_buf,
		size_t	a_len
		)
{
ssize_t	l_got;
struct pollfd	l_pfd = {.fd = a_sd, .events = POLLIN};

	for (size_t l_off = 0; l_off < a_len; l_off += (size_t) l_got)
		{
		if ( 0 >= poll(&l_pfd, 1, T2R$K_CTL_TMO_MSEC) )
			return	STS$K_WARN;

		if ( 0 >= (l_got = recv(a_sd, (char *) a_buf + l_off, a_len - l_off, 0)) )
			return	STS$K_WARN;
		}

	return	STS$K_SUCCESS;
}



/*
 *   DESCRIPTION: Serve one client: read one request PDU (the header, then exactly u_len octets), run
 *	the command, send the answer PDU. A wrong magic or a too long PDU is not answered. The caller
 *	closes the connection.
 *
 *   INPUTS:
 *	a_sd:		A connected client socket
 *
 *   OUTPUTS:
 *	a_restart:	1 - RESTART GATEWAY has been accepted: the caller raises the flags (after the answer)
 *
 *   RETURNS:
 *	condition code
 */
static int	s_ctl_serve (
		int	a_sd,
		int	*a_restart
		)
{
union	{
	AVPROTO_PDU	pdu;
	uint8_t		raw[T2R$K_CTL_REQSZ];
	} l_req = {0};
unsigned	l_len = 0, l_csr = 0, l_seq = 0;
int	l_rc = STS$K_ERROR;
size_t	l_off, l_total;
ssize_t	l_sent;
T2R$_CTL_ANS	l_ans = {0};

	if ( !(1 & s_ctl_recvn(a_sd, &l_req.pdu.r_hdr, sizeof(AVPROTO_HDR))) )
		return	STS$K_WARN;

	if ( !(1 & __tlv$hget(&l_req.pdu, (const unsigned char *) T2R$K_CTL_MAGIC, &l_len, &l_csr, &l_seq)) )
		return	$IFTRACE(g_trace, "Control request: wrong magic, dropped"), STS$K_WARN;

	if ( l_len > (T2R$K_CTL_REQSZ - sizeof(AVPROTO_HDR)) )
		return	$IFTRACE(g_trace, "Control request: %u octets is too long, dropped", l_len), STS$K_WARN;

	if ( l_len && !(1 & s_ctl_recvn(a_sd, l_req.pdu.r_tlv, l_len)) )
		return	STS$K_WARN;

	/* The answer: the header now, the status into u_csr at the end */
	if ( !(l_ans.pdu = malloc(T2R$K_CTL_ANSSZ)) )
		return	$PUTMSG_FAO(T2R$__CTLSYSWRN, "malloc()", -1, errno), STS$K_WARN;

	__tlv$hset(l_ans.pdu, (const unsigned char *) T2R$K_CTL_MAGIC, 0, l_seq);

	l_rc = s_ctl_exec(&l_ans, l_csr, &l_req.pdu, (unsigned) (sizeof(AVPROTO_HDR) + l_len), NULL);
	*a_restart = (1 & l_rc) && l_ans.restart;				/* Of this answer: not of an MQTT one	*/

	if ( l_ans.cut )							/* The room for it is kept by s_ctl_rec() */
		{
		l_ans.cut = 0;
		s_ctl_putw(&l_ans, T2R$K_CTL_TAG_CUT, 1);
		}

	l_ans.pdu->r_hdr.u_csr = htobe32((uint32_t) l_rc);
	l_total = sizeof(AVPROTO_HDR) + be32toh(l_ans.pdu->r_hdr.u_len);

	for (l_off = 0; l_off < l_total; l_off += (size_t) l_sent)
		{
		if ( 0 >= (l_sent = send(a_sd, (char *) l_ans.pdu + l_off, l_total - l_off, MSG_NOSIGNAL)) )
			break;							/* The client has gone: not our problem */
		}

	free(l_ans.pdu);

	return	STS$K_SUCCESS;
}



/*
 *   DESCRIPTION: The control thread: accept the clients one by one and serve them, until <g_exit_flag>.
 *	After an accepted RESTART raise <g_restart_flag> and <g_exit_flag>: main() restarts the process.
 *
 *   INPUTS:
 *	a_arg:		Unused
 *
 *   IMPLICIT INPUTS:
 *	s_ctl_sd, g_exit_flag
 *
 *   IMPLICIT OUTPUTS:
 *	g_restart_flag, g_exit_flag
 *
 *   RETURNS:
 *	NULL
 */
static void *	s_ctl_thread (
		void	*a_arg
		)
{
int	l_restart;
int	l_rc, l_sd;
struct pollfd	l_pfd = {.fd = s_ctl_sd, .events = POLLIN};

	while ( !g_exit_flag )
		{
		if ( 0 > (l_rc = poll(&l_pfd, 1, T2R$K_CTL_POLL_MSEC)) )
			{
			if ( errno == EINTR )
				continue;

			$PUTMSG_FAO(T2R$__CTLSYSWRN, "poll()", l_rc, errno);
			break;
			}

		if ( !l_rc )
			continue;

		if ( 0 > (l_sd = accept(s_ctl_sd, NULL, NULL)) )
			{
			$PUTMSG_FAO(T2R$__CTLSYSWRN, "accept()", l_sd, errno);
			continue;
			}

		l_restart = 0;
		s_ctl_serve(l_sd, &l_restart);
		close(l_sd);

		if ( l_restart )
			{
			g_restart_flag = 1;
			g_exit_flag = 1;
			}
		}

	return	NULL;
}



/*
 *   DESCRIPTION: Open the control channel: an AF_UNIX socket at <a_path> with T2R$K_CTL_MODE rights,
 *	and start the control thread. A failure here never stops the gateway: it goes on without the
 *	control channel (CTLERR/CTLBUSY). A socket file left by a killed gateway is removed; a socket
 *	which answers belongs to another running gateway and is left alone.
 *
 *   INPUTS:
 *	a_path:		A path of the socket (ASC); NULL, empty or "NONE" - the channel is disabled
 *
 *   IMPLICIT OUTPUTS:
 *	s_ctl_sd, s_ctl_tid, s_ctl_path
 *
 *   RETURNS:
 *	STS$K_SUCCESS - is ready or disabled, STS$K_WARN - the gateway goes on without it
 */
int	t2r$ctl_start (
	const ASC	*a_path
		)
{
int	l_rc, l_sd;
struct sockaddr_un	l_sun = {.sun_family = AF_UNIX};
struct stat	l_st;
const  ASC l_none = {$ASCINI("NONE")};


	if ( !a_path || !__util$cmpasc_blind(a_path, &l_none) )		/* a_path == NULL or "NONE" ? */
		return	$PUTMSG_FAO(T2R$__CTLOFF), STS$K_SUCCESS;	/* Yes! Control is OFF */

	if ( $ASCLEN(a_path) >= sizeof(l_sun.sun_path) )
		return	$PUTMSG_FAO(T2R$__CTLERR, a_path, "strlen(path) >= sizeof(sun_path)", -1, ENAMETOOLONG), STS$K_WARN;

	memcpy(l_sun.sun_path, $ASCPTR(a_path), $ASCLEN(a_path));	/* l_sun is zeroed: the C string the calls want */

	if ( 0 > (l_sd = socket(AF_UNIX, SOCK_STREAM, 0)) )
		return	$PUTMSG_FAO(T2R$__CTLERR, a_path, "socket()", l_sd, errno), STS$K_WARN;

	/* Is there a file already? A live socket is another gateway's, a dead one is a leftover */
	if ( !lstat(l_sun.sun_path, &l_st) )
		{
		if ( !S_ISSOCK(l_st.st_mode) )
			return	close(l_sd), $PUTMSG_FAO(T2R$__CTLERR, a_path, "lstat(): not a socket", -1, ENOTSOCK), STS$K_WARN;

		if ( !connect(l_sd, (struct sockaddr *) &l_sun, sizeof(l_sun)) )
			return	close(l_sd), $PUTMSG_FAO(T2R$__CTLBUSY, a_path), STS$K_WARN;

		close(l_sd);

		if ( 0 > (l_sd = socket(AF_UNIX, SOCK_STREAM, 0)) )
			return	$PUTMSG_FAO(T2R$__CTLERR, a_path, "socket()", l_sd, errno), STS$K_WARN;

		if ( unlink(l_sun.sun_path) )
			return	close(l_sd), $PUTMSG_FAO(T2R$__CTLERR, a_path, "unlink()", -1, errno), STS$K_WARN;
		}

	if ( (l_rc = bind(l_sd, (struct sockaddr *) &l_sun, sizeof(l_sun))) )
		return	close(l_sd), $PUTMSG_FAO(T2R$__CTLERR, a_path, "bind()", l_rc, errno), STS$K_WARN;

	/* The socket is created by the umask rights: set ours before anybody is let in by listen() */
	if ( (l_rc = chmod(l_sun.sun_path, T2R$K_CTL_MODE)) )
		{
		$PUTMSG_FAO(T2R$__CTLERR, a_path, "chmod()", l_rc, errno);
		return	close(l_sd), unlink(l_sun.sun_path), STS$K_WARN;
		}

	if ( (l_rc = listen(l_sd, 4)) )
		{
		$PUTMSG_FAO(T2R$__CTLERR, a_path, "listen()", l_rc, errno);
		return	close(l_sd), unlink(l_sun.sun_path), STS$K_WARN;
		}


	s_ctl_sd = l_sd;
	s_ctl_path.len = $ASCLEN(a_path);
	memcpy(s_ctl_path.sts, l_sun.sun_path, (size_t) s_ctl_path.len + 1);		/* With its NUL, for unlink() at the stop */


	if ( (l_rc = pthread_create(&s_ctl_tid, NULL, s_ctl_thread, NULL)) )
		{
		$PUTMSG_FAO(T2R$__CTLERR, a_path, "pthread_create()", l_rc, l_rc);
		close(s_ctl_sd);
		s_ctl_sd = -1;
		return	unlink(l_sun.sun_path), STS$K_WARN;
		}

	return	$PUTMSG_FAO(T2R$__CTLREADY, a_path), STS$K_SUCCESS;
}



/*
 *   DESCRIPTION: Close the control channel: wait the control thread (it sees <g_exit_flag> in at most
 *	T2R$K_CTL_POLL_MSEC + T2R$K_CTL_TMO_MSEC), close and remove the socket.
 *
 *   IMPLICIT INPUTS:
 *	s_ctl_sd, s_ctl_tid, s_ctl_path, g_exit_flag (must be set by the caller)
 *
 *   RETURNS:
 *	STS$K_SUCCESS
 */
int	t2r$ctl_stop (void)
{
	if ( 0 > s_ctl_sd )
		return	STS$K_SUCCESS;

	pthread_join(s_ctl_tid, NULL);

	close(s_ctl_sd);
	s_ctl_sd = -1;

	unlink($ASCPTR(&s_ctl_path));

	return	STS$K_SUCCESS;
}
