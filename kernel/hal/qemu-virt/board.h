/* QEMU "virt" board: where things live. */
#ifndef BOARD_H
#define BOARD_H

#define BOARD_NAME      "QEMU virt (Cortex-A76)"

#define UART0_BASE      0x09000000UL   /* PL011 serial port */
#define UART1_BASE      0x09040000UL   /* optional second PL011 */
#define GICD_BASE       0x08000000UL   /* the distributor (GICv2 and GICv3) */
#define GICC_BASE       0x08010000UL   /* GICv2 CPU interface */
#define GICR_BASE       0x080A0000UL   /* GICv3 redistributor, CPU 0 (QEMU under hvf) */
#define RTC_BASE        0x09010000UL   /* PL031 real-time clock */
#define FW_CFG_BASE     0x09020000UL   /* QEMU's fw_cfg: words from the command line */

#define VIRTIO_MMIO_BASE   0x0a000000UL   /* 32 virtio slots */
#define VIRTIO_MMIO_STRIDE 0x200UL
#define VIRTIO_MMIO_COUNT  32
#define VIRTIO_MMIO_IRQ    48          /* slot n interrupts on 48 + n (GIC SPI 16 + n) */

#define RAM_BASE        0x40000000UL
#define RAM_SIZE        (512UL * 1024 * 1024)   /* matches -m 512M */

#define TIMER_IRQ       27             /* ARM virtual timer */

#endif
