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
#ifndef _INTC_H_
#define _INTC_H_

#include "intc_config.h"
#include "intc_target.h"
#include "list.h"

typedef enum {
	ExceptionRequestStatus_PENDING = 0,
	ExceptionRequestStatus_RUNNABLE,
	ExceptionRequestStatus_RUNNING,
	ExceptionRequestStatus_WAITING,
	ExceptionRequestStatus_Num,
} ExceptionRequestStatusType;

typedef struct {
	const ExceptionType 			*req;
	ExceptionRequestStatusType	status;
	uint32						coreId; // for multi core
	uint32						exno;
	uint32						intno; // for EIINTn
	uint32						priority_degree;
} ExceptionRequestDataType;

typedef ListEntryType(ExceptionRequestEntryType, ExceptionRequestDataType) ExceptionRequestEntryType;
typedef ListHeadType(ExceptionRequestEntryType) ExceptionRequestHeaderType;

typedef struct {
	/*
	   * 発生した例外実行待ちキュー(優先レベル毎)
	 */
	ExceptionRequestHeaderType 	pending;
} ExceptionRequestQueueType;


typedef struct {
	ExceptionRequestHeaderType 	pending;
} UserIntrRequestQueueType;

typedef struct ExceptionController {
	/*
	 * CPU
	 */
	TargetCoreType				*cpu;
	/*
	   * 現在実行中の例外
	 */
	ExceptionRequestEntryType 	*current_exception;
	/*
	   *  例外実行待ちキュー
	 */
	ExceptionRequestQueueType 	exception_queue[IntcPriorityLevel_Num];

	/*
	 * user exception
	 */
	UserIntrRequestQueueType	user_queue;
} ExceptionControllerType;



/* A running exception stays in its queue until the return instruction. */
static inline void intc_enqueue(ExceptionRequestHeaderType *queue, ExceptionRequestEntryType *req)
{
	ListEntry_AddEntry(queue, req);
	virtual_cpu.target_state.device.intc.pending++;
}

static inline void intc_dequeue(ExceptionRequestHeaderType *queue, ExceptionRequestEntryType *req)
{
	ListEntry_RemoveEntry(queue, req);
	ListEntry_Free(queue, req);
	virtual_cpu.target_state.device.intc.pending--;
}

//#define DEBUG_INTC
#ifdef DEBUG_INTC
#define DBG_PRINTF(arg)	printf arg
#else
#define DBG_PRINTF(arg)
#endif


#endif /* _INTC_H_ */
