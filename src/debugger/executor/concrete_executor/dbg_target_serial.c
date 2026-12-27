/*
 *  TOPPERS athrill
 *     Athrill is a CPU emulator. Athrill was developed to easily
 *     execute and debug embedded programs on virtual microcomputer.
 *
 *  Copyright (C) 2019 by Center for Embedded Computing Systems
 *                          Graduate School of Informatics, Nagoya Univ., JAPAN
 *  Copyright (C) 2019 by ESM, Inc.
 *
 *
 *  上記著作権者は，以下の(1)〜(4)の条件を満たす場合に限り，本ソフトウェ
 *  ア（本ソフトウェアを改変したものを含む．以下同じ）を使用・複製・改
 *  変・再配布（以下，利用と呼ぶ）することを無償で許諾する．
 *  (1) 本ソフトウェアをソースコードの形で利用する場合には，上記の著作
 *      権表示，この利用条件および下記の無保証規定が，そのままの形でソー
 *      スコード中に含まれていること．
 *  (2) 本ソフトウェアを，ライブラリ形式など，他のソフトウェア開発に使
 *      用できる形で再配布する場合には，再配布に伴うドキュメント（利用
 *      者マニュアルなど）に，上記の著作権表示，この利用条件および下記
 *      の無保証規定を掲載すること．
 *  (3) 本ソフトウェアを，機器に組み込むなど，他のソフトウェア開発に使
 *      用できない形で再配布する場合には，次のいずれかの条件を満たすこ
 *      と．
 *    (a) 再配布に伴うドキュメント（利用者マニュアルなど）に，上記の著
 *        作権表示，この利用条件および下記の無保証規定を掲載すること．
 *    (b) 再配布の形態を，別に定める方法によって，TOPPERSプロジェクトに
 *        報告すること．
 *  (4) 本ソフトウェアの利用により直接的または間接的に生じるいかなる損
 *      害からも，上記著作権者およびTOPPERSプロジェクトを免責すること．
 *      また，本ソフトウェアのユーザまたはエンドユーザからのいかなる理
 *      由に基づく請求からも，上記著作権者およびTOPPERSプロジェクトを
 *      免責すること．
 *
 *  本ソフトウェアは，無保証で提供されているものである．上記著作権者お
 *  よびTOPPERSプロジェクトは，本ソフトウェアに関して，特定の使用目的
 *  に対する適合性も含めて，いかなる保証も行わない．また，本ソフトウェ
 *  アの利用により直接的または間接的に生じたいかなる損害に関しても，そ
 *  の責任を負わない．
 *
 *  $Id$
 */
#include "concrete_executor/target/dbg_target_serial.h"
#include "target/target_os_api.h"
#include <stdio.h>
#include "device.h"
#include "athrill_machine_thread.h"
#include "target_console_input.h"



Std_ReturnType dbg_serial_in(uint8 channel, uint8 data)
{
	DbgSerialFifoType *fifo;
	if (channel >= DBG_SERIAL_CHANNEL_NUM) {
		return STD_E_INVALID;
	}
	//printf("dbg_serial_in:channel=%d data=%c\n", channel, data);
	fifo = &virtual_cpu.target_state.device.debugger.fifo[channel];
	if (fifo->count >= DBG_SERIAL_BUFFER_SIZE) {
		return STD_E_LIMIT;
	}
	fifo->buffer[fifo->write_off] = data;

	fifo->count++;
	fifo->write_off++;
	if (fifo->write_off >= DBG_SERIAL_BUFFER_SIZE) {
		fifo->write_off = 0U;
	}
	return STD_E_OK;
}


bool dbg_serial_getchar(uint8 channel, uint8 *data)
{
	Rh850DebuggerStateType *debugger = &virtual_cpu.target_state.device.debugger;
	DbgSerialFifoType *fifo;
	if (channel >= DBG_SERIAL_CHANNEL_NUM) {
		return FALSE;
	}

	fifo = &debugger->fifo[channel];
	if (fifo->count == 0U) {
		if (channel != 1U || !debugger->console_pending) {
			return FALSE;
		}
		debugger->console_pending = cpuemu_console_input_read(0U, data);
		return debugger->console_pending;
	}
	*data = fifo->buffer[fifo->read_off];

	fifo->count--;
	fifo->read_off++;
	if (fifo->read_off >= DBG_SERIAL_BUFFER_SIZE) {
		fifo->read_off = 0U;
	}
	return TRUE;
}

