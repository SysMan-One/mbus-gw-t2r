/*
**++
**  FACILITY: A yet another TCP to RTU gateway for MODBUS - tests
**
**  MODULE: t2r_parse_test.c
**
**  ABSTRACT: The differential test of the parse of <chars> and <bind> (T2R-MAIN V.01-04ECO08): the old code
**	(sscanf(), strtol(), atoi(), inet_pton() - copied below verbatim from V.01-04ECO07, renamed *_old) against
**	the new one ($SCAN_FAO of StarLet 1.9.1), which is the module itself: t2r_main.c is included here, its
**	main() renamed, so the static routines are reached as they are.
**
**	(a) legitimate values: both must give the same status and the same results;
**	(b) hostile values: the new code must refuse them; those the old code took are listed (intended);
**	(c) random strings over the alphabet of the values: the new code never takes what the old one refused
**	    and never gives other values than the old one.
**
**	Each value goes through __util$collapse() first, as s_cfg_collapsed() does with a setting.
**
**  SPDX-License-Identifier: Apache-2.0
**
**  MODIFICATION HISTORY:
**
**	29-NOV-2026	CLD	Initial revision.
**	30-DEC-2026	CLD	macOS: the old code's inet_pton() is glibc's (an octet with a leading zero refused).
**--
*/

#define	main	s_t2r_main_unused
#include	"../src/t2r_main.c"
#undef	main

/*
 * The reference of the old code is glibc's inet_pton(): it refuses an octet with a leading zero (01.2.3.4), macOS's
 * takes it as decimal - there the octet is refused here first, as glibc does.
 */
static int	s_pton4 (const char *a_src, void *a_dst)
{
#ifdef	__APPLE__
	for ( const char *l_p = a_src; *l_p; l_p++ )
		if ( (*l_p == '0') && ((l_p == a_src) || (l_p[-1] == '.')) && (l_p[1] >= '0') && (l_p[1] <= '9') )
			return	0;
#endif
	return	inet_pton(AF_INET, a_src, a_dst);
}

/* ---------------------------------------- The old code, verbatim ---------------------------------------- */

static int	s_chars_parse_old (
	const	char	*a_chars,
		int	*a_speed,
		int	*a_databits,
		char	*a_parity,
		int	*a_stopbits,
		char	*a_why,
		size_t	a_whysz
			)
{
	if ( 4 != sscanf(a_chars, "%d,%d,%c,%d", a_speed, a_databits, a_parity, a_stopbits) )
		return	snprintf(a_why, a_whysz, "<%s> is ill-formed, \"speed, data bits, parity, stop bits\" expected, e.g. \"19200, 8, E, 1\"",
				a_chars), STS$K_ERROR;

	if ( !$ISINRANGE(*a_speed, T2R$K_BAUD_MIN, T2R$K_BAUD_MAX) )
		return	snprintf(a_why, a_whysz, "speed %d is out of range %d..%d", *a_speed, T2R$K_BAUD_MIN, T2R$K_BAUD_MAX), STS$K_ERROR;

	if ( !t2r$tty_speed_ok(*a_speed) )					/* 19201: the tty has no such line rate */
		return	snprintf(a_why, a_whysz, "speed %d is not a line rate of the serial driver (1200, 9600, 19200, 115200 ...)", *a_speed),
				STS$K_ERROR;

	if ( !$ISINRANGE(*a_databits, T2R$K_DATABITS_MIN, T2R$K_DATABITS_MAX) )
		return	snprintf(a_why, a_whysz, "data bits %d is out of range %d..%d", *a_databits, T2R$K_DATABITS_MIN, T2R$K_DATABITS_MAX),
				STS$K_ERROR;

	if ( !$ISINRANGE(*a_stopbits, T2R$K_STOPBITS_MIN, T2R$K_STOPBITS_MAX) )
		return	snprintf(a_why, a_whysz, "stop bits %d is out of range %d..%d", *a_stopbits, T2R$K_STOPBITS_MIN, T2R$K_STOPBITS_MAX),
				STS$K_ERROR;

	switch ( *a_parity = (char) toupper (*a_parity) )
		{
		case	'N':
		case	'E':
		case	'O':
			return	STS$K_SUCCESS;
		}

	return	snprintf(a_why, a_whysz, "parity '%c' is unknown, allowed: N, E, O", *a_parity), STS$K_ERROR;
}


