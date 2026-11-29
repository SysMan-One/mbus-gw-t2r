/*
**++
**  FACILITY: A yet another TCP to RTU gateway for MODBUS - tests
**
**  MODULE: mbus_ctl_str_test.c
**
**  ABSTRACT: The regression test of s_str() of mbus-ctl (MBUS-CTL V.01-04ECO10): the text of a BBLOCK field
**	of an answer is copied into a buffer of a_bufsz octets with its NUL. A text of a_bufsz octets or longer
**	is cut to a_bufsz - 1 octets; before ECO10 the NUL went one octet past the buffer. The buffers are
**	malloc()-ed of their exact size, so the ASan build (-DCMAKE_BUILD_TYPE=Asan) catches any octet past
**	them; every build checks the text and its NUL, the ordinary build also a guard octet after the buffer.
**
**	mbus_ctl.c is included here, its main() renamed, so the static s_str() is tested as it is.
**
**  SPDX-License-Identifier: Apache-2.0
**
**  MODIFICATION HISTORY:
**
**	29-NOV-2026	CLD	Initial revision.
**--
*/

#define	main	s_mbus_ctl_main_unused
#include	"../src/mbus_ctl.c"
#undef	main

static int	s_fails, s_checks;

/*
 * One case: an answer of a single BBLOCK field T2R$K_CTL_TAG_TEXT of a_len octets ('A' + i % 26), then
 * s_str() into a buffer of a_bufsz octets (followed by one guard octet in the ordinary build).
 */
static void	s_case (
		unsigned	a_len,
		size_t		a_bufsz
		)
{
uint8_t		l_pdu[sizeof(AVPROTO_HDR) + MBUS$K_TLVHDR + 1024];
uint8_t		l_val[1024];
char		*l_buf;
const char	*l_ret;
size_t		l_exp;
int		l_ok;
MBUS$_ANS	l_ans = {0};

	for ( unsigned i = 0; i < a_len; i++ )
		l_val[i] = 'A' + (i % 26);

	if ( !(1 & __tlv$hset(l_pdu, (const unsigned char *) T2R$K_CTL_MAGIC, 0, 1))
		|| !(1 & __tlv$put(l_pdu, sizeof(l_pdu), T2R$K_CTL_TAG_TEXT, TAG$K_BBLOCK, l_val, a_len)) )
		{
		printf("FAIL: cannot build the PDU (len %u)\n", a_len);
		s_fails++;
		return;
		}

	l_ans.pdu = (AVPROTO_PDU *) l_pdu;
	l_ans.pdusz = (unsigned) sizeof(AVPROTO_HDR) + be32toh(((AVPROTO_PDU *) l_pdu)->r_hdr.u_len);

#ifdef	__SANITIZE_ADDRESS__
	l_buf = malloc(a_bufsz);						/* ASan: any octet past it is reported	*/
#else
	l_buf = malloc(a_bufsz + 1);						/* A guard octet after the buffer	*/
	l_buf[a_bufsz] = '#';
#endif

	l_ret = s_str(&l_ans, &s_whole, T2R$K_CTL_TAG_TEXT, l_buf, a_bufsz);

	l_exp = a_len ? $MIN((size_t) a_len, a_bufsz - 1) : 1;
	l_ok = (l_ret == l_buf) && (strlen(l_buf) == l_exp);

	if ( l_ok && a_len )
		l_ok = !memcmp(l_buf, l_val, l_exp);
	else if ( l_ok )
		l_ok = !strcmp(l_buf, "-");

#ifndef	__SANITIZE_ADDRESS__
	l_ok = l_ok && (l_buf[a_bufsz] == '#');
#endif

	s_checks++;
	if ( !l_ok )
		{
		printf("FAIL: text of %u octets into a buffer of %zu: got %zu octets \"%.*s\"\n", a_len, a_bufsz,
			strnlen(l_buf, a_bufsz), (int) a_bufsz, l_buf);
		s_fails++;
		}

	free(l_buf);
}


int	main	(void)
{
static const size_t	l_sizes[] = {2, 3, 16, 48, 128, 256};

	for ( size_t k = 0; k < sizeof(l_sizes) / sizeof(l_sizes[0]); k++ )
		{
		size_t	l_sz = l_sizes[k];

		s_case(0, l_sz);						/* no text: "-"				*/
		s_case(1, l_sz);
		s_case(l_sz - 1, l_sz);						/* fits with its NUL			*/
		s_case(l_sz, l_sz);						/* exactly a_bufsz: the old overflow	*/
		s_case(l_sz + 1, l_sz);
		s_case(l_sz + 100, l_sz);
		}

	printf("mbus_ctl_str_test: %d checks, %d failed\n", s_checks, s_fails);

	return	s_fails ? 1 : 0;
}