bool dbg_serial_putchar(uint8 channel, uint8 data)
{
	return athrill_machine_console_write(virtual_cpu.target_state.device.machine, channel, data) == 0;
}

std_bool target_console_input_supported(void)
{
	return TRUE;
}

void target_console_input_arrived(void)
{
	virtual_cpu.target_state.device.debugger.console_pending = TRUE;
}

/*
 * file
 */

//static Std_ReturnType file_write(SerialFileWriterType *wfile, char c);
//static Std_ReturnType file_read(SerialFileReaderType *rfile, char *c);
static void file_cache_flush(uint8 channel, SerialFileWriterType *wfile);
static Std_ReturnType file_cache_write(uint8 channel, SerialFileWriterType *wfile, char c);
static Std_ReturnType file_cache_read(uint8 channel, SerialFileReaderType *rfile, char *c);
static Std_ReturnType file_cache_load(uint8 channel, SerialFileReaderType *rfile);

bool dbg_serial_getchar_file(uint8 channel, uint8 *data)
{
	char c;
#if 0
	if (file_read(&virtual_cpu.target_state.device.debugger.file.in, &c) != STD_E_OK) {
		return FALSE;
	}
#else
	if (file_cache_read(channel, &virtual_cpu.target_state.device.debugger.file.in, &c) != STD_E_OK) {
		return FALSE;
	}
#endif
	else {
		*data = c;
	}
	//printf("getchar=0x%x\n", c);
	//fflush(stdout);
	return TRUE;
}
bool dbg_serial_putchar_file(uint8 channel, uint8 data)
{
	char c = data;
#if 0
	if (file_write(&virtual_cpu.target_state.device.debugger.file.out, c) != STD_E_OK) {
		return FALSE;
	}
#else
	if (file_cache_write(channel, &virtual_cpu.target_state.device.debugger.file.out, c) != STD_E_OK) {
		return FALSE;
	}
#endif
	return TRUE;
}
void dbg_serial_flush_file(uint8 channel)
{
	file_cache_flush(channel, &virtual_cpu.target_state.device.debugger.file.out);
	file_cache_load(channel, &virtual_cpu.target_state.device.debugger.file.in);
	//printf("dbg_serial_flush_file:channel=%d\n", channel);

	return;
}
/*
 * static
 */
#include "cpuemu_ops.h"
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>

#define SERIAL_IN_FILENAME		"serial_out.txt"
#define SERIAL_OUT_FILENAME		"serial_in.txt"


static void file_pathset(SerialFileType *file, const char* filename, int filenamelen)
{
	Std_ReturnType ret;
	char *path;
	int pathlen = 0;
	if (file->isset >= 0) {
		return;
	}

	ret = cpuemu_get_devcfg_string("SERIAL_FILE_PATH", &path);
	if (ret != STD_E_OK) {
		printf("WARNING:can not find SERIAL_FILE_PATH on device_file\n");
	}

	pathlen = strlen(path);
	file->isset = 1;
	memset(file->path, 0, 4096);
	if (pathlen > 0) {
		memcpy(file->path, path, pathlen);
		file->path[pathlen] = '/';
		memcpy(&file->path[pathlen + 1], filename, filenamelen);
#ifndef OS_LINUX
		if (file->path[0] == '/') {
			file->path[0] = file->path[1];
			file->path[1] = ':';
		}
#endif /* OS_LINUX */
	}
	else {
		memcpy(&file->path, filename, filenamelen);
	}
	return;
}