static int	s_chars_lenient_old (
	const	char	*a_chars,
		int	*a_speed,
		int	*a_databits,
		char	*a_parity,
		int	*a_stopbits,
		char	*a_why,
		size_t	a_whysz
			)
{
static const char *s_part[4] = { "speed", "data bits", "parity", "stop bits" };
char	l_f[4][32], *l_end;
const char *l_p = a_chars, *l_c;
size_t	l_len, l_wlen = 0;
long	l_v;
int	l_ok[4] = { 0 }, l_n;

	for ( l_n = 0; (l_n < 4) && *l_p; l_n++ )
		{
		l_len = (l_c = strchr(l_p, ',')) ? (size_t) (l_c - l_p) : strlen(l_p);

		if ( l_len >= sizeof(l_f[0]) )
			l_len = 0;						/* Too long for a part: not usable	*/

		memcpy(l_f[l_n], l_p, l_len);
		l_f[l_n][l_len] = '\0';
		l_p = l_c ? l_c + 1 : l_p + strlen(l_p);
		}

	for ( int i = l_n; i < 4; i++ )
		l_f[i][0] = '\0';

	*a_speed = T2R$K_BAUD_DEF;
	*a_databits = T2R$K_DATABITS_DEF;
	*a_parity = T2R$K_PARITY_DEF;
	*a_stopbits = T2R$K_STOPBITS_DEF;

	l_v = strtol(l_f[0], &l_end, 10);
	if ( (l_ok[0] = (*l_f[0] && !*l_end && $ISINRANGE(l_v, T2R$K_BAUD_MIN, T2R$K_BAUD_MAX) && t2r$tty_speed_ok((int) l_v))) )
		*a_speed = (int) l_v;

	l_v = strtol(l_f[1], &l_end, 10);
	if ( (l_ok[1] = (*l_f[1] && !*l_end && $ISINRANGE(l_v, T2R$K_DATABITS_MIN, T2R$K_DATABITS_MAX))) )
		*a_databits = (int) l_v;

	if ( (l_ok[2] = (l_f[2][0] && !l_f[2][1] && strchr("NEO", toupper((unsigned char) l_f[2][0])))) )
		*a_parity = (char) toupper((unsigned char) l_f[2][0]);

	l_v = strtol(l_f[3], &l_end, 10);
	if ( (l_ok[3] = (*l_f[3] && !*l_end && $ISINRANGE(l_v, T2R$K_STOPBITS_MIN, T2R$K_STOPBITS_MAX))) )
		*a_stopbits = (int) l_v;

	a_why[0] = '\0';

	for ( int i = 0; i < 4; i++ )
		if ( !l_ok[i] && (l_wlen < a_whysz) )
			l_wlen += (size_t) snprintf(a_why + l_wlen, a_whysz - l_wlen, "%s%s", l_wlen ? ", " : "", s_part[i]);

	if ( !a_why[0] )							/* Each part is good, the whole is not (s_chars_parse()) */
		snprintf(a_why, a_whysz, "the form of it");

	return	STS$K_SUCCESS;
}


static int	s_bind_parse_old (
	const	char		*a_bind,
	struct	sockaddr_in	*a_sk,
		char		*a_why,
		size_t		a_whysz
			)
{
char	l_proto[16], l_laddr[32], l_port[8];
int	l_port_nr, l_rc;

	if ( 3 != sscanf(a_bind, "%15[TCPUDPtcpudp]:%31[0-9.]:%7[0-9]", l_proto, l_laddr, l_port) )
		return	snprintf(a_why, a_whysz, "<%s> is ill-formed, \"TCP:<address>:<port>\" expected, e.g. \"TCP:0.0.0.0:502\"", a_bind),
				STS$K_ERROR;

	if ( toupper(*l_proto) == 'U' )						/* listen()/accept() on SOCK_DGRAM does not work */
		return	snprintf(a_why, a_whysz, "UDP is not implemented, use TCP"), STS$K_ERROR;

	if ( toupper(*l_proto) != 'T' )
		return	snprintf(a_why, a_whysz, "<%s> is ill-formed, \"TCP:<address>:<port>\" expected", a_bind), STS$K_ERROR;

	if ( !$ISINRANGE((l_port_nr = atoi(l_port)), T2R$K_PORT_MIN, T2R$K_PORT_MAX) )
		return	snprintf(a_why, a_whysz, "port %d is out of range %d..%d", l_port_nr, T2R$K_PORT_MIN, T2R$K_PORT_MAX), STS$K_ERROR;

	memset(a_sk, 0, sizeof(*a_sk));
	a_sk->sin_family = AF_INET;
	a_sk->sin_port = htons ((uint16_t) l_port_nr);

	if ( 1 != (l_rc = s_pton4(l_laddr, &a_sk->sin_addr)) )
		return	snprintf(a_why, a_whysz, "<%s> is not an IPv4 address (inet_pton()->%d, errno: %d)", l_laddr, l_rc, errno),
				STS$K_ERROR;

	return	STS$K_SUCCESS;
}


