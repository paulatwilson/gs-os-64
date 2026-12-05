/* QEMU virt board: serial port (PL011) and interrupt controller (GICv2). */

#include "hal.h"
#include "board.h"

#define REG32(addr) (*(volatile u32 *)(addr))

/* ---- Board ---- */

const char *hal_board_name(void) { return BOARD_NAME; }
u64 hal_ram_base(void) { return RAM_BASE; }
u64 hal_ram_size(void) { return RAM_SIZE; }

/* ---- PL011 serial port ---- */

#define UART_DR   (UART0_BASE + 0x00)
#define UART_FR   (UART0_BASE + 0x18)
#define FR_RXFE   (1 << 4)
#define FR_TXFF   (1 << 5)

void hal_console_init(void)
{
    /* QEMU's PL011 works straight away. Real hardware will set baud here. */
}

void hal_console_putc(char c)
{
    if (c == '\n')
        hal_console_putc('\r');
    while (REG32(UART_FR) & FR_TXFF)
        ;
    REG32(UART_DR) = (u32)c;
}

int hal_console_getc(void)
{
    if (REG32(UART_FR) & FR_RXFE)
        return -1;
    return (int)(REG32(UART_DR) & 0xff);
}

/* ---- PL031 real-time clock ---- */

u64 hal_rtc_seconds(void)
{
    return REG32(RTC_BASE + 0x00);
}

/* ---- GICv2 interrupt controller ---- */

#define GICD_CTLR        (GICD_BASE + 0x000)
#define GICD_ISENABLER   (GICD_BASE + 0x100)
#define GICD_IPRIORITYR  (GICD_BASE + 0x400)
#define GICD_ITARGETSR   (GICD_BASE + 0x800)
#define GICC_CTLR        (GICC_BASE + 0x000)
#define GICC_PMR         (GICC_BASE + 0x004)
#define GICC_IAR         (GICC_BASE + 0x00C)
#define GICC_EOIR        (GICC_BASE + 0x010)

void hal_irq_init(void)
{
    REG32(GICD_CTLR) = 1;          /* distributor on */
    REG32(GICC_PMR)  = 0xff;       /* let every priority through */
    REG32(GICC_CTLR) = 1;          /* CPU interface on */
}

void hal_irq_enable(u32 irq)
{
    *(volatile u8 *)(GICD_IPRIORITYR + irq) = 0xa0;
    /* Device interrupts (32 and up, "SPIs") reach no CPU until they're
     * aimed at one: send them to CPU 0, the only one we use. */
    if (irq >= 32)
        *(volatile u8 *)(GICD_ITARGETSR + irq) = 0x01;
    REG32(GICD_ISENABLER + 4 * (irq / 32)) = 1u << (irq % 32);
}

u32 hal_irq_ack(void)        { return REG32(GICC_IAR) & 0x3ff; }
void hal_irq_eoi(u32 irq)    { REG32(GICC_EOIR) = irq; }
u32 hal_timer_irq(void)      { return TIMER_IRQ; }
