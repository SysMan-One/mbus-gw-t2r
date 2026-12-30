#define	__MODULE__	"T2R-HOST"
#define	__IDENT__	"V.01-06"
#define	__REV__		"01.06.00"

/*
**++
**
**  FACILITY: A yet another TCP to RTU gateway for MODBUS
**
**  ENVIRONMENT: Linux, macOS
**
**  DESCRIPTION: The calls that differ between the hosts (T2R_HOST.H). Linux (and the ESP32 port, by its own
**	layer): the system's own. macOS:
**
**	  the wake-up of the dispatcher	a non-blocking pipe in place of the eventfd: a post writes one octet (a full
**					pipe has a wake-up pending already), the drain reads them all;
**	  the timed lock of a line	no pthread_mutex_timedlock(): trylock and a sleep of 1 msec until the time
**					(CLOCK_REALTIME, as the call's) - not in the order of the waiters;
**	  the sleep to a time		no clock_nanosleep(): nanosleep() of what is left to the CLOCK_MONOTONIC time;
**	  the condition on CLOCK_MONOTONIC	no pthread_condattr_setclock(): the wait goes relative
**					(pthread_cond_timedwait_relative_np) from the time left;
**	  the BREAK			no TCSBRKP: TIOCSBRK, the time, TIOCCBRK - the output is not drained first
**					(the caller waits for the tty queue; an adapter's FIFO is not waited for);
**	  a client's socket		O_NONBLOCK: a send() with MSG_DONTWAIT to a blocking TCP socket waits for
**					the room of the low-water mark (SO_SNDLOWAT) all the same - a client which
**					does not read its answers held the thread of its line (all the sends and
**					receives of the client sockets are MSG_DONTWAIT already, Linux leaves them);
**	  the running program		no /proc/self/exe: _NSGetExecutablePath() made absolute (realpath()) at the
**					first call - main() makes it at the start, before the working directory
**					could change.
**
**	The calls answer as the ones they stand for: 0 / -1 and errno, or the pthread error number.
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
#ifndef	_GNU_SOURCE
#define	_GNU_SOURCE
#endif
#include	<errno.h>
#include	<fcntl.h>
#include	<stdint.h>
#include	<unistd.h>
#include	<sys/ioctl.h>
#include	<termios.h>

#ifndef	__APPLE__
#include	<sys/eventfd.h>
#endif

#ifdef	__APPLE__
#include	<limits.h>
#include	<stdlib.h>
#include	<mach-o/dyld.h>					/* _NSGetExecutablePath()		*/
#endif

#include	"t2r_host.h"

#define	T2R$K_HOST_LOCK_NSEC	1000000L				/* macOS: the step of the timed lock	*/


#ifdef	__APPLE__
/* What is left from now on A_CLK to A_ABS into *A_REL; RETURNS 0, or 1 - A_ABS has passed */
static int	s_left (
		clockid_t	a_clk,
	const	struct timespec	*a_abs,
		struct timespec	*a_rel
		)
{
struct timespec	l_now;

	clock_gettime(a_clk, &l_now);

	if ( (l_now.tv_sec > a_abs->tv_sec) || ((l_now.tv_sec == a_abs->tv_sec) && (l_now.tv_nsec >= a_abs->tv_nsec)) )
		return	1;

	a_rel->tv_sec = a_abs->tv_sec - l_now.tv_sec;

	if ( (a_rel->tv_nsec = a_abs->tv_nsec - l_now.tv_nsec) < 0 )
		a_rel->tv_sec--, a_rel->tv_nsec += 1000000000L;

	return	0;
}
#endif


/*
 *   DESCRIPTION: The dispatcher's wake-up: Linux - one eventfd (*A_RD == *A_WR), macOS - a pipe; both ends
 *	non-blocking and closed on exec.
 *
 *   OUTPUTS:
 *	a_rd, a_wr:	The descriptor to poll and drain, the descriptor to post to
 *
 *   RETURNS:
 *	0, -1 (errno)
 */
int	t2r$wake_open (
		int	*a_rd,
		int	*a_wr
		)
{
#ifndef	__APPLE__
	if ( 0 > (*a_rd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC)) )
		return	-1;

	*a_wr = *a_rd;

	return	0;
#else
int	l_fd[2];

	if ( pipe(l_fd) )
		return	-1;

	for (int i = 0; i < 2; i++)
		if ( (0 > fcntl(l_fd[i], F_SETFL, O_NONBLOCK)) || (0 > fcntl(l_fd[i], F_SETFD, FD_CLOEXEC)) )
			{
			int	l_err = errno;

			close(l_fd[0]), close(l_fd[1]);
			errno = l_err;

			return	-1;
			}

	*a_rd = l_fd[0];
	*a_wr = l_fd[1];

	return	0;
#endif
}


/* A wake-up to the dispatcher; RETURNS 0, -1 (errno; EAGAIN - one is pending already, it is readable anyway) */
int	t2r$wake_post (
		int	a_wr
		)
{
#ifndef	__APPLE__
uint64_t	l_one = 1;
#else
uint8_t		l_one = 1;
#endif

	return	(0 > write(a_wr, &l_one, sizeof(l_one))) ? -1 : 0;
}


/* The wake-ups taken; RETURNS 0, -1 (errno; EAGAIN - there were none) */
int	t2r$wake_drain (
		int	a_rd
		)
{
#ifndef	__APPLE__
uint64_t	l_cnt;

	return	(0 > read(a_rd, &l_cnt, sizeof(l_cnt))) ? -1 : 0;
#else
uint8_t	l_buf[64];
ssize_t	l_n;

	while ( 0 < (l_n = read(a_rd, l_buf, sizeof(l_buf))) )
		;

	return	(0 > l_n) && (errno != EAGAIN) ? -1 : 0;
#endif
}


