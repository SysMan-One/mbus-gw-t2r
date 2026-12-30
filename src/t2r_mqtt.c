#define	__MODULE__	"T2R-MQTT"
#define	__IDENT__	"V.01-06"
#define	__REV__		"01.06.00"

/*
**++
**
**  FACILITY: A yet another TCP to RTU gateway for MODBUS
**
**  ENVIRONMENT: Linux, macOS (libmosquitto), ESP32 (esp-mqtt of ESP-IDF)
**
**  DESCRIPTION: The MQTT channel: the commands of the control channel in JSON over a broker, for many gateways at
**	once (the provisioning of a fleet). The topics, <base> = <prefix>/<id>:
**
**	  <base>/cmd		(subscribed)	a command, a JSON object: {"cmd": "show lines", "req": "42", ...}, see
**						t2r$ctl_json() of T2R-CTL
**	  <prefix>/all/cmd	(subscribed)	the same, for every gateway of the prefix
**	  <base>/reply		(published)	the answer of a command, "req" of the command in it
**	  <base>/status		(retained)	{"state": "online"}; the will of the client: {"state": "offline"}
**	  <base>/state		(retained)	SHOW GATEWAY every <status> seconds
**
**	The commands run by the core of T2R-CTL (one at a time with mbus-ctl's): the same names, arguments, records.
**	RESTART GATEWAY raises the flags when its answer is out.
**
**  AUTHORS: StarLet Squad and Ruslan R. Laishev (AKA: BadAss sysman)
**
**  SPDX-License-Identifier: Apache-2.0
**
**  CREATION DATE:  29-DEC-2026
**
**  MODIFICATION HISTORY:
**
**	29-DEC-2026	CLD	V.01-06 / REV: 01.06.00 - Initial revision.
**
**	29-DEC-2026	CLD	V.01-06 (cont.) - The state is not published while the broker is away (s_connected): the
**				client library queued the QoS 1 publications for the whole outage.
**	30-DEC-2026	CLD	V.01-06 (cont.) - macOS: CONNECT queued for the loop's thread (libmosquitto 2.0 took the
**				ENOTCONN of an unfinished connect() for a failure there and never connected).
**--
*/

#include	<stdio.h>
#include	<stdlib.h>
#include	<string.h>
#include	<errno.h>
#include	<unistd.h>
#include	<pthread.h>
#include	<time.h>

#define		__FAC__	"T2R"
#define		__TFAC__ __FAC__ ": "

#include	"utility_routines.h"
#include	"t2r_defs.h"
#include	"t2r_msgs.h"

extern int	g_restart_flag;					/* T2R-MAIN: RESTART GATEWAY	*/

#if	defined(ESP_PLATFORM)
#include	"mqtt_client.h"
#define	T2R$MQTT_ESP		1
#elif	defined(T2R_MQTT_MOSQUITTO)
#include	<mosquitto.h>
#define	T2R$MQTT_MOSQ		1
#endif

#define	T2R$K_MQTT_TOPICSZ	(2 * ASC$K_SZ + 16)				/* <prefix>/<id>/status	*/
#define	T2R$K_MQTT_QOS		1
#define	T2R$K_MQTT_ESPSTACK	7168					/* ESP32: 3.1 KB used (QEMU, StarLet 1.12)	*/

#if	defined(T2R$MQTT_ESP) || defined(T2R$MQTT_MOSQ)
static const char	s_mqtt_online [] = "{\"state\":\"online\"}",
			s_mqtt_offline [] = "{\"state\":\"offline\"}";

static char	s_topic_cmd [T2R$K_MQTT_TOPICSZ], s_topic_all [T2R$K_MQTT_TOPICSZ], s_topic_reply [T2R$K_MQTT_TOPICSZ],
		s_topic_status [T2R$K_MQTT_TOPICSZ], s_topic_state [T2R$K_MQTT_TOPICSZ];

