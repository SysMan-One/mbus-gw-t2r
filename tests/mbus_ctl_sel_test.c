/*
**++
**  FACILITY: A yet another TCP to RTU gateway for MODBUS - tests
**
**  MODULE: mbus_ctl_sel_test.c
**
**  ABSTRACT: The differential test of the connection selector of mbus-ctl RESET CONNECTIONS (MBUS-CTL
**	V.01-04ECO08): the old s_put_selector() (strtoul(), inet_pton() - copied below verbatim from V.01-04,
**	renamed s_put_selector_old) against the new one ($SCAN_FAO of StarLet 1.9.1), which is the module itself:
**	mbus_ctl.c is included here, its main() renamed. Both put the selector into a request PDU made the same
**	way; the status and every octet of the two PDUs are compared.
**
**	(a) legitimate selectors: the same status and the same PDU;
**	(b) hostile selectors: the new code refuses them; those the old code took are listed (intended);
**	(c) random selectors: the new code never takes what the old one refused, never gives another PDU.
**
**	The refusals are signalled (CTLBADSEL by the old code, CTLSELCOL by the new one) - they go to the output.
**
**  SPDX-License-Identifier: Apache-2.0
**
**  MODIFICATION HISTORY:
**
**	29-NOV-2026	CLD	Initial revision.
**	30-DEC-2026	CLD	macOS: the old code's inet_pton() is glibc's (an octet with a leading zero refused).
**--
*/

#define	main	s_mbus_ctl_main_unused
#include	"../src/mbus_ctl.c"
#undef	main

#include	<fcntl.h>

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

static int	s_put_selector_old (
	const	char		*a_sel,
		MBUS$_REQ	*a_req
		)
{
char	l_ip[INET_ADDRSTRLEN], *l_end;
const char	*l_colon;
unsigned long	l_val;
uint32_t	l_l;
uint16_t	l_w;
size_t	l_len;
struct in_addr	l_addr;

	if ( !strcasecmp(a_sel, "ALL") )
		{
		l_l = 1;
		return	__tlv$put(&a_req->pdu, sizeof(MBUS$_REQ), T2R$K_CTL_TAG_ALL, TAG$K_LONGWORD, &l_l, sizeof(l_l));
		}

	if ( isdigit((unsigned char) *a_sel) && !strchr(a_sel, '.') )		/* A connection id */
		{
		errno = 0;
		l_val = strtoul(a_sel, &l_end, 10);

		if ( errno || *l_end || !l_val || (l_val > UINT32_MAX) )
			return	$PUTMSG_FAO(T2R$__CTLBADSEL, a_sel);

		l_l = (uint32_t) l_val;

		return	__tlv$put(&a_req->pdu, sizeof(MBUS$_REQ), T2R$K_CTL_TAG_ID, TAG$K_LONGWORD, &l_l, sizeof(l_l));
		}

	/* a.b.c.d or a.b.c.d:port */
	l_len = (l_colon = strchr(a_sel, ':')) ? (size_t) (l_colon - a_sel) : strlen(a_sel);

	if ( l_len >= sizeof(l_ip) )
		return	$PUTMSG_FAO(T2R$__CTLBADSEL, a_sel);

	memcpy(l_ip, a_sel, l_len);
	l_ip[l_len] = '\0';

	if ( 1 != s_pton4(l_ip, &l_addr) )
		return	$PUTMSG_FAO(T2R$__CTLBADSEL, a_sel);

	l_l = ntohl(l_addr.s_addr);
	__tlv$put(&a_req->pdu, sizeof(MBUS$_REQ), T2R$K_CTL_TAG_ADDR, TAG$K_LONGWORD, &l_l, sizeof(l_l));

	if ( !l_colon )
		return	STS$K_SUCCESS;

	l_val = strtoul(l_colon + 1, &l_end, 10);

	if ( *l_end || !$ISINRANGE(l_val, T2R$K_PORT_MIN, T2R$K_PORT_MAX) )
		return	$PUTMSG_FAO(T2R$__CTLBADSEL, a_sel);

	l_w = (uint16_t) l_val;

	return	__tlv$put(&a_req->pdu, sizeof(MBUS$_REQ), T2R$K_CTL_TAG_PORT, TAG$K_WORD, &l_w, sizeof(l_w));
}


/* ---------------------------------------- The test ---------------------------------------- */

static int	s_fail, s_checks, s_intended;

#define	CHECK(cond, ...)	do { s_checks++; if ( !(cond) ) { s_fail++; printf("FAIL  "); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* Put a selector by the old and by the new code into two equal requests; 1 - the same status, and the same PDU when it is taken;
 * a selector the new code refuses leaves its request as it was (the old code may have put the address into it already - harmless,
 * a refused request is never sent) */