/* ---------------------------------------- The test ---------------------------------------- */

static int	s_fail, s_checks, s_intended;

#define	CHECK(cond, ...)	do { s_checks++; if ( !(cond) ) { s_fail++; printf("FAIL  "); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* A value as s_cfg_collapsed() gives it: the blanks dropped, a buffer of the size of the gateway's */
static void	s_collapse (const char *a_raw, size_t a_rawlen, char *a_buf, size_t a_bufsz)
{
	if ( a_rawlen >= a_bufsz )
		a_rawlen = a_bufsz - 1;

	memcpy(a_buf, a_raw, a_rawlen);
	a_buf[a_rawlen] = '\0';
	__util$collapse(a_buf, (int) a_rawlen);
}

/*
 * The record of a diagnostic of yaLIBCFG (1.5.1): CFG$ERR.text is 160 octets (src/cfg_int.h), it holds the path of the
 * setting, ": ", the reason given by the check routine and, for a CFG$M_FALLBACK setting such as <chars>, the suffix
 * " - the default is taken" (src/cfg_schema.c, s_diag()). A longer text is cut from the END: the first 160 - 23 - 3
 * octets, "...", the suffix. So a refusal of the new code must:
 *	- fit whole with the shipped settings file: device "/dev/ttyUSB0"; <bind> with the 128th listener;
 *	- keep what is wrong (the text before "; ", the hint is after it) with the longest realistic <device>: the
 *	  /dev/serial/by-path/ name the User Guide recommends (59 characters).
 */
#define	T2R$K_CFGREC		160
#define	T2R$K_PATH_CHARS	"serials.[device=\"/dev/ttyUSB0\"].chars"
#define	T2R$K_PATH_BYPATH	"serials.[device=\"/dev/serial/by-path/platform-xhci-hcd.0-usb-0:1.1:1.0-port0\"].chars"
#define	T2R$K_PATH_BIND		"listeners.[127].bind"
#define	T2R$K_SFX_SOFT		" - the default is taken"

static size_t	s_maxchars, s_maxbind, s_maxhead;			/* The longest record, reason head seen	*/

static int	s_fits (const char *a_path, const char *a_why, int a_soft, size_t *a_max)
{
size_t	l_len = strlen(a_path) + 2 + strlen(a_why) + (a_soft ? strlen(T2R$K_SFX_SOFT) : 0);

	if ( l_len > *a_max )
		*a_max = l_len;

	return	l_len <= T2R$K_CFGREC;
}

/* What s_diag() of yaLIBCFG keeps of a soft diagnostic, then: is the head of the reason (up to "; ") all in it? */
static int	s_head_kept (const char *a_path, const char *a_why)
{
char	l_rec[512];
const char *l_semi = strstr(a_why, "; ");
size_t	l_head = l_semi ? (size_t) (l_semi - a_why) : strlen(a_why),
	l_len = (size_t) snprintf(l_rec, sizeof(l_rec), "%s: %s", a_path, a_why),
	l_max = T2R$K_CFGREC - strlen(T2R$K_SFX_SOFT);

	if ( l_head > s_maxhead )
		s_maxhead = l_head;

	if ( l_len > l_max )
		l_len = l_max - 3;						/* "..." follows, then the suffix	*/

	return	l_len >= strlen(a_path) + 2 + l_head;
}