static pthread_t	s_state_tid;
static int		s_started;
static int		s_connected;						/* Atomic: the broker has the client now	*/
#endif




#if	defined(T2R$MQTT_ESP) || defined(T2R$MQTT_MOSQ)

static int	s_mqtt_publish (const char *a_topic, const char *a_msg, size_t a_len, int a_retain);



/*
 *   DESCRIPTION: Run a command which has come by MQTT and publish its answer to <base>/reply; an accepted
 *	RESTART GATEWAY raises the flags after the answer.
 *
 *   INPUTS:
 *	a_topic:	The topic it has come by (for the log)
 *	a_msg, a_len:	The JSON object, not NUL-terminated
 *
 *   RETURNS:
 *	STS$K_SUCCESS, STS$K_ERROR - too long or no memory (signalled)
 */
static int	s_mqtt_command (
	const	char	*a_topic,
	const	void	*a_msg,
		size_t	a_len
		)
{
char	*l_req, *l_ans = NULL;							/* The heap: small stacks of ESP32	*/
size_t	l_anslen = 0;
int	l_restart = 0, l_rc;

	if ( a_len > T2R$K_MQTT_REQMAX )
		return	$PUTMSG_FAO(T2R$__MQTTERR, "command", (int) a_len, "too long, dropped");

	if ( !(l_req = malloc(a_len + 1)) )
		return	$PUTMSG_FAO(T2R$__MQTTERR, "malloc", ENOMEM, "no memory");

	memcpy(l_req, a_msg, a_len);
	l_req[a_len] = '\0';

	l_rc = t2r$ctl_json(l_req, a_len, &l_ans, &l_anslen, &l_restart);
	free(l_req);

	if ( !(1 & l_rc) )
		return	$PUTMSG_FAO(T2R$__MQTTERR, "t2r$ctl_json", ENOMEM, "no memory");

	$IFTRACE(g_trace, "MQTT: %.*s -> %s", (int) a_len, (const char *) a_msg, l_ans);

	s_mqtt_publish(s_topic_reply, l_ans, l_anslen, 0);
	free(l_ans);

	/*
	 * The answer is queued (libmosquitto: its loop thread writes it - not while we are in its callback); main()
	 * stops the channel after the flags (t2r$mqtt_stop(): DISCONNECT goes after it), the answer goes out first
	 */
	if ( l_restart )
		{
		$PUTMSG_FAO(T2R$__MQTTCMD, "RESTART GATEWAY", a_topic, STS$K_SUCCESS);

		g_restart_flag = 1;
		g_exit_flag = 1;
		}

	return	STS$K_SUCCESS;
}



/*
 *   DESCRIPTION: A thread: SHOW GATEWAY to <base>/state (retained) every <status> seconds; ends on <g_exit_flag>
 *	or t2r$mqtt_stop().
 *
 *   INPUTS:
 *	a_arg:		Unused
 *
 *   RETURNS:
 *	NULL
 */
static void *	s_mqtt_state (
		void	*a_arg
		)
{
char	l_req [] = "{\"cmd\":\"show gateway\",\"req\":\"state\"}", l_copy [sizeof(l_req)], *l_ans;
size_t	l_anslen;
int	l_restart;

	while ( !g_exit_flag && s_started )
		{
		memcpy(l_copy, l_req, sizeof(l_req));				/* t2r$ctl_json() unescapes in place	*/

		/*
		 * Not while the broker is away: the client library would queue the QoS 1 publications for the whole outage
		 */
		if ( __atomic_load_n(&s_connected, __ATOMIC_RELAXED) && (1 & t2r$ctl_json(l_copy, sizeof(l_copy) - 1, &l_ans, &l_anslen, &l_restart)) )
			{
			s_mqtt_publish(s_topic_state, l_ans, l_anslen, 1);
			free(l_ans);
			}

		for (int i = 0; (i < g_mqtt.status) && !g_exit_flag && s_started; i++)
			sleep(1);
		}

	return	NULL;
}

