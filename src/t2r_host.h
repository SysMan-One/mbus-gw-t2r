/*
**++
**
**  FACILITY: A yet another TCP to RTU gateway for MODBUS
**
**  ENVIRONMENT: Linux, macOS
**
**  DESCRIPTION: What differs between the hosts: on Linux (and the ESP32 port) the system's own names and calls, on macOS (BSD) the
**	same names made of what it has - the byte order macros of <endian.h> and the __u8/__be16 types of
**	<linux/types.h>, the coarse clocks (the plain ones), TCP_KEEPIDLE (TCP_KEEPALIVE), POLLRDHUP (none: a FIN is
**	POLLHUP with POLLIN there, see $T2R_SOCK_DEAD), and calls that stand for eventfd(),
**	pthread_mutex_timedlock(), clock_nanosleep(TIMER_ABSTIME), a condition timed by CLOCK_MONOTONIC and the
**	BREAK of TCSBRKP, the path of the running program (/proc/self/exe). See T2R-HOST (t2r_host.c) for each.
**
**  AUTHORS: StarLet Squad and Ruslan R. Laishev (AKA: BadAss sysman)
**
**  SPDX-License-Identifier: Apache-2.0
**
**  CREATION DATE:  30-DEC-2026
**
**  MODIFICATION HISTORY:
**
**	30-DEC-2026	CLD	V.01-06 / REV: 01.06.00 - Initial version: the port to macOS.
**
**--
*/
#ifndef	__T2R_HOST_H__
#define	__T2R_HOST_H__	1

#include	<stdint.h>
#include	<time.h>
#include	<pthread.h>
#include	<poll.h>

#ifndef	__APPLE__
#include	<endian.h>
#include	<linux/types.h>
#else
#include	<libkern/OSByteOrder.h>

#define	be16toh(x)	OSSwapBigToHostInt16(x)
#define	htobe16(x)	OSSwapHostToBigInt16(x)
#define	be32toh(x)	OSSwapBigToHostInt32(x)
#define	htobe32(x)	OSSwapHostToBigInt32(x)
#define	be64toh(x)	OSSwapBigToHostInt64(x)
#define	htobe64(x)	OSSwapHostToBigInt64(x)
#define	le16toh(x)	OSSwapLittleToHostInt16(x)
#define	htole16(x)	OSSwapHostToLittleInt16(x)
#define	le32toh(x)	OSSwapLittleToHostInt32(x)
#define	htole32(x)	OSSwapHostToLittleInt32(x)

typedef	uint8_t		__u8;
typedef	uint16_t	__u16;
typedef	uint32_t	__u32;
typedef	uint16_t	__be16;
typedef	uint32_t	__be32;

#define	CLOCK_MONOTONIC_COARSE	CLOCK_MONOTONIC				/* No coarse clocks: the plain ones	*/
#define	CLOCK_REALTIME_COARSE	CLOCK_REALTIME
#define	POLLRDHUP		0					/* None: see $T2R_SOCK_DEAD, T2R$M_POLL_INPEND */
#define	TCP_KEEPIDLE		TCP_KEEPALIVE				/* The idle time before the probes	*/
#endif

/*
 * A client's socket is dead by its .revents: an error, or a hangup. macOS reports a FIN (of a half-closed client which
 * waits for its answer too), an RST and our own shutdown() all as POLLHUP with POLLIN, never POLLERR: then the socket
 * is read - the request first; recv() == 0 or an error (ECONNRESET) ends the session, the peek of the "gone" checks
 * tells it the same way. Linux: as before.
 *
 * T2R$M_POLL_INPEND - the .events of a relay's socket while its input waits for the line: Linux reports POLLHUP and
 * POLLRDHUP whatever .events are; macOS reports nothing for .events 0 - POLLHUP is asked for (it does not report data).
 */
#ifdef	__APPLE__
#define	$T2R_SOCK_DEAD(rev)	(((rev) & (POLLERR | POLLNVAL)) || (((rev) & POLLHUP) && !((rev) & POLLIN)))
#define	T2R$M_POLL_INPEND	POLLHUP
#else
#define	$T2R_SOCK_DEAD(rev)	((rev) & (POLLERR | POLLHUP | POLLNVAL))
#define	T2R$M_POLL_INPEND	0
#endif

int	t2r$wake_open (int *a_rd, int *a_wr);				/* eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC)	*/
int	t2r$wake_post (int a_wr);					/* write(eventfd, 1)			*/
int	t2r$wake_drain (int a_rd);					/* read(eventfd)			*/
int	t2r$mutex_timedlock (pthread_mutex_t *a_mtx, const struct timespec *a_abs);
int	t2r$sleep_until (const struct timespec *a_abs);
int	t2r$cond_init_mono (pthread_cond_t *a_cv);
int	t2r$cond_waitmono (pthread_cond_t *a_cv, pthread_mutex_t *a_mtx, const struct timespec *a_abs);
int	t2r$tty_break (int a_fd, int a_deci);
int	t2r$sock_nbio (int a_sd);					/* macOS: O_NONBLOCK on a client's socket */
const char *t2r$self_exe (void);					/* "/proc/self/exe"; macOS: the path, found at the first call */

#endif	/* __T2R_HOST_H__ */