typedef struct chars_res_t {
	int	sts, speed, databits, stopbits;
	char	parity;
	char	why[256];
} CHARS$RES;

static void	s_chars_run (int a_new, const char *a_val, CHARS$RES *a_res)
{
	memset(a_res, 0, sizeof(*a_res));
	a_res->speed = a_res->databits = a_res->stopbits = -77;
	a_res->parity = '?';
	if ( a_new )
		{
		a_res->sts = 1 & s_chars_parse(a_val, NULL, 0, &a_res->speed, &a_res->databits, &a_res->parity, &a_res->stopbits,
			a_res->why, sizeof(a_res->why));

		/* Every refusal of the new code fits the record of yaLIBCFG whole */
		if ( !a_res->sts )
			{
			CHECK( s_fits(T2R$K_PATH_CHARS, a_res->why, 1, &s_maxchars), "chars <%s>: the reason <%s> does not fit the record", a_val, a_res->why);
			CHECK( s_head_kept(T2R$K_PATH_BYPATH, a_res->why), "chars <%s>: the head of <%s> is cut with a by-path device", a_val, a_res->why);
			}
		}
	else	a_res->sts = 1 & s_chars_parse_old (a_val, &a_res->speed, &a_res->databits, &a_res->parity,
			&a_res->stopbits, a_res->why, sizeof(a_res->why));
}

static void	s_lenient_run (int a_new, const char *a_val, CHARS$RES *a_res)
{
	memset(a_res, 0, sizeof(*a_res));
	a_res->sts = 1 & (a_new ? s_chars_lenient : s_chars_lenient_old) (a_val, &a_res->speed, &a_res->databits, &a_res->parity,
		&a_res->stopbits, a_res->why, sizeof(a_res->why));
}

static int	s_chars_same (const CHARS$RES *a, const CHARS$RES *b)
{
	if ( a->sts != b->sts )
		return	0;

	return	!a->sts || ((a->speed == b->speed) && (a->databits == b->databits) && (a->stopbits == b->stopbits) && (a->parity == b->parity));
}

static int	s_lenient_same (const CHARS$RES *a, const CHARS$RES *b)
{
	return	(a->sts == b->sts) && (a->speed == b->speed) && (a->databits == b->databits) && (a->stopbits == b->stopbits)
		&& (a->parity == b->parity) && !strcmp(a->why, b->why);
}

typedef struct bind_res_t {
	int	sts;
	struct sockaddr_in sk;
	char	why[256];
} BIND$RES;

static void	s_bind_run (int a_new, const char *a_val, BIND$RES *a_res)
{
	memset(a_res, 0, sizeof(*a_res));
	if ( a_new )
		{
		a_res->sts = 1 & s_bind_parse(a_val, NULL, 0, &a_res->sk, a_res->why, sizeof(a_res->why));

		if ( !a_res->sts )
			CHECK( s_fits(T2R$K_PATH_BIND, a_res->why, 0, &s_maxbind), "bind <%s>: the reason <%s> does not fit the record", a_val, a_res->why);
		}
	else	a_res->sts = 1 & s_bind_parse_old(a_val, &a_res->sk, a_res->why, sizeof(a_res->why));
}

static int	s_bind_same (const BIND$RES *a, const BIND$RES *b)
{
	if ( a->sts != b->sts )
		return	0;

	return	!a->sts || !memcmp(&a->sk, &b->sk, sizeof(a->sk));
}


/*
 * <chars>: the samples of the shipped settings file and the User Guides, the line rates of the build,
 * the edges of every part, leading zeros, blanks/tabs/CR/LF (dropped by the collapse), the case of the parity,
 * and values of the right form the range checks refuse (both must refuse them the same way)
 */
static const char *s_chars_legit [] = {
	"19200, 8, E, 1", "9600, 8, N, 1", "115200, 8, N, 1", "19200,8,E,1", "1200,7,O,2", "4800, 8, N, 2",
	"38400,8,e,1", "57600,8,n,1", "230400,8,O,1", "460800,8,N,1", "921600,8,N,1", "50,5,N,1", "4000000,8,N,1",
	"300,7,E,1", "2400,8,o,2", "\t9600,\t8,\tN,\t1", "9600, 8, N, 1\r\n", "9600, 8, N, 1\n", " 9600 , 8 , N , 1 ",
	"09600,08,N,01", "0000009600,8,N,1", "19200,8,E,1\r",
	/* the right form, refused by a range check or the line rates */
	"19201,8,N,1", "49,8,N,1", "4000001,8,N,1", "9600,4,N,1", "9600,9,N,1", "9600,8,N,0", "9600,8,N,3",
	"9600,8,X,1", "9600,8,M,1", "9600,8,S,1", "0,8,N,1", "9600,0,N,1", "9600,8,N,4294967295", "4294967295,8,N,1",
	"9600,8,,,1", "9600,8,1,1",
	NULL
};