static void my_file_wopen(SerialFileWriterType *wfile)
{
	int err;
	struct stat buf;

	if (wfile->file.fd >= 0) {
		return;
	}
	file_pathset(&wfile->file, SERIAL_OUT_FILENAME, strlen(SERIAL_OUT_FILENAME));
	wfile->file.fd = target_os_api_open_w(wfile->file.path);
	if (wfile->file.fd < 0) {
		printf("file open error:%s\n", wfile->file.path);
		exit(1);
	}
	err = fstat(wfile->file.fd, &buf);
	if (err < 0) {
		printf("fstat error:%s\n", wfile->file.path);
		exit(1);
	}
	wfile->write_off = buf.st_size;

	return;
}
static void my_file_ropen(SerialFileReaderType *rfile)
{
	int err;
	struct stat buf;

	if (rfile->file.fd >= 0) {
		return;
	}
	file_pathset(&rfile->file, SERIAL_IN_FILENAME, strlen(SERIAL_IN_FILENAME));
	rfile->file.fd = target_os_api_open_r(rfile->file.path);
	if (rfile->file.fd < 0) {
		printf("file open error:%s errno=%d\n", rfile->file.path, errno);
		exit(1);
	}
	err = fstat(rfile->file.fd, &buf);
	if (err < 0) {
		printf("fstat error:%s\n", rfile->file.path);
		exit(1);
	}
	rfile->read_off = buf.st_size;

	return;
}
#if 0

static Std_ReturnType file_read(SerialFileReaderType *rfile, char *c)
{
	int err;
	struct stat buf;

	file_ropen(rfile);

	err = fstat(rfile->file.fd, &buf);
	if (err < 0) {
		printf("fstat error:%s\n", rfile->file.path);
		exit(1);
	}

	if (rfile->read_off >= buf.st_size) {
		return STD_E_NOENT;
	}

	err = lseek(rfile->file.fd, rfile->read_off, SEEK_SET);
	if (err < 0) {
		printf("lseek error:%s\n", rfile->file.path);
		exit(1);
	}
	err = read(rfile->file.fd, c, 1);
	if (err < 0) {
		printf("read error:%s\n", rfile->file.path);
		exit(1);
	}
	rfile->read_off++;

	return STD_E_OK;
}
static Std_ReturnType file_write(SerialFileWriterType *wfile, char c)
{
	int err;
	struct stat buf;

	file_wopen(wfile);

	err = fstat(wfile->file.fd, &buf);
	if (err < 0) {
		printf("fstat error:%s\n", wfile->file.path);
		exit(1);
	}
	err = lseek(wfile->file.fd, wfile->write_off, SEEK_SET);
	if (err < 0) {
		printf("lseek error:%s\n", wfile->file.path);
		exit(1);
	}

	err = write(wfile->file.fd, &c, 1);
	if (err != 1) {
		printf("write error:%s\n", wfile->file.path);
		exit(1);
	}
	wfile->write_off++;

	err = close(wfile->file.fd);
	if (err < 0) {
		printf("lseek error:%s\n", wfile->file.path);
		exit(1);
	}
	wfile->file.fd = -1;
	return STD_E_OK;
}
#endif



static void file_cache_flush(uint8 channel, SerialFileWriterType *wfile)
{
	Rh850DebuggerStateType *cache = &virtual_cpu.target_state.device.debugger;
	int err;
	struct stat buf;

	if (cache->write_cache[channel].count == 0) {
		return;
	}
	else if (cache->write_cache[channel].count < 128) {
		cache->write_cache[channel].wcheck_count++;
		if (cache->write_cache[channel].wcheck_count < 10000) {
			return;
		}
		else {
			cache->write_cache[channel].wcheck_count = 0;
		}
	}

	my_file_wopen(wfile);

	err = fstat(wfile->file.fd, &buf);
	if (err < 0) {
		printf("fstat error:%s\n", wfile->file.path);
		exit(1);
	}
	err = lseek(wfile->file.fd, wfile->write_off, SEEK_SET);
	if (err < 0) {
		printf("lseek error:%s\n", wfile->file.path);
		exit(1);
	}

	err = write(wfile->file.fd, (char*)cache->write_cache[channel].buffer, cache->write_cache[channel].count);
	if (err != cache->write_cache[channel].count) {
		printf("write error:%s\n", wfile->file.path);
		exit(1);
	}
	//printf("flush_size=%d\n", cache->write_cache[channel].count);
	cache->write_cache[channel].count = 0;
	cache->write_cache[channel].off = 0;
	wfile->write_off++;

	err = close(wfile->file.fd);
	if (err < 0) {
		printf("lseek error:%s\n", wfile->file.path);
		exit(1);
	}
	wfile->file.fd = -1;
	return;
}

