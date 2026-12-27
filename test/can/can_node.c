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
/* Build with -DCAN_SENDER for ECU 1 and without it for ECU 2. */
#define REG8(address) (*(volatile unsigned char *)(address))
#define REG32(address) (*(volatile unsigned int *)(address))
#define CAN(offset) REG32(0xffd00000U + (offset))

static void put(char value)
{
	while (REG8(0xffce2052U) & 0x10U) {
	}
	REG8(0xffce2064U) = value;
}

static void print_count(char direction, unsigned count)
{
	put(direction);
	put(' ');
	for (int shift = 28; shift >= 0; shift -= 4) {
		unsigned digit = (count >> shift) & 15U;
		put(digit < 10U ? '0' + digit : 'a' + digit - 10U);
	}
	put('\r');
	put('\n');
}

static void init(void)
{
	REG8(0xffce204eU) = 1;
	REG8(0xffce2060U) = 1;
	CAN(0x88) = 1;
	CAN(0x04) = 1;
	CAN(0x84) = 16;
	CAN(0x00) = 0x003a0001U;
	CAN(0x9c) = 1U << 24;
	CAN(0x98) = 0x100;
	CAN(0x500) = 2;
	CAN(0x504) = 0xc00007ffU;
	CAN(0x508) = 0;
	CAN(0x50c) = 0x100;
	CAN(0x98) = 0;
	CAN(0x118) = 0x1200;
	CAN(0x400) = 0x200;
	CAN(0x3a0) = 0x2f00;
	CAN(0x88) = 0;
	CAN(0x04) = 0;
	while (!(CAN(0x08) & 0x80U)) {
	}
	CAN(0x118) |= 1;
	CAN(0x400) |= 1;
	CAN(0x3a0) |= 1;
}

int main(void)
{
	init();
	for (unsigned count = 0; count < 32U; count++) {
#ifdef CAN_SENDER
		CAN(0x10f0) = 0x20000002U;
		CAN(0x10f4) = 0x40000000U | (count << 16);
		CAN(0x10f8) = count;
		CAN(0x3e0) = 0xff;
		while (CAN(0x420) & 1U) {
		}
		if ((CAN(0x1800) >> 8) != count) {
			put('!');
			return 1;
		}
		CAN(0x440) = 0xff;
		CAN(0x420) = 0;
		print_count('T', count);
#else
		while (CAN(0x178) & 1U) {
		}
		unsigned value = CAN(0xe88);
		if (CAN(0xe80) != 2 || (CAN(0xe84) >> 28) != 4 || value != count) {
			put('!');
			return 1;
		}
		CAN(0x1d8) = 0xff;
		CAN(0x178) = 0;
		print_count('R', value);
#endif
	}
	return 0;
}