/* <chars> the new code must refuse */
static const char *s_chars_hostile [] = {
	"", "9600", "9600,8", "9600,8,N", "9600,8,N,", ",8,N,1", "9600,,N,1", "9600,8,,1", "9600,8,NN,1",
	"+9600,8,N,1", "-9600,8,N,1", "9600,+8,N,1", "9600,8,N,+1", "9600,8,N,-1", "0x2580,8,N,1", "9600,0x8,N,1",
	"9600,8,N,1x", "9600,8,N,1,", "9600,8,N,1,0", "9600,8,N,1#comment", "9600;8;N;1", "9600.8.N.1", "9600:8:N:1",
	"96OO,8,N,1", "9600,8,N,1.5", "9600.0,8,N,1", "4294967296,8,N,1", "9600,4294967304,N,1", "9600,8,N,4294967297",
	"99999999999999999999,8,N,1", "18446744073709551617,8,N,1", "9600,8,N,1\x01", "9600,8,\xc3\xa9,1",
	"1e4,8,N,1", "9600,8,N,1,9600,8,N,1",
	"123456789012345678901234567890123456789012345678901234567890123",
	NULL
};

/* <bind>: the shipped samples, the edges of the address and the port, leading zeros of the port, the case */
static const char *s_bind_legit [] = {
	"TCP:0.0.0.0:502", "TCP:127.0.0.1:502", "TCP:192.168.1.10:1502", "tcp:0.0.0.0:502", "Tcp:10.0.0.1:5020",
	"TCP : 0.0.0.0 : 502", "\tTCP:0.0.0.0:502\r\n", "TCP:255.255.255.255:65535", "TCP:0.0.0.0:1", "TCP:1.2.3.4:0502",
	"TCP:1.2.3.4:0000502", "TCP:0.0.0.0:00001",
	/* the right form, refused by a range check or as UDP */
	"TCP:0.0.0.0:0", "TCP:0.0.0.0:65536", "TCP:0.0.0.0:9999999", "UDP:0.0.0.0:502", "udp:0.0.0.0:502",
	"TCP:256.0.0.1:502", "TCP:1.2.3:502", "TCP:1.2.3.4.5:502", "TCP:01.2.3.4:502", "TCP:1.2.3.04:502", "TCP:...:502",
	NULL
};

/* <bind> the new code must refuse */
static const char *s_bind_hostile [] = {
	"", "TCP", "TCP:", "TCP:0.0.0.0", "TCP:0.0.0.0:", "TCP::502", "0.0.0.0:502", "TCP:0.0.0.0:502x", "TCP:0.0.0.0:502:1",
	"TCP:0.0.0.0:+502", "TCP:0.0.0.0:-502", "TCP:0.0.0.0:0x1f6", "T:0.0.0.0:502", "TC:0.0.0.0:502", "TPC:0.0.0.0:502",
	"TCPTCP:0.0.0.0:502", "TTCP:0.0.0.0:502", "TCPU:0.0.0.0:502", "TCP:0.0.0.0:50200000", "TCP:0.0.0.0:0000000",
	"TCP:0.0.0.0:0000000000000000000000000000000000000000000000065536",
	"TCP:0.0.0.0:99999999999999999999", "TCP:0.0.0.0:4295033358", "TCP;0.0.0.0;502", "TCP:0.0.0.0/24:502",
	"TCP:localhost:502", "TCP:[::1]:502", "TCP:0.0.0.0:502#x", "TCP:0.0.0.0:5\x01" "02",
	"TCP:1111111111111111111111111111111.1.1.1:502",
	NULL
};