/* pthread_mutex_timedlock() till A_ABS (CLOCK_REALTIME); RETURNS 0, ETIMEDOUT, another error number */
int	t2r$mutex_timedlock (
		pthread_mutex_t	*a_mtx,
	const	struct timespec	*a_abs
		)
{
#ifndef	__APPLE__
	return	pthread_mutex_timedlock(a_mtx, a_abs);
#else
const struct timespec	l_step = {.tv_sec = 0, .tv_nsec = T2R$K_HOST_LOCK_NSEC};
struct timespec	l_rel;
int	l_rc;

	for ( ;; )
		{
		if ( EBUSY != (l_rc = pthread_mutex_trylock(a_mtx)) )
			return	l_rc;

		if ( s_left (CLOCK_REALTIME, a_abs, &l_rel) )
			return	ETIMEDOUT;

		nanosleep((l_rel.tv_sec || (l_rel.tv_nsec > l_step.tv_nsec)) ? &l_step : &l_rel, NULL);
		}
#endif
}


/* clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, A_ABS); RETURNS 0, an error number (EINTR: a signal, again) */
int	t2r$sleep_until (
	const	struct timespec	*a_abs
		)
{
#ifndef	__APPLE__
	return	clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, a_abs, NULL);
#else
struct timespec	l_rel;

	if ( s_left (CLOCK_MONOTONIC, a_abs, &l_rel) )
		return	0;

	return	nanosleep(&l_rel, NULL) ? errno : 0;
#endif
}


/* A condition whose T2R$COND_WAITMONO deadlines are on CLOCK_MONOTONIC; RETURNS 0 or the error number */
int	t2r$cond_init_mono (
		pthread_cond_t	*a_cv
		)
{
#ifndef	__APPLE__
pthread_condattr_t	l_ca;
int	l_rc;

	if ( (l_rc = pthread_condattr_init(&l_ca)) )
		return	l_rc;

	if ( !(l_rc = pthread_condattr_setclock(&l_ca, CLOCK_MONOTONIC)) )
		l_rc = pthread_cond_init(a_cv, &l_ca);

	pthread_condattr_destroy(&l_ca);

	return	l_rc;
#else
	return	pthread_cond_init(a_cv, NULL);
#endif
}


/* Waits on A_CV (of T2R$COND_INIT_MONO) till A_ABS on CLOCK_MONOTONIC; RETURNS as pthread_cond_timedwait() */
int	t2r$cond_waitmono (
		pthread_cond_t	*a_cv,
		pthread_mutex_t	*a_mtx,
	const	struct timespec	*a_abs
		)
{
#ifndef	__APPLE__
	return	pthread_cond_timedwait(a_cv, a_mtx, a_abs);
#else
struct timespec	l_rel;

	if ( s_left (CLOCK_MONOTONIC, a_abs, &l_rel) )
		return	ETIMEDOUT;

	return	pthread_cond_timedwait_relative_np(a_cv, a_mtx, &l_rel);
#endif
}


/* A BREAK of A_DECI (1 at least: T2R$K_BRK_MSEC_MIN) tenths of a second on tty A_FD (TCSBRKP); RETURNS 0, -1 (errno) */
int	t2r$tty_break (
		int	a_fd,
		int	a_deci
		)
{
#ifndef	__APPLE__
	return	ioctl(a_fd, TCSBRKP, a_deci);
#else
struct timespec	l_ts = {.tv_sec = a_deci / 10, .tv_nsec = (a_deci % 10) * 100000000L};
int	l_err;

	if ( 0 > ioctl(a_fd, TIOCSBRK) )
		return	-1;

	while ( nanosleep(&l_ts, &l_ts) && (errno == EINTR) )
		;

	if ( 0 > ioctl(a_fd, TIOCCBRK) )
		{
		l_err = errno;
		ioctl(a_fd, TIOCCBRK);					/* Once more: the line must not stay in BREAK */
		errno = l_err;

		return	-1;
		}

	return	0;
#endif
}


/* The path that runs this program again (execv(), posix_spawn()); macOS: not found - "/proc/self/exe", which fails */
const char *t2r$self_exe (void)
{
#ifndef	__APPLE__
	return	"/proc/self/exe";
#else
static char	s_path[PATH_MAX];
static int	s_done;
char		l_raw[PATH_MAX];
uint32_t	l_size = sizeof(l_raw);

	if ( !s_done )								/* main() calls it first, single-threaded */
		{
		s_done = 1;

		if ( _NSGetExecutablePath(l_raw, &l_size) || !realpath(l_raw, s_path) )
			s_path[0] = '\0';
		}

	return	s_path[0] ? s_path : "/proc/self/exe";				/* Not found: the Linux name, it fails as such */
#endif
}


/* A client's socket made non-blocking on macOS (T2R-HOST header); elsewhere nothing to do. RETURNS 0, -1 (errno) */
int	t2r$sock_nbio (
		int	a_sd
		)
{
#ifdef	__APPLE__
int	l_fl;

	if ( (0 > (l_fl = fcntl(a_sd, F_GETFL, 0))) || (0 > fcntl(a_sd, F_SETFL, l_fl | O_NONBLOCK)) )
		return	-1;
#else
	(void) a_sd;
#endif

	return	0;
}
