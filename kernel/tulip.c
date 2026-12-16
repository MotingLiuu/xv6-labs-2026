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

#define TULIP_REG 0x40000000L

#define DES_NUM 16
#define BUF_LEN 1020
#define TDE_OWN 1U << 31
#define TDE_TER 1U << 25
#define TDE_IC 1U << 31
#define TDE_LS 1U << 30
#define TDE_FS 1U << 29
#define TDE_RER 1U << 25
#define TDE_RBS1 1020U

#define CSR5_TI 1U << 0
#define CSR5_NIS 1U << 16
#define CSR5_RI 1U << 6
#define CSR5_RU 1U << 7

#define CSR6_MBO 1U << 25 // Must Be One，必须置 1
#define CSR6_ST 1U << 13 // 启动或停止 TX 引擎
#define CSR6_PR 1U << 6 // Promiscuous Mode，混杂模式
#define CSR6_SR 1U << 1 // 启动或停止 RX 引擎

#define CSR7_NIE 1U << 16
#define CSR7_AIE 1U << 15
#define CSR7_RUE 1U << 7
#define CSR7_RIE 1U << 6
#define CSR7_TUE 1U << 2
#define CSR7_TIE 1U << 0

struct tulip_des {
  uint32 status;
  uint32 control;
  uint32 buf1;
  uint32 buf2;
};

struct tulip_des tx_array[DES_NUM];
struct spinlock txlock;

// [cpointer, fpointer) 为可以被 filled 的 Des
//
// To implement this mechanism. fpointer can point to [0, DESNUM], cpointer can point to [0, DESNUM-1].
// fpointer pointing to DESNUM means all des is free.
//
// Interaction between cpointer and fpointer
// Invariant: The [cpointer, fpointer) is free des.
// xmit increase cpointer, when cpointer meet fpointer(cpointer == fpointer), this means there is no free des.
// tulipintr increase fpointer, when fpointer meet cpointer(fpointer == cpointer), this means all des are free.
//
// But the problem is that we can not distinguish these two situation just with fpointer and cpointer for both are fpointer == cpointer.
// We can distinguish with past action, because cpointer increasing(no free)? because fpointer increasing(all free)?
// So, the second situation just let freed pointing to DESNUM or add another flag.
//
// To be simple, I choose to add another flag. Just need to modify allfree, when fpointer == cpointer.
//
int tcpointer; // cpointer pointing to the next des to be filled.
int tfpointer; // fpointer pointing to the next des to be freed.
int tallfree; // flag to indicate that all des are free when cpointer == fpointer.



struct tulip_des rx_array[DES_NUM];
struct spinlock rxlock;

int rcpointer;

void
wreg(volatile uint64 *csrs,int index, uint32 value) {
  *(volatile uint32 *)(csrs + index) = value;
}

uint32
rreg(volatile uint64 *csrs, int index) {
  return (uint32)*(volatile uint32 *)(csrs + index);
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

  // ****
  // Config TULIP registers
  // ****
  wreg(csrs, 5, 0xfffffff);
  wreg(csrs, 3, (uint32)(uint64)rx_array);
  wreg(csrs, 4, (uint32)(uint64)tx_array);
  wreg(csrs, 6, CSR6_MBO | CSR6_ST | CSR6_SR | CSR6_PR);
  wreg(csrs, 7, CSR7_NIE | CSR7_AIE | CSR7_TIE | CSR7_RIE);

  // printk("DEBUG: Configed TULIP registers\n");

  // ****
  // Initialize rx_array
  // ****
  initlock(&rxlock, "rxlock");
  rcpointer = 0;

  for (int i = 0; i < DES_NUM; i++) {
    rx_array[i].status = TDE_OWN;
    rx_array[i].control = TDE_RBS1;
    rx_array[i].buf1 = (uint32)(uint64)kalloc();
    rx_array[i].buf2 = 0;
  }
  rx_array[DES_NUM-1].control |= TDE_RER;

  // printk("DEBUG: initialized rx_array\n");


  // ****
  // Initialize tx_array
  // ****
  initlock(&txlock, "txlock");
  tcpointer = 0;
  tfpointer = 0;
  tallfree = 1;

  tx_array[DES_NUM-1].control = TDE_TER;

  // printk("DEBUG: initialized tx_array\n");
}