#endif	/* ESP or mosquitto */



#if	defined(T2R$MQTT_ESP)
/*
 * ESP32: esp-mqtt - its own task does the connection, the reconnects and the callbacks
 */
static esp_mqtt_client_handle_t	s_client;
static char	*s_rxbuf;							/* A command in pieces (> the buffer)	*/
static size_t	s_rxlen;

static int	s_mqtt_publish (
	const	char	*a_topic,
	const	char	*a_msg,
		size_t	a_len,
		int	a_retain
		)
{
int	l_rc;

	if ( 0 > (l_rc = esp_mqtt_client_publish(s_client, a_topic, a_msg, (int) a_len, T2R$K_MQTT_QOS, a_retain)) )
		return	$PUTMSG_FAO(T2R$__MQTTERR, "esp_mqtt_client_publish", l_rc, a_topic);

	return	STS$K_SUCCESS;
}



/*
 *   DESCRIPTION: The events of esp-mqtt: CONNECTED - subscribe, "online"; DISCONNECTED - a message (esp-mqtt
 *	reconnects by itself); DATA - a command, maybe in pieces (gathered up to T2R$K_MQTT_REQMAX).
 */
static void	s_mqtt_event (
		void			*a_arg,
		esp_event_base_t	a_base,
		int32_t			a_id,
		void			*a_data
		)
{
esp_mqtt_event_handle_t	l_ev = a_data;
char	l_topic [T2R$K_MQTT_TOPICSZ];

	switch ( (esp_mqtt_event_id_t) a_id )
		{
		case	MQTT_EVENT_CONNECTED:
			__atomic_store_n(&s_connected, 1, __ATOMIC_RELAXED);
			$PUTMSG_FAO(T2R$__MQTTCONN, &g_mqtt.uri);
			esp_mqtt_client_subscribe(s_client, s_topic_cmd, T2R$K_MQTT_QOS);
			esp_mqtt_client_subscribe(s_client, s_topic_all, T2R$K_MQTT_QOS);
			s_mqtt_publish(s_topic_status, s_mqtt_online, sizeof(s_mqtt_online) - 1, 1);
			break;

		case	MQTT_EVENT_DISCONNECTED:
			__atomic_store_n(&s_connected, 0, __ATOMIC_RELAXED);
			$PUTMSG_FAO(T2R$__MQTTDISC, &g_mqtt.uri, 0);
			break;

		case	MQTT_EVENT_DATA:
			if ( (l_ev->total_data_len > T2R$K_MQTT_REQMAX) || (l_ev->current_data_offset + l_ev->data_len > T2R$K_MQTT_REQMAX) )
				{
				if ( !l_ev->current_data_offset )
					$PUTMSG_FAO(T2R$__MQTTERR, "command", l_ev->total_data_len, "too long, dropped");
				break;
				}

			if ( !s_rxbuf && !(s_rxbuf = malloc(T2R$K_MQTT_REQMAX)) )
				break;

			memcpy(s_rxbuf + l_ev->current_data_offset, l_ev->data, (size_t) l_ev->data_len);
			s_rxlen = (size_t) (l_ev->current_data_offset + l_ev->data_len);

			if ( s_rxlen < (size_t) l_ev->total_data_len )
				break;						/* The rest comes in the next events	*/

			snprintf(l_topic, sizeof(l_topic), "%.*s", l_ev->topic_len > 0 ? l_ev->topic_len : 0, l_ev->topic ? l_ev->topic : "");
			s_mqtt_command(l_topic, s_rxbuf, s_rxlen);
			break;

		case	MQTT_EVENT_ERROR:
			$PUTMSG_FAO(T2R$__MQTTERR, "esp-mqtt", l_ev->error_handle ? l_ev->error_handle->error_type : -1, "an error event");
			break;

		default:
			break;
		}
}