static int	s_run (const char *a_sel, int *a_old, int *a_new)
{
MBUS$_REQ	l_ro, l_rn, l_r0;

	s_req_init(&l_rn, T2R$K_CTL_CMD_RESET_CONNECTIONS);
	memcpy(&l_ro, &l_rn, sizeof(l_ro));
	memcpy(&l_r0, &l_rn, sizeof(l_r0));

	*a_old = 1 & s_put_selector_old(a_sel, &l_ro);
	*a_new = 1 & s_put_selector(a_sel, &l_rn);

	if ( !*a_new && memcmp(&l_r0, &l_rn, sizeof(l_rn)) )
		return	0;

	return	(*a_old == *a_new) && (!*a_new || !memcmp(&l_ro, &l_rn, sizeof(l_ro)));
}

/* What SHOW CONNECTIONS shows and the manual gives: ids, addresses, address:port; the edges */
static const char *s_legit [] = {
	"ALL", "all", "1", "7", "42", "007", "4294967295", "0000000001", "00000000000000000000000000000001",
	"127.0.0.1", "192.168.1.10", "0.0.0.0", "255.255.255.255", "10.0.0.1:502", "127.0.0.1:1", "127.0.0.1:65535",
	"192.168.1.10:49152", "1.2.3.4:0502", "1.2.3.4:0000000000080",
	/* the right form, refused by both */
	"0", "4294967296", "1.2.3.4:0", "1.2.3.4:65536", "256.1.1.1", "01.2.3.4", "1.2.3", "1.2.3.4.5",
	NULL
};

static const char *s_hostile [] = {
	"", " 7", "7 ", "+7", "-7", "7x", "0x7", "7:80", "18446744073709551616", "99999999999999999999999",
	"1.2.3.4:", "1.2.3.4:+80", "1.2.3.4: 80", "1.2.3.4:80 ", "1.2.3.4:-1", "1.2.3.4:0x50", "1.2.3.4:80:90",
	"1.2.3.4:80x", "1.2.3.4x", "1.2.3.4 ", " 1.2.3.4", "1.2.3.4/24", "localhost", "::1", "[::1]:80",
	"1.2.3.4:18446744073709551696", "1.2.3.4:4294967376", "a.b.c.d", "1..2.3", ".1.2.3.4", "1.2.3.4.",
	"1.2.3.4\x01", "1.2.3.4:8\x01" "0", "1111111111111111111111111111111111111111.1.1.1",
	NULL
};

int	main (int argc, char **argv)
{
int	l_o, l_n;
char	l_val[40];
unsigned	l_seed = 4895, l_len, l_taken = 0, l_nrand = 200000;
static const char s_alpha [] = "0123456789....::+- xA";
int	l_null = open("/dev/null", O_WRONLY);

	__util$inimsg(&__t2r_msgs_desc__);

	for (int i = 0; s_legit[i]; i++)
		CHECK( s_run(s_legit[i], &l_o, &l_n), "legit <%s>: old %d / new %d or another PDU", s_legit[i], l_o, l_n);

	for (int i = 0; s_hostile[i]; i++)
		{
		int l_same = s_run(s_hostile[i], &l_o, &l_n);
		CHECK( !l_n, "hostile <%s> is taken by the new code", s_hostile[i]);
		CHECK( l_same || l_o, "hostile <%s>: the request is changed by the refusal", s_hostile[i]);

		if ( l_o && !l_n )
			s_intended++, printf("INTENDED  <%s>: the old code took it\n", s_hostile[i]);
		}

	/* An overlong selector: the CLI gives at most ASC$K_SZ octets */
	memset(l_val, '1', sizeof(l_val) - 1);
	l_val[sizeof(l_val) - 1] = '\0';
	CHECK( s_run(l_val, &l_o, &l_n) && !l_n, "a selector of 39 digits");

	for (unsigned k = 0; k < l_nrand; k++)
		{
		l_seed = l_seed * 1103515245u + 12345u;
		l_len = (l_seed >> 16) % 24;

		for (unsigned j = 0; j < l_len; j++)
			{
			l_seed = l_seed * 1103515245u + 12345u;
			l_val[j] = s_alpha[(l_seed >> 16) % (sizeof(s_alpha) - 1)];
			}

		if ( !(k % 3) && (l_len > 8) )
			memcpy(l_val, "10.0.0.1", 8);

		l_val[l_len] = '\0';

		/* The refusals are many: keep them off the output */
		__util$setlogfd(l_null);
		int l_same = s_run(l_val, &l_o, &l_n);
		__util$setlogfd(STDOUT_FILENO);

		l_taken += l_n;
		s_checks++;

		if ( (l_n || !l_o) && !l_same )
			s_fail++, printf("FAIL  random <%s>: the new code takes what the old did not, gives another PDU, or changes the request it refuses\n", l_val);
		}

	printf("random: %u selectors, taken by the new code: %u\n", l_nrand, l_taken);
	printf("%d checks, %d failed, %d intended differences (the old code took garbage)\n", s_checks, s_fail, s_intended);

	return	s_fail ? 1 : 0;
}