static Std_ReturnType file_cache_load(uint8 channel, SerialFileReaderType *rfile)
{
	Rh850DebuggerStateType *cache = &virtual_cpu.target_state.device.debugger;
	int err;
	int read_size;
	int cache_size;
	int fread_size;
	int off;
	struct stat buf;

	if (cache->read_cache[channel].count > 0) {
		return STD_E_OK;
	} else {
		cache->read_cache[channel].rcheck_count++;
		if (cache->read_cache[channel].rcheck_count < 100) {
			return STD_E_NOENT;
		}
		else {
			cache->read_cache[channel].rcheck_count = 0;
		}
	}

	my_file_ropen(rfile);

	err = fstat(rfile->file.fd, &buf);
	if (err < 0) {
		printf("fstat error:%s\n", rfile->file.path);
		exit(1);
	}

	if (rfile->read_off >= buf.st_size) {
		return STD_E_NOENT;
	}
	fread_size = buf.st_size - rfile->read_off;

	err = lseek(rfile->file.fd, rfile->read_off, SEEK_SET);
	if (err < 0) {
		printf("lseek error:%s\n", rfile->file.path);
		exit(1);
	}
	if (cache->read_cache[channel].off >= DBG_SERIAL_CACHE_BUFFER_SIZE) {
		cache->read_cache[channel].off = 0;
	}

	off = cache->read_cache[channel].off;
	cache_size = DBG_SERIAL_CACHE_BUFFER_SIZE - off;
	if (cache_size > fread_size) {
		read_size = fread_size;
	}
	else {
		read_size = cache_size;
	}
	if (read_size == 0) {
		return STD_E_NOENT;
	}

	err = read(rfile->file.fd, (char*)&cache->read_cache[channel].buffer[off], read_size);
	if (err <= 0) {
		//TODO printf("read error:%s err=%d errno=%d size=%d off=%d read_size=%d\n", rfile->file.path, err, errno, buf.st_size, rfile->read_off, read_size);
		exit(1);
	}
	rfile->read_off += err;
	cache->read_cache[channel].count += err;

	return STD_E_OK;
}
static Std_ReturnType file_cache_write(uint8 channel, SerialFileWriterType *wfile, char c)
{
	Rh850DebuggerStateType *cache = &virtual_cpu.target_state.device.debugger;
	uint32 off = cache->write_cache[channel].off;
	if (cache->write_cache[channel].count == DBG_SERIAL_CACHE_BUFFER_SIZE) {
		file_cache_flush(channel, wfile);
	}
	cache->write_cache[channel].buffer[off] = c;
	cache->write_cache[channel].count++;
	cache->write_cache[channel].off++;
	//printf("file_cache_write:c=%c\n", c);
	return STD_E_OK;
}

static Std_ReturnType file_cache_read(uint8 channel, SerialFileReaderType *rfile, char *c)
{
	Rh850DebuggerStateType *cache = &virtual_cpu.target_state.device.debugger;
	uint32 off = cache->read_cache[channel].off;
	if (cache->read_cache[channel].count == 0) {
		return STD_E_NOENT;
	}
	*c = cache->read_cache[channel].buffer[off];
	cache->read_cache[channel].count--;
	cache->read_cache[channel].off++;
	if (off >= DBG_SERIAL_CACHE_BUFFER_SIZE) {
		off = 0;
	}
	return STD_E_OK;
}


void dbg_serial_destroy(Rh850DebuggerStateType *debugger)
{
	if (debugger->file.in.file.fd >= 0) {
		close(debugger->file.in.file.fd);
		debugger->file.in.file.fd = -1;
	}
	if (debugger->file.out.file.fd >= 0) {
		close(debugger->file.out.file.fd);
		debugger->file.out.file.fd = -1;
	}
	dbg_serial_destroy_tcp(debugger);
}