static int	s_mqtt_connect (void)
{
esp_mqtt_client_config_t l_cfg = {
	.broker.address.uri = $ASCPTR(&g_mqtt.uri),
	.credentials.client_id = $ASCPTR(&g_mqtt.id),
	.credentials.username = $ASCLEN(&g_mqtt.user) ? $ASCPTR(&g_mqtt.user) : NULL,
	.credentials.authentication.password = $ASCLEN(&g_mqtt.pass) ? $ASCPTR(&g_mqtt.pass) : NULL,
	.session.keepalive = g_mqtt.keepalive,
	.task.stack_size = T2R$K_MQTT_ESPSTACK,					/* The commands run in its task	*/
	.session.last_will = {.topic = s_topic_status, .msg = s_mqtt_offline, .msg_len = sizeof(s_mqtt_offline) - 1,
		.qos = T2R$K_MQTT_QOS, .retain = 1},
	};
esp_err_t l_rc;

	if ( !(s_client = esp_mqtt_client_init(&l_cfg)) )
		return	$PUTMSG_FAO(T2R$__MQTTERR, "esp_mqtt_client_init", -1, "the broker of MQTTSTART");

	esp_mqtt_client_register_event(s_client, MQTT_EVENT_ANY, s_mqtt_event, NULL);

	if ( ESP_OK != (l_rc = esp_mqtt_client_start(s_client)) )
		return	$PUTMSG_FAO(T2R$__MQTTERR, "esp_mqtt_client_start", l_rc, "the broker of MQTTSTART");

	return	STS$K_SUCCESS;
}



static void	s_mqtt_disconnect (void)
{
	s_mqtt_publish(s_topic_status, s_mqtt_offline, sizeof(s_mqtt_offline) - 1, 1);
	esp_mqtt_client_stop(s_client);
	esp_mqtt_client_destroy(s_client);
	s_client = NULL;
}



#elif	defined(T2R$MQTT_MOSQ)
/*
 * Linux: libmosquitto - its thread (mosquitto_loop_start()) does the connection, the reconnects and the callbacks
 */
static struct mosquitto	*s_mosq;
static char	s_host [ASC$K_SZ];
static int	s_port = 1883;

static int	s_mqtt_publish (
	const	char	*a_topic,
	const	char	*a_msg,
		size_t	a_len,
		int	a_retain
		)
{
int	l_rc;

	if ( MOSQ_ERR_SUCCESS != (l_rc = mosquitto_publish(s_mosq, NULL, a_topic, (int) a_len, a_msg, T2R$K_MQTT_QOS, a_retain)) )
		return	$PUTMSG_FAO(T2R$__MQTTERR, "mosquitto_publish", l_rc, mosquitto_strerror(l_rc));

	return	STS$K_SUCCESS;
}

static void	s_mosq_connect (struct mosquitto *a_mosq, void *a_arg, int a_rc)
{
	if ( a_rc )
		{
		$PUTMSG_FAO(T2R$__MQTTERR, "connect", a_rc, mosquitto_connack_string(a_rc));
		return;
		}

	__atomic_store_n(&s_connected, 1, __ATOMIC_RELAXED);
	$PUTMSG_FAO(T2R$__MQTTCONN, &g_mqtt.uri);
	mosquitto_subscribe(a_mosq, NULL, s_topic_cmd, T2R$K_MQTT_QOS);
	mosquitto_subscribe(a_mosq, NULL, s_topic_all, T2R$K_MQTT_QOS);
	s_mqtt_publish(s_topic_status, s_mqtt_online, sizeof(s_mqtt_online) - 1, 1);
}

static void	s_mosq_disconnect (struct mosquitto *a_mosq, void *a_arg, int a_rc)
{
	__atomic_store_n(&s_connected, 0, __ATOMIC_RELAXED);

	if ( a_rc && s_started )						/* 0: by mosquitto_disconnect()	*/
		$PUTMSG_FAO(T2R$__MQTTDISC, &g_mqtt.uri, a_rc);
}

