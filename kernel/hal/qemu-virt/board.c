/* QEMU virt board: serial port (PL011) and interrupt controller (GICv2,
 * or GICv3 under hvf). */

#include "hal.h"
#include "board.h"
#include "arch.h"
#include "fdt.h"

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

/* ---- Device tree ---- */

/* The tree the loader passed, or where QEMU leaves it: at the start of
 * RAM, for -bios and for a bare -kernel. */
bool hal_find_device_tree(u64 given)
{
    bool in_ram = given >= RAM_BASE && given < RAM_BASE + RAM_SIZE;
    return (in_ram && fdt_init(given)) || fdt_init(RAM_BASE);
}

/* ---- The host channel: a second PL011 ----
 * Found in the device tree: a PL011 that isn't the console (Paul's
 * choice A, 12 Dec 2026). Not a fixed address: reading one that isn't
 * there stops the machine (older QEMU, other boards). */

static u64 exchange_base;

static bool not_the_console(u64 base, u64 size, void *data)
{
    (void)size;
    if (base == *(u64 *)data)
        return false;
    exchange_base = base;
    return true;
}

bool hal_exchange_init(void)
{
    static bool looked;
    if (!looked) {
        looked = true;
        u64 console = fdt_console_base();
        if (!console)
            console = UART0_BASE;
        fdt_each_compatible("arm,pl011", not_the_console, &console);
    }
    if (!exchange_base ||
        (REG32(exchange_base + 0xfe0) & 0xff) != 0x11 ||
        (REG32(exchange_base + 0xfe4) & 0xff) != 0x10)
        return false;
    REG32(exchange_base + 0x2c) = (3 << 5) | (1 << 4); /* 8 bits, FIFO */
    REG32(exchange_base + 0x30) = (1 << 9) | (1 << 8) | 1;
    return true;
}

int hal_exchange_getc(void)
{
    if (REG32(exchange_base + 0x18) & FR_RXFE)
        return -1;
    return (int)(REG32(exchange_base) & 0xff);
}

bool hal_exchange_putc(u8 byte)
{
    if (REG32(exchange_base + 0x18) & FR_TXFF)
        return false;
    REG32(exchange_base) = byte;
    return true;
}

/* ---- PL031 real-time clock ---- */

u64 hal_rtc_seconds(void)
{
    return REG32(RTC_BASE + 0x00);
}

/* ---- The interrupt controller: GICv2 or GICv3 ----
 *
 * QEMU's virt board has a GICv2 (as the Pi 400 does). Under hvf on a Mac
 * (make run ACCEL=hvf), QEMU uses macOS's own controller, a GICv3
 * (Paul's choice A, 6 Dec 2026: support both, and check which is there).
 * A GICv2 is talked to through memory addresses; a GICv3's CPU side is
 * special CPU registers, with a "redistributor" per CPU holding CPU 0's
 * own interrupts (the timer among them). Both are at QEMU's fixed
 * addresses. */

static bool gic3;
static u32 seen_cpu, seen_version;            /* what the check read, for the start-up list */

#define GICD_CTLR        (GICD_BASE + 0x000)
#define GICD_IGROUPR     (GICD_BASE + 0x080)
#define GICD_ISENABLER   (GICD_BASE + 0x100)
#define GICD_ICENABLER   (GICD_BASE + 0x180)
#define GICD_IPRIORITYR  (GICD_BASE + 0x400)
#define GICD_ITARGETSR   (GICD_BASE + 0x800)
#define GICD_IROUTER     (GICD_BASE + 0x6000)
#define GICD_PIDR2_V3    (GICD_BASE + 0xFFE8)
#define GICC_CTLR        (GICC_BASE + 0x000)
#define GICC_PMR         (GICC_BASE + 0x004)
#define GICC_IAR         (GICC_BASE + 0x00C)
#define GICC_EOIR        (GICC_BASE + 0x010)

#define GICR_WAKER       (GICR_BASE + 0x0014)
#define GICR_SGI         (GICR_BASE + 0x10000)      /* CPU 0's interrupts 0 to 31 */
#define GICR_IGROUPR0    (GICR_SGI + 0x080)
#define GICR_ISENABLER0  (GICR_SGI + 0x100)
#define GICR_IPRIORITYR  (GICR_SGI + 0x400)

/* The GICv3 CPU registers, by number (older assemblers don't know their names). */
#define ICC_PMR_EL1      "S3_0_C4_C6_0"
#define ICC_IAR1_EL1     "S3_0_C12_C12_0"
#define ICC_EOIR1_EL1    "S3_0_C12_C12_1"
#define ICC_SRE_EL1      "S3_0_C12_C12_5"
#define ICC_IGRPEN1_EL1  "S3_0_C12_C12_7"
#define ICC_READ(r)      ({ u64 _v; __asm__ volatile("mrs %0, " r : "=r"(_v)); _v; })
#define ICC_WRITE(r, v)  __asm__ volatile("msr " r ", %0" :: "r"((u64)(v)))

