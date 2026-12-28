#include <stdint.h>

#define REGISTER(base, offset) (*(volatile uint32_t *)((base) + (offset)))
#define UART(offset) REGISTER(0x01d0c000, offset)
#define AINTC(offset) REGISTER(0xfffee000, offset)
#define CHANNEL(line) (*(volatile uint8_t *)(0xfffee000 + CMR + (line)))
#define TIMER0(offset) REGISTER(0x01c20000, offset)
#define TIMER1(offset) REGISTER(0x01c21000, offset)

enum {
	CR = 0x04, GER = 0x10, SISR = 0x20, SICR = 0x24, EISR = 0x28,
	HIEISR = 0x34, HIER = 0x1500, CMR = 0x400, HIPIR = 0x900, HINLR = 0x1100,
	TIM12 = 0x10, TIM34 = 0x14, PRD12 = 0x18, PRD34 = 0x1c, TCR = 0x20, TGCR = 0x24,
	EVENT = 22, ONESHOT = 23, OUTER = 40, EQUAL = 41, HIGH = 42, FAST = 43
};

extern void wait_for_timer(void);
extern void idle(void);
volatile uint32_t fired;
static volatile uint32_t sequence;
volatile uint32_t start;
static volatile uint32_t period;

static void print(const char *text)
{
	while (*text) {
		UART(0) = *text++;
	}
}

static void hex(uint32_t value)
{
	for (int shift = 28; shift >= 0; shift -= 4) {
		UART(0) = "0123456789abcdef"[(value >> shift) & 15];
	}
}

static void check(int condition, const char *reason)
{
	if (!condition) {
		print("! ");
		print(reason);
		print("\n");
	}
}

void unexpected(void)
{
	print("! unexpected exception\n");
	for (;;) {
	}
}

static void acknowledge(unsigned host, unsigned line)
{
	AINTC(SICR) = line;
	AINTC(HIEISR) = host;
}

void handle_fiq(void)
{
	uint32_t line = AINTC(HIPIR);

	check(line == FAST && sequence == 4, "FIQ");
	acknowledge(0, line);
	sequence++;
	print("FIQ\n");
}

static void nested(void)
{
	check(sequence == 0, "outer order");
	sequence++;
	print("IRQ outer\n");
	AINTC(SISR) = EQUAL;
	AINTC(SISR) = HIGH;
	/* Nested entry replaces the banked IRQ link register. */
	__asm__ volatile("msr cpsr_c, #0x52\n\tnop\n\tmsr cpsr_c, #0xd2" ::: "lr", "memory");
	check(sequence == 2, "only higher priority may nest");
	sequence++;
	print("IRQ outer return\n");
}

static void timer_event(uint32_t pc, uint32_t now)
{
	check(sequence == 6 && !fired, "timer order");
	check(pc == (uint32_t)idle || pc == (uint32_t)idle + 4, "idle return PC");
	check(TIMER0(TIM34) == period && now - start == period, "timer deadline");
	TIMER0(TCR) = 0x80;
	print("IRQ timer0 TIM12 ");
	hex(now);
	print(" PC ");
	hex(pc);
	print("\n");
	fired = 1;
}

uint32_t handle_irq(uint32_t pc, uint32_t now)
{
	uint32_t previous = AINTC(HINLR + 4);
	uint32_t line = AINTC(HIPIR + 4);
	uint32_t channel = CHANNEL(line);

	/* Release the previous override against the held priority. */
	if (sequence != 0) {
		AINTC(HINLR + 4) = 0;
	}
	check(AINTC(HINLR + 4) == channel, "automatic nesting");
	AINTC(HINLR + 4) = 0x80000000U | channel;
	acknowledge(1, line);
	switch (line) {
	case OUTER:
		nested();
		break;
	case HIGH:
		check(sequence == 1 && previous == 8, "nested IRQ");
		sequence++;
		print("IRQ high\n");
		break;
	case EQUAL:
		check(sequence == 3 && previous == 0x100, "equal priority");
		sequence++;
		print("IRQ equal\n");
		break;
	case ONESHOT:
		check(sequence == 5 && TIMER1(TIM12) == 64, "late one-shot");
		sequence++;
		print("IRQ timer1 TIM12 ");
		hex(now);
		print("\n");
		break;
	case EVENT:
		timer_event(pc, now);
		pc = (uint32_t)idle + 8;
		break;
	default:
		unexpected();
	}
	AINTC(HINLR + 4) = 0x80000000U | previous;
	return pc;
}

static void setup_interrupts(void)
{
	AINTC(CR) = 0x14;
	AINTC(CMR + OUTER) = 0x00030808;
	CHANNEL(EVENT) = 6;
	CHANNEL(ONESHOT) = 6;
	AINTC(EISR) = OUTER;
	AINTC(EISR) = EQUAL;
	AINTC(EISR) = HIGH;
	AINTC(EISR) = FAST;
	AINTC(EISR) = EVENT;
	AINTC(EISR) = ONESHOT;
	AINTC(HIER) = 3;
	AINTC(GER) = 1;
}

static void late_interrupt(void)
{
	TIMER1(TGCR) = 7;
	TIMER1(PRD12) = 64;
	TIMER1(TCR) = 0x40;
	uint32_t begin = TIMER0(TIM12);
	while (TIMER0(TIM12) - begin < 100) {
	}
	check(sequence == 5 && (AINTC(0x280) & (1U << ONESHOT)), "masked IRQ");
	print("masked TIM12 ");
	hex(TIMER0(TIM12));
	print("\n");
	__asm__ volatile("msr cpsr_c, #0x53" ::: "memory");
	check(sequence == 6, "late delivery");
}

static void timed_wait(uint32_t ticks)
{
	fired = 0;
	period = ticks;
	TIMER0(TIM34) = 0;
	TIMER0(PRD34) = ticks;
	wait_for_timer();
	check(fired == 1, "timer did not wake CPU");
}

void guest(uint32_t zero, uint32_t machine, uint32_t parameters, uint32_t status, uint32_t control)
{
	UART(0x0c) = 3;
	UART(0x30) = 0x6001;
	check(zero == 0 && (status & 0xff) == 0xd3 && !(control & 0x1005), "boot state");
	print("boot ");
	hex(machine);
	print(" ");
	hex(parameters);
	print("\n");
	setup_interrupts();
	TIMER0(TGCR) = 7;
	TIMER0(PRD12) = 0xffffffff;
	TIMER0(TCR) = 0x80;
	AINTC(SISR) = OUTER;
	__asm__ volatile("msr cpsr_c, #0x53" ::: "memory");
	check(sequence == 4, "software delivery");
	AINTC(SISR) = FAST;
	__asm__ volatile("msr cpsr_c, #0x93" ::: "memory");
	check(sequence == 5, "FIQ delivery");
	late_interrupt();
	timed_wait(1000);
	timed_wait(1003);
	check(TIMER1(TIM12) == 64 && sequence == 6, "one-shot repeated");
	print("end\n");
}
