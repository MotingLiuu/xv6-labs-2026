//
// A driver for qemu's "tulip" DEC 21143 NIC.
//
// see: Digital Semiconductor 21143 PCI/CardBus 10/100-Mb/s Ethernet
//      LAN Controller Hardware Reference Manual
//

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"
#include "spinlock.h"
#include "proc.h"
#include "defs.h"

#define DES_NUM 16
#define BUF_LEN 1020
#define TDE_OWN 31

#define CSR6_MBO 25 // Must Be One，必须置 1
#define CSR6_ST 13 // 启动或停止 TX 引擎
#define CSR6_PR 6 // Promiscuous Mode，混杂模式
#define CSR6_SR 1 // 启动或停止 RX 引擎

#define CSR7_NIE 16
#define CSR7_AIE 15
#define CSR7_RUE 7
#define CSR7_RIE 6
#define CSR7_TUE 2
#define CSR7_TIE 0

struct tulip_des {
  uint32 status;
  uint32 control;
  uint32 buf1;
  uint32 buf2;
};

struct tulip_des tx_array[DES_NUM];
struct tulip_des rx_array[DES_NUM];

void
wreg(volatile uint64 *csrs,int index, uint32 value) {
  *(volatile char *)(csrs + index) = value;
}

uint32
rreg(volatile uint64 *csrs, int index) {
  return (uint32)*(volatile char *)(csrs + index);
}

//
// called by pci_init().
// csrs is the memory address at which the
// tulip's 16 command and status registers (CSRs) are mapped.
//
void
tulip_init(volatile uint64 *csrs)
{
  // Your code here.
  for(int i = 0; i < DES_NUM; i++) {
    rx_array[i].buf1 = (uint32)(uint64)kalloc();
    rx_array[i].control = (uint32)BUF_LEN;
    rx_array[i].status = 1U << TDE_OWN;
  }

  printk("DEBUG: 1, Initialized RX ARRAY\n");

  io_fence();

  wreg(csrs, 3, (uint32)(uint64)rx_array);
  wreg(csrs, 4, (uint32)(uint64)tx_array);
  wreg(csrs, 6, CSR6_MBO | CSR6_PR | CSR6_SR | CSR6_ST);
  wreg(csrs, 7, CSR7_AIE | CSR7_NIE | CSR7_RIE | CSR7_RUE | CSR7_TIE | CSR7_TUE);

  printk("DEBUG: 2, Set Tulip HardWare\n");
}


//
// buf contains an ethernet frame.
// tulip_xmit() should ask the tulip NIC to transmit the packet.
// the tulip driver should kfree(buf) when it's done.
//
void tulip_xmit(char *buf, int len)
{
  // Your code here.
}

void tulip_intr()
{
  // net code
}