/* Which is it? The distributor says, in its ID register. A GICv2 keeps it
 * at 0xFE8 (that address is safe to read on both); a GICv3 at 0xFFE8,
 * which a GICv2 doesn't have (reading it there stops the CPU), so it's
 * only asked once the GICv2 one hasn't answered. The CPU's ID register
 * isn't a sure sign (a CPU can have the GICv3 register side while paired
 * with a GICv2, as the Pi 400's is): it's read only to show in the
 * start-up list. */
#define GICD_PIDR2_V2    (GICD_BASE + 0xFE8)

static bool find_gic3(void)
{
    seen_cpu = (u32)(read_sysreg(id_aa64pfr0_el1) >> 24) & 0xf;
    seen_version = (REG32(GICD_PIDR2_V2) >> 4) & 0xf;
    if (seen_version == 1 || seen_version == 2)
        return false;
    seen_version = (REG32(GICD_PIDR2_V3) >> 4) & 0xf;
    return seen_version == 3 || seen_version == 4;
}

static void wait_distributor(void)
{
    for (int i = 0; i < 1000000 && (REG32(GICD_CTLR) & (1u << 31)); i++)
        ;                                         /* RWP: a change still going through */
}

void hal_irq_init(void)
{
    gic3 = find_gic3();
    if (!gic3) {
        REG32(GICD_CTLR) = 1;          /* distributor on */
        REG32(GICC_PMR)  = 0xff;       /* let every priority through */
        REG32(GICC_CTLR) = 1;          /* CPU interface on */
        return;
    }
    /* Distributor: affinity routing, group 1 on. */
    REG32(GICD_CTLR) = (1u << 4) | (1u << 1) | (1u << 0);
    wait_distributor();
    /* Wake CPU 0's redistributor. */
    REG32(GICR_WAKER) &= ~(1u << 1);
    for (int i = 0; i < 1000000 && (REG32(GICR_WAKER) & (1u << 2)); i++)
        ;
    REG32(GICR_IGROUPR0) = 0xffffffffu;           /* its interrupts: group 1 */
    /* The CPU side: through registers, every priority through, group 1 on. */
    ICC_WRITE(ICC_SRE_EL1, ICC_READ(ICC_SRE_EL1) | 1);
    isb();
    ICC_WRITE(ICC_PMR_EL1, 0xff);
    ICC_WRITE(ICC_IGRPEN1_EL1, 1);
    isb();
}

const char *hal_irq_name(void)
{
    static char name[40];
    static const char hex[] = "0123456789abcdef";
    const char *base = gic3 ? "GICv3" : "GICv2";
    int n = 0;
    while (base[n]) {
        name[n] = base[n];
        n++;
    }
    /* ", CPU 1, version 3": what the check read (to find a wrong answer). */
    const char *mid = ", CPU ";
    for (int i = 0; mid[i]; i++)
        name[n++] = mid[i];
    name[n++] = hex[seen_cpu & 0xf];
    const char *ver = ", version ";
    for (int i = 0; ver[i]; i++)
        name[n++] = ver[i];
    name[n++] = hex[seen_version & 0xf];
    name[n] = '\0';
    return name;
}

void hal_irq_enable(u32 irq)
{
    if (gic3 && irq < 32) {            /* CPU 0's own (the timer): its redistributor */
        *(volatile u8 *)(GICR_IPRIORITYR + irq) = 0xa0;
        REG32(GICR_ISENABLER0) = 1u << irq;
        return;
    }
    *(volatile u8 *)(GICD_IPRIORITYR + irq) = 0xa0;
    /* Device interrupts (32 and up, "SPIs") reach no CPU until they're
     * aimed at one: send them to CPU 0, the only one we use. */
    if (irq >= 32) {
        if (gic3) {
            REG32(GICD_IGROUPR + 4 * (irq / 32)) |= 1u << (irq % 32);
            *(volatile u64 *)(GICD_IROUTER + 8 * irq) = 0;     /* CPU 0 (affinity 0.0.0.0) */
        } else {
            *(volatile u8 *)(GICD_ITARGETSR + irq) = 0x01;
        }
    }
    REG32(GICD_ISENABLER + 4 * (irq / 32)) = 1u << (irq % 32);
    if (gic3)
        wait_distributor();
}

void hal_irq_disable_device(u32 irq)
{
    REG32(GICD_ICENABLER + 4 * (irq / 32)) = 1u << (irq % 32);
    dsb();
}

u32 hal_irq_ack(void)
{
    if (gic3)
        return (u32)ICC_READ(ICC_IAR1_EL1) & 0xffffff;
    return REG32(GICC_IAR) & 0x3ff;
}

void hal_irq_eoi(u32 irq)
{
    if (gic3) {
        ICC_WRITE(ICC_EOIR1_EL1, irq);
        isb();
    } else {
        REG32(GICC_EOIR) = irq;
    }
}

u32 hal_timer_irq(void)      { return TIMER_IRQ; }