static void	s_mosq_message (struct mosquitto *a_mosq, void *a_arg, const struct mosquitto_message *a_msg)
{
	s_mqtt_command(a_msg->topic, a_msg->payload, (size_t) a_msg->payloadlen);
}



/*
 *   DESCRIPTION: mqtt://host[:port] -> s_host, s_port (no TLS here: mqtts:// is refused).
 *
 *   RETURNS:
 *	STS$K_SUCCESS, T2R$__MQTTURI
 */
static int	s_mqtt_uri (void)
{
const char *l_p = $ASCPTR(&g_mqtt.uri), *l_colon;
size_t	l_len;

	if ( !strncmp(l_p, "mqtt://", 7) )
		l_p += 7;
	else if ( strstr(l_p, "://") )
		return	$PUTMSG_FAO(T2R$__MQTTURI, &g_mqtt.uri);

	l_len = (l_colon = strchr(l_p, ':')) ? (size_t) (l_colon - l_p) : strlen(l_p);

	if ( !l_len || (l_len >= sizeof(s_host)) || (l_colon && ((s_port = atoi(l_colon + 1)) <= 0 || s_port > 65535)) )
		return	$PUTMSG_FAO(T2R$__MQTTURI, &g_mqtt.uri);

	memcpy(s_host, l_p, l_len);
	s_host[l_len] = '\0';

	return	STS$K_SUCCESS;
}



static int	s_mqtt_connect (void)
{
int	l_rc;

	if ( !(1 & (l_rc = s_mqtt_uri())) )
		return	l_rc;

	mosquitto_lib_init();

	if ( !(s_mosq = mosquitto_new($ASCPTR(&g_mqtt.id), true, NULL)) )
		return	$PUTMSG_FAO(T2R$__MQTTERR, "mosquitto_new", errno, "no memory or a bad client id");

	if ( $ASCLEN(&g_mqtt.user) )
		mosquitto_username_pw_set(s_mosq, $ASCPTR(&g_mqtt.user), $ASCLEN(&g_mqtt.pass) ? $ASCPTR(&g_mqtt.pass) : NULL);

	mosquitto_will_set(s_mosq, s_topic_status, sizeof(s_mqtt_offline) - 1, s_mqtt_offline, T2R$K_MQTT_QOS, true);
	mosquitto_reconnect_delay_set(s_mosq, 1, 30, true);
	mosquitto_connect_callback_set(s_mosq, s_mosq_connect);
	mosquitto_disconnect_callback_set(s_mosq, s_mosq_disconnect);
	mosquitto_message_callback_set(s_mosq, s_mosq_message);

	/*
	 * An absent broker is not fatal: the loop of libmosquitto connects when it is there.
	 *
	 * macOS: unthreaded, connect_async() writes CONNECT at once to the socket whose connect() is still in progress -
	 * ENOTCONN there (Linux: EAGAIN), which libmosquitto 2.0 takes as a failure (it lets only Windows' WSAENOTCONN
	 * pass) and the client never connects. "Threaded" for the call, the packet is queued for the loop's thread.
	 */
#ifdef	__APPLE__
	mosquitto_threaded_set(s_mosq, true);
#endif
	if ( MOSQ_ERR_SUCCESS != (l_rc = mosquitto_connect_async(s_mosq, s_host, s_port, g_mqtt.keepalive)) )
		$PUTMSG_FAO(T2R$__MQTTERR, "mosquitto_connect_async", l_rc, mosquitto_strerror(l_rc));
#ifdef	__APPLE__
	mosquitto_threaded_set(s_mosq, false);				/* mosquitto_loop_start() wants it so */
#endif

	if ( MOSQ_ERR_SUCCESS != (l_rc = mosquitto_loop_start(s_mosq)) )
		return	$PUTMSG_FAO(T2R$__MQTTERR, "mosquitto_loop_start", l_rc, mosquitto_strerror(l_rc));

	return	STS$K_SUCCESS;
}