static void	s_test_chars (void)
{
CHARS$RES	l_o, l_n;
char	l_buf[64];

	for (int i = 0; s_chars_legit[i]; i++)
		{
		s_collapse(s_chars_legit[i], strlen(s_chars_legit[i]), l_buf, sizeof(l_buf));
		s_chars_run(0, l_buf, &l_o);
		s_chars_run(1, l_buf, &l_n);
		CHECK( s_chars_same(&l_o, &l_n), "chars legit <%s>: old %d %d,%d,%c,%d / new %d %d,%d,%c,%d (%s)", l_buf,
			l_o.sts, l_o.speed, l_o.databits, l_o.parity, l_o.stopbits, l_n.sts, l_n.speed, l_n.databits, l_n.parity, l_n.stopbits, l_n.why);

		s_lenient_run(0, l_buf, &l_o);
		s_lenient_run(1, l_buf, &l_n);
		CHECK( s_lenient_same(&l_o, &l_n), "lenient legit <%s>: old <%s> / new <%s>", l_buf, l_o.why, l_n.why);
		}

	for (int i = 0; s_chars_hostile[i]; i++)
		{
		s_collapse(s_chars_hostile[i], strlen(s_chars_hostile[i]), l_buf, sizeof(l_buf));
		s_chars_run(0, l_buf, &l_o);
		s_chars_run(1, l_buf, &l_n);
		CHECK( !l_n.sts, "chars hostile <%s> is taken by the new code", l_buf );

		if ( l_o.sts && !l_n.sts )
			s_intended++, printf("INTENDED  chars <%s>: old took %d,%d,%c,%d, new: %s\n", l_buf, l_o.speed, l_o.databits, l_o.parity,
				l_o.stopbits, l_n.why);

		/* The lenient one: the new never takes a part the old one refused, never another value */
		s_lenient_run(0, l_buf, &l_o);
		s_lenient_run(1, l_buf, &l_n);
		CHECK( (l_n.speed == T2R$K_BAUD_DEF) || (l_n.speed == l_o.speed), "lenient hostile <%s>: speed %d / old %d", l_buf, l_n.speed, l_o.speed);
		CHECK( (l_n.databits == T2R$K_DATABITS_DEF) || (l_n.databits == l_o.databits), "lenient hostile <%s>: data bits", l_buf);
		CHECK( (l_n.stopbits == T2R$K_STOPBITS_DEF) || (l_n.stopbits == l_o.stopbits), "lenient hostile <%s>: stop bits", l_buf);
		CHECK( l_n.parity == l_o.parity, "lenient hostile <%s>: parity", l_buf);

		if ( strcmp(l_o.why, l_n.why) )
			s_intended++, printf("INTENDED  lenient <%s>: old took (%s) - %d,%d,%c,%d, new (%s) - %d,%d,%c,%d\n", l_buf, l_o.why,
				l_o.speed, l_o.databits, l_o.parity, l_o.stopbits, l_n.why, l_n.speed, l_n.databits, l_n.parity, l_n.stopbits);
		}

	/* s_chars_num(): the output is not changed on a failure - FAO$K_TRAIL after a good number included */
	{
	static const char *s_bad [] = { "8x", "9", "", "+8", "4294967296", "8 ", NULL };
	uint32_t l_v;

	for (int i = 0; s_bad[i]; i++)
		{
		l_v = 12345;
		CHECK( !(1 & s_chars_num(s_bad[i], T2R$K_DATABITS_MIN, T2R$K_DATABITS_MAX, &l_v)) && (l_v == 12345),
			"s_chars_num(<%s>) refused, the output untouched (%u)", s_bad[i], l_v);
		}

	CHECK( (1 & s_chars_num("08", T2R$K_DATABITS_MIN, T2R$K_DATABITS_MAX, &l_v)) && (l_v == 8), "s_chars_num(<08>) = 8");
	}

	/* s_bind_parse(): the address is not changed on a refusal (the old code had set the family and the port already) */
	{
	struct sockaddr_in l_sk;
	char	l_why[256];
	static const char *s_bad [] = { "TCP:1.2.3.4:502x", "TCP:1.2.3.4:0", "TCP:1.2.3.4", "UDP:1.2.3.4:502", NULL };

	for (int i = 0; s_bad[i]; i++)
		{
		memset(&l_sk, 0xA5, sizeof(l_sk));
		CHECK( !(1 & s_bind_parse(s_bad[i], NULL, 0, &l_sk, l_why, sizeof(l_why))) && (((uint8_t *) &l_sk)[0] == 0xA5)
			&& (((uint8_t *) &l_sk)[sizeof(l_sk) - 1] == 0xA5), "s_bind_parse(<%s>) refused, the address untouched", s_bad[i]);
		}
	}

	/* The column is of the value as written: the blanks the collapse drops are counted */
	{
	static const struct { const char *raw; unsigned col; } s_col [] = {
		{ "+9600, 8, N, 1", 1 }, { "9600, 8, N, 1x", 14 }, { "9600,  +8, N, 1", 8 }, { "\t9600, 8, N, 1, 0", 15 },
		{ "9600, 8, N", 11 }, { "9600, 8, N, ", 13 }, { "9600 , 8 , N , 99999999999", 16 } };
	char	l_why[256], l_exp[32], l_par;
	int	l_a, l_b, l_c;
	struct sockaddr_in l_sk;

	for (unsigned i = 0; i < sizeof(s_col) / sizeof(s_col[0]); i++)
		{
		s_collapse(s_col[i].raw, strlen(s_col[i].raw), l_buf, sizeof(l_buf));
		snprintf(l_exp, sizeof(l_exp), "column %u of the value:", s_col[i].col);
		CHECK( !(1 & s_chars_parse(l_buf, s_col[i].raw, (uint32_t) strlen(s_col[i].raw), &l_a, &l_b, &l_par, &l_c, l_why, sizeof(l_why)))
			&& strstr(l_why, l_exp), "chars <%s>: <%s> expected in <%s>", s_col[i].raw, l_exp, l_why);
		}

	CHECK( !(1 & s_bind_parse("TCP:0.0.0.0:502x", "TCP : 0.0.0.0 : 502x", 20, &l_sk, l_why, sizeof(l_why)))
		&& strstr(l_why, "column 20 of the value:"), "bind <TCP : 0.0.0.0 : 502x>: column 20 expected in <%s>", l_why);
	}

	/* A NUL inside the setting: both see the value up to it */
	s_collapse("9600,8,N,1\0junk", 15, l_buf, sizeof(l_buf));
	s_chars_run(0, l_buf, &l_o);
	s_chars_run(1, l_buf, &l_n);
	CHECK( s_chars_same(&l_o, &l_n) && l_n.sts, "chars with a NUL inside");
}