//
// buf contains an ethernet frame.
// tulip_xmit() should ask the tulip NIC to transmit the packet.
// the tulip driver should kfree(buf) when it's done.
//
void tulip_xmit(char *buf, int len)
{
  // Your code here.
  while(1) {
    acquire(&txlock);
    if(tcpointer == tfpointer && tallfree == 1) {
      break;
    }
    if(tcpointer != tfpointer) {
      break;
    }
    release(&txlock);
  }

  // printk("DEBUG: Found free TX Descriptor\n");

  tx_array[tcpointer].buf1 = (uint32)(uint64)buf;
  tx_array[tcpointer].control |= (((uint32)len << 21) >> 21) | TDE_FS | TDE_LS | TDE_IC;
  tx_array[tcpointer].status |= TDE_OWN;

  tallfree = 0;
  // invariant: allfree is 0 after pushing

  tcpointer += 1;
  tcpointer = tcpointer % DES_NUM;

  // printk("DEBUG: Ready to tell TULIP to check TX Descriptors\n");
  release(&txlock);

  wreg((volatile uint64 *)TULIP_REG, 1, 1U);
  // printk("DEBUG: Told TULIP to check TX Descriptors\n");
}

void tulip_intr()
{
  // net code
  // printk("Deal with TULIP interrupt.\n");

  uint32 csr5 = rreg((volatile uint64 *)TULIP_REG, 5);
  // printk("DEBUG: csr5 value: 0x%x\n", csr5);

  if (csr5 & CSR5_NIS) {
    // deal with send interrupt
    if (csr5 & CSR5_TI) {
      // printk("Deal with TX complete interrupt.\n");

      wreg((volatile uint64 *)TULIP_REG, 5, CSR5_TI);
      acquire(&txlock);
      while (1) {
        if (tfpointer == tcpointer) {
          tallfree = 1;
          break;
        }
        if (tx_array[tfpointer].status & TDE_OWN)
          break;

        // reset TX descriptors
        if (tx_array[tfpointer].control & TDE_TER) {
          tx_array[tfpointer].control = TDE_TER;
        } else {
          tx_array[tfpointer].control = 0;
        }
        if (tx_array[tfpointer].buf1) {
          kfree((char *)(uint64)(tx_array[tfpointer].buf1));
          tx_array[tfpointer].buf1 = 0;
        }
        if (tx_array[tfpointer].buf2) {
          kfree((char *)(uint64)(tx_array[tfpointer].buf2));
          tx_array[tfpointer].buf1 = 0;
        }
        tx_array[tfpointer].status = 0;

        tfpointer += 1;
        tfpointer %= DES_NUM;
      }
      release(&txlock);
    }

    // Deal with Receive Interrupt
    if (csr5 & CSR5_RI) {
      // printk("Deal with RX complete interrupt.\n");

      wreg((volatile uint64 *)TULIP_REG, 5, CSR5_RI);

      acquire(&rxlock);
      while (1) {
        if (rx_array[rcpointer].status & TDE_OWN)
          break;

        if (rx_array[rcpointer].buf1) {
          // process received data
          // printk("DEBUG: Calling net_rx.\n");
          net_rx((char *)(uint64)rx_array[rcpointer].buf1, rx_array[rcpointer].control << 21 >> 21);

          rx_array[rcpointer].buf1 = (uint32)(uint64)kalloc();
        }

        rx_array[rcpointer].status = TDE_OWN;

        rcpointer += 1;
        rcpointer %= DES_NUM;
      }
      release(&rxlock);

      wreg((volatile uint64 *)TULIP_REG, 2, 1);
    }
  }
}
