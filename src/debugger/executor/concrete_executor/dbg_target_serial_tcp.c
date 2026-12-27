#include "concrete_executor/target/dbg_target_serial.h"
#include "tcp/tcp_server.h"
#include "tcp/tcp_connection.h"
#include "device.h"
#include <stdio.h>
#include <stdlib.h>
#ifdef OS_LINUX
#include <poll.h>
#include <sys/socket.h>
#endif

typedef struct DbgSerialTcp {
	TcpServerType server;
	TcpConnectionType connection;
} DbgSerialTcpType;

Std_ReturnType dbg_serial_init_tcp(uint8 channel_num)
{
	Rh850DebuggerStateType *debugger = &virtual_cpu.target_state.device.debugger;
	debugger->tcp = calloc(channel_num, sizeof(DbgSerialTcpType));
	if (debugger->tcp == NULL) {
		return STD_E_INVALID;
	}
	debugger->channel_num = channel_num;
	for (uint8 i = 0; i < channel_num; i++) {
		debugger->tcp[i].server.socket.fd = -1;
		debugger->tcp[i].connection.socket.fd = -1;
	}
	return STD_E_OK;
}

Std_ReturnType dbg_serial_open_tcp(uint8 channel, uint32 server_portno)
{
	Rh850DebuggerStateType *debugger = &virtual_cpu.target_state.device.debugger;
	TcpServerConfigType config = { .server_port = server_portno };
	return tcp_server_create(&config, &debugger->tcp[channel].server);
}

void dbg_serial_destroy_tcp(Rh850DebuggerStateType *debugger)
{
	for (uint8 i = 0; i < debugger->channel_num; i++) {
		tcp_connection_close(&debugger->tcp[i].connection);
		tcp_server_close(&debugger->tcp[i].server);
	}
	free(debugger->tcp);
	debugger->tcp = NULL;
	debugger->channel_num = 0;
}

/* The CPU thread owns the sockets. Polling keeps teardown independent of a peer. */
static bool connected(DbgSerialTcpType *tcp)
{
	if (tcp->connection.connected) {
		return TRUE;
	}
#ifdef OS_LINUX
	struct pollfd listener = { .fd = tcp->server.socket.fd, .events = POLLIN };
	if (poll(&listener, 1, 0) <= 0 || !(listener.revents & POLLIN)) {
		return FALSE;
	}
#else
	fd_set ready;
	struct timeval timeout = { 0, 0 };
	FD_ZERO(&ready);
	FD_SET(tcp->server.socket.fd, &ready);
	if (select(0, &ready, NULL, NULL, &timeout) <= 0) {
		return FALSE;
	}
#endif
	if (tcp_server_accept(&tcp->server, &tcp->connection) != STD_E_OK) {
		return FALSE;
	}
#ifdef SO_NOSIGPIPE
	int enabled = 1;
	setsockopt(tcp->connection.socket.fd, SOL_SOCKET, SO_NOSIGPIPE, &enabled, sizeof(enabled));
#endif
	return TRUE;
}

bool dbg_serial_getchar_tcp(uint8 channel, uint8 *data)
{
	DbgSerialTcpType *tcp = &virtual_cpu.target_state.device.debugger.tcp[channel];
	uint32 size;
	if (!connected(tcp)) {
		return FALSE;
	}
	do {
		if (tcp_connection_receive_nblk(&tcp->connection, (char *)data, 1U, &size) != STD_E_OK) {
			if (!tcp->connection.connected) {
				tcp_connection_close(&tcp->connection);
			}
			return FALSE;
		}
	} while (*data == '\r');
	return TRUE;
}

bool dbg_serial_putchar_tcp(uint8 channel, uint8 data)
{
	DbgSerialTcpType *tcp = &virtual_cpu.target_state.device.debugger.tcp[channel];
	uint32 size;
	if (!connected(tcp)) {
		return FALSE;
	}
	if (tcp_connection_send_nblk(&tcp->connection, (char *)&data, 1U, &size) != STD_E_OK) {
		if (!tcp->connection.connected) {
			tcp_connection_close(&tcp->connection);
		}
		return FALSE;
	}
	return TRUE;
}