static void	s_test_bind (void)
{
BIND$RES	l_o, l_n;
char	l_buf[128];

	for (int i = 0; s_bind_legit[i]; i++)
		{
		s_collapse(s_bind_legit[i], strlen(s_bind_legit[i]), l_buf, sizeof(l_buf));
		s_bind_run(0, l_buf, &l_o);
		s_bind_run(1, l_buf, &l_n);
		CHECK( s_bind_same(&l_o, &l_n), "bind legit <%s>: old %d (%s) / new %d (%s)", l_buf, l_o.sts, l_o.why, l_n.sts, l_n.why);

		if ( !strncasecmp(l_buf, "UDP", 3) )
			CHECK( !strcmp(l_o.why, l_n.why), "bind <%s>: UDP told as before: <%s>", l_buf, l_n.why);
		}

	for (int i = 0; s_bind_hostile[i]; i++)
		{
		s_collapse(s_bind_hostile[i], strlen(s_bind_hostile[i]), l_buf, sizeof(l_buf));
		s_bind_run(0, l_buf, &l_o);
		s_bind_run(1, l_buf, &l_n);
		CHECK( !l_n.sts, "bind hostile <%s> is taken by the new code", l_buf);

		if ( l_o.sts && !l_n.sts )
			s_intended++, printf("INTENDED  bind <%s>: old took %s:%u, new: %s\n", l_buf, inet_ntoa(l_o.sk.sin_addr),
				ntohs(l_o.sk.sin_port), l_n.why);
		}

	/* A port of more than 7 digits: the old code took its first 7 and ignored the rest, the new reads it in full */
	s_bind_run(0, "TCP:0.0.0.0:00000502", &l_o);
	s_bind_run(1, "TCP:0.0.0.0:00000502", &l_n);
	CHECK( l_o.sts && (ntohs(l_o.sk.sin_port) == 50) && l_n.sts && (ntohs(l_n.sk.sin_port) == 502), "bind <TCP:0.0.0.0:00000502>: old 50, new 502");
	s_intended++, printf("INTENDED  bind <TCP:0.0.0.0:00000502>: old port %u, new port %u\n", ntohs(l_o.sk.sin_port), ntohs(l_n.sk.sin_port));

	/* The longest value s_cfg_chk_bind() passes: 127 octets */
	memset(l_buf, '1', sizeof(l_buf) - 1);
	memcpy(l_buf, "TCP:1.2.3.4:", 12);
	l_buf[sizeof(l_buf) - 1] = '\0';
	s_bind_run(1, l_buf, &l_n);
	CHECK( !l_n.sts, "bind of 127 octets");
}