static void	s_mqtt_disconnect (void)
{
	s_mqtt_publish(s_topic_status, s_mqtt_offline, sizeof(s_mqtt_offline) - 1, 1);
	mosquitto_disconnect(s_mosq);
	mosquitto_loop_stop(s_mosq, false);
	mosquitto_destroy(s_mosq);
	mosquitto_lib_cleanup();
	s_mosq = NULL;
}

#endif	/* ESP / mosquitto */



/*
 *   DESCRIPTION: Start the MQTT channel when <mqtt> is in the settings: the topics, the client (it connects and
 *	reconnects by itself, an absent broker is not fatal), the thread of the periodic state.
 *
 *   IMPLICIT INPUTS:
 *	g_mqtt
 *
 *   RETURNS:
 *	STS$K_SUCCESS - started or not configured; a failure is signalled, the gateway goes on without MQTT
 */
int	t2r$mqtt_start (void)
{
	if ( !g_mqtt.enabled )
		return	STS$K_SUCCESS;

#if	defined(T2R$MQTT_ESP) || defined(T2R$MQTT_MOSQ)
int	l_rc;

	if ( strpbrk($ASCPTR(&g_mqtt.prefix), "/+#") || strpbrk($ASCPTR(&g_mqtt.id), "/+#") )	/* One topic level each, no wildcard */
		return	$PUTMSG_FAO(T2R$__MQTTERR, "t2r$mqtt_start", EINVAL, "<prefix> and <id> may not have '/', '+', '#'");

	snprintf(s_topic_cmd, sizeof(s_topic_cmd), "%s/%s/cmd", $ASCPTR(&g_mqtt.prefix), $ASCPTR(&g_mqtt.id));
	snprintf(s_topic_all, sizeof(s_topic_all), "%s/all/cmd", $ASCPTR(&g_mqtt.prefix));
	snprintf(s_topic_reply, sizeof(s_topic_reply), "%s/%s/reply", $ASCPTR(&g_mqtt.prefix), $ASCPTR(&g_mqtt.id));
	snprintf(s_topic_status, sizeof(s_topic_status), "%s/%s/status", $ASCPTR(&g_mqtt.prefix), $ASCPTR(&g_mqtt.id));
	snprintf(s_topic_state, sizeof(s_topic_state), "%s/%s/state", $ASCPTR(&g_mqtt.prefix), $ASCPTR(&g_mqtt.id));

	$PUTMSG_FAO(T2R$__MQTTSTART, &g_mqtt.uri, &g_mqtt.id, &g_mqtt.prefix, &g_mqtt.id);

	if ( !(1 & (l_rc = s_mqtt_connect())) )
		return	l_rc;

	s_started = 1;

	if ( g_mqtt.status && (l_rc = pthread_create(&s_state_tid, NULL, s_mqtt_state, NULL)) )
		$PUTMSG_FAO(T2R$__MQTTERR, "pthread_create", l_rc, "state");

	return	STS$K_SUCCESS;
#else
	return	$PUTMSG_FAO(T2R$__MQTTOFF);
#endif
}



/*
 *   DESCRIPTION: Stop the MQTT channel: "offline" to <base>/status, the client is gone, the state thread is joined.
 *
 *   RETURNS:
 *	STS$K_SUCCESS
 */
int	t2r$mqtt_stop (void)
{
#if	defined(T2R$MQTT_ESP) || defined(T2R$MQTT_MOSQ)
	if ( !s_started )
		return	STS$K_SUCCESS;

	s_started = 0;

	if ( g_mqtt.status )
		pthread_join(s_state_tid, NULL);

	s_mqtt_disconnect();
#endif

	return	STS$K_SUCCESS;
}