/* Random values over the alphabet of the settings: the new code takes nothing the old refused, gives the same values */
static void	s_test_random (unsigned a_n)
{
static const char s_alpha_c [] = "0123456789,,,,NEOneo+-x .", s_alpha_b [] = "0123456789:::....TCPUDtcp+-x ";
char	l_val[40];
CHARS$RES	l_co, l_cn;
BIND$RES	l_bo, l_bn;
unsigned	l_seed = 4895, l_nc = 0, l_nb = 0, l_len;

	for (unsigned k = 0; k < a_n; k++)
		{
		l_seed = l_seed * 1103515245u + 12345u;
		l_len = (l_seed >> 16) % 20;

		for (unsigned j = 0; j < l_len; j++)
			{
			l_seed = l_seed * 1103515245u + 12345u;
			l_val[j] = (k & 1) ? s_alpha_b[(l_seed >> 16) % (sizeof(s_alpha_b) - 1)] : s_alpha_c[(l_seed >> 16) % (sizeof(s_alpha_c) - 1)];
			}

		/* A good prefix now and then, so that the deep parts are reached too */
		if ( !(k % 3) && (l_len > 6) )
			memcpy(l_val, (k & 1) ? "TCP:1.2.3.4:" : "9600,8,N,", (k & 1) ? 12 : 9);

		l_val[l_len] = '\0';

		if ( k & 1 )
			{
			s_bind_run(0, l_val, &l_bo);
			s_bind_run(1, l_val, &l_bn);
			l_nb += l_bn.sts;
			s_checks++;

			if ( l_bn.sts && !s_bind_same(&l_bo, &l_bn) )
				s_fail++, printf("FAIL  random bind <%s>: the new code takes what the old did not, or another value\n", l_val);
			}
		else	{
			s_chars_run(0, l_val, &l_co);
			s_chars_run(1, l_val, &l_cn);
			l_nc += l_cn.sts;
			s_checks++;

			if ( l_cn.sts && !s_chars_same(&l_co, &l_cn) )
				s_fail++, printf("FAIL  random chars <%s>: the new code takes what the old did not, or another value\n", l_val);

			s_lenient_run(0, l_val, &l_co);
			s_lenient_run(1, l_val, &l_cn);
			s_checks++;

			if ( ((l_cn.speed != T2R$K_BAUD_DEF) && (l_cn.speed != l_co.speed)) || ((l_cn.databits != T2R$K_DATABITS_DEF) && (l_cn.databits != l_co.databits))
				|| ((l_cn.stopbits != T2R$K_STOPBITS_DEF) && (l_cn.stopbits != l_co.stopbits)) || (l_cn.parity != l_co.parity) )
				s_fail++, printf("FAIL  random lenient <%s>\n", l_val);
			}
		}

	printf("random: %u values, taken by the new code: %u <chars>, %u <bind>\n", a_n, l_nc, l_nb);
}


int	main (int argc, char **argv)
{
	s_test_chars();
	s_test_bind();
	s_test_random(400000);

	printf("the longest refusal record: <chars> %zu (device /dev/ttyUSB0), <bind> %zu octets of %d; the longest head of a <chars> "
		"reason %zu - kept with a by-path device\n", s_maxchars, s_maxbind, T2R$K_CFGREC, s_maxhead);
	printf("%d checks, %d failed, %d intended differences (the old code took garbage)\n", s_checks, s_fail, s_intended);

	return	s_fail ? 1 : 0;
}
