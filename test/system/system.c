typedef unsigned int Word;
typedef volatile Word *Memory;

enum {
	USR = 0x10, IRQ = 0x12, SVC = 0x13, ABT = 0x17, UND = 0x1b, SYS = 0x1f,
	CALL = 0, UNKNOWN, BREAKPOINT, EXECUTE, LOAD, STORE, LOAD_UPDATE, LOAD_MULTIPLE,
	STORE_MULTIPLE, LOAD_USER, STORE_USER, BYTE_LOAD_USER, BYTE_STORE_USER, CP15_USER
};

enum {
	SECTION, LARGE, SMALL, TINY
};

#define TABLE ((Memory)0x40000)
#define ALTERNATE ((Memory)0x44000)
#define COARSE ((Memory)0x48000)
#define FINE ((Memory)0x49000)
#define TARGET 0x40000000U
#define FIRST 0x100000U
#define SECOND 0x200000U
#define HIGH 0x3f0000U
#define UART ((Memory)0x101f1000)
#define FLAGS 0xa80000c0U

struct Result {
	Word vector, cpsr, spsr, link, stack, base, value, status, address;
	Word bank_stack, bank_link, high, instruction, saved_stack;
} result;

extern const Word vectors[];
extern void probe(Word cpsr, Word operation, Word address, Word value);
extern void returns(Word *values);

static Word cases;
static Word errors;
static Word control;

static void put(char c)
{
	while (UART[6] & 32U) {
	}
	UART[0] = c;
}

static void hex(Word value)
{
	for (int shift = 28; shift >= 0; shift -= 4) {
		put("0123456789abcdef"[(value >> shift) & 15U]);
	}
}

static void line(const Word *words, Word count)
{
	hex(cases++);
	for (Word i = 0; i < count; i++) {
		put(' ');
		hex(words[i]);
	}
	put('\n');
}

static void check(Word expected, Word actual)
{
	if (expected != actual) {
		errors++;
	}
}

static void set_control(Word bits)
{
	control = bits;
	__asm__ volatile("mcr p15, 0, %0, c1, c0, 0" :: "r"(bits) : "memory");
}

static void set_table(Memory table)
{
	__asm__ volatile("mcr p15, 0, %0, c2, c0, 0" :: "r"(table) : "memory");
}

static void set_domain(Word domain)
{
	Word value = 3U | (domain << 6);

	__asm__ volatile("mcr p15, 0, %0, c3, c0, 0" :: "r"(value) : "memory");
}

static void invalidate(void)
{
	__asm__ volatile("mcr p15, 0, %0, c8, c7, 0" :: "r"(0) : "memory");
}

static void invalidate_address(Word address)
{
	__asm__ volatile("mcr p15, 0, %0, c8, c7, 1" :: "r"(address) : "memory");
}

static void setup(void)
{
	UART[12] = 0;
	UART[9] = 1;
	UART[11] = 0x60;
	UART[12] = 0x301;
	for (Word i = 0; i < 4096; i++) {
		TABLE[i] = 0;
		ALTERNATE[i] = 0;
	}
	for (Word i = 0; i < 4; i++) {
		TABLE[i] = (i << 20) | 0xc02;
	}
	TABLE[0x101] = 0x10100c02;
	TABLE[0xfff] = (HIGH & 0xfff00000U) | 0xc02;
	for (Word i = 0; i < 4096; i++) {
		ALTERNATE[i] = TABLE[i];
	}
	ALTERNATE[TARGET >> 20] = SECOND | 0xc62;
	set_table(TABLE);
	set_domain(1);
}

static Word stack_for(Word mode)
{
	if (mode == USR || mode == SYS) {
		return 0x1000;
	}
	if (mode == IRQ) {
		return 0x2000;
	}
	if (mode == UND) {
		return 0x3000;
	}
	return mode == ABT ? 0x4000 : 0x5000;
}

static void run(Word mode, Word operation, Word address, Word value, Word vector, Word status)
{
	Word exception_mode = vector == 4 ? UND : (vector == 8 ? SVC : ABT);

	probe(FLAGS | mode, operation, address, value);
	/* Bit 8 is reserved in ARMv5. QEMU sets it on an abort. */
	result.cpsr &= ~0x100U;
	Word expected_link = result.instruction + (vector == 16 ? 8 : 4);
	check(vector, result.vector);
	check(FLAGS | exception_mode, result.cpsr);
	check(FLAGS | mode, result.spsr);
	check(stack_for(exception_mode), result.stack);
	check(stack_for(mode), result.bank_stack);
	check(0x88888888, result.high);
	if (exception_mode != mode) {
		check(stack_for(mode) + (stack_for(mode) >> 4), result.bank_link);
	}
	if (vector != 8 || operation == CALL) {
		check(expected_link, result.link);
	}
	if (vector == 16) {
		check(address + (operation == LOAD_UPDATE || operation == LOAD_MULTIPLE ||
			operation == STORE_MULTIPLE ? 4 : 0), result.address);
		check(address, result.base);
	}
	if (operation != BREAKPOINT) {
		check(status, result.status);
	}
	Word record[] = {
		control, mode, operation, address, result.vector, result.cpsr, result.spsr,
		result.link, result.stack, result.base,
		/* An aborted LDM may or may not have loaded this register. */
		operation == LOAD_MULTIPLE ? 0 : result.value,
		operation == BREAKPOINT ? 0 : result.status, result.address, result.bank_stack,
		result.bank_link, result.high
	};
	line(record, sizeof(record) / sizeof(record[0]));
}

static void exceptions(void)
{
	const Word modes[] = { USR, SVC, IRQ, SYS };
	Word values[12];

	for (Word high = 0; high < 2; high++) {
		Memory inactive = high ? (Memory)0 : (Memory)HIGH;
		Memory active = high ? (Memory)HIGH : (Memory)0;
		for (Word i = 0; i < 16; i++) {
			inactive[i] = 0xeafffffe;
			active[i] = vectors[i];
		}
		set_control(1 | (high << 13));
		for (Word i = 0; i < 4; i++) {
			run(modes[i], CALL, 0, 0, 8, 0);
			run(modes[i], UNKNOWN, 0, 0, 4, 0);
			run(modes[i], BREAKPOINT, 0, 0, 12, 0);
			run(modes[i], EXECUTE, TARGET, 0, 12, 5);
			run(modes[i], LOAD, TARGET, 0, 16, 5);
		}
	}
	run(USR, CP15_USER, 0, 0, 4, 0);
	returns(values);
	for (Word i = 0; i < 3; i++) {
		check(0xa00000d3, values[i]);
	}
	check(0x7800, values[3]);
	check(0x7000, values[4]);
	check(0x7700, values[5]);
	for (Word i = 0; i < 3; i++) {
		check(values[i + 6], values[i + 9]);
	}
	line(values, 12);
	for (Word i = 0; i < 16; i++) {
		((Memory)0)[i] = vectors[i];
	}
}

static void map(Word kind, Word ap, Word physical)
{
	Word descriptor = physical | 0x60;

	if (kind == SECTION) {
		TABLE[TARGET >> 20] = descriptor | (ap << 10) | 2;
	}
	else if (kind == TINY) {
		TABLE[TARGET >> 20] = (Word)FINE | 0x63;
		FINE[0] = physical | (ap << 4) | 3;
	}
	else {
		TABLE[TARGET >> 20] = (Word)COARSE | 0x61;
		COARSE[0] = physical | (ap * 0x550) | (kind == LARGE ? 1 : 2);
	}
	invalidate();
}

static void access(Word kind, Word mode, Word operation, Word permitted)
{
	Word vector = permitted ? 8 : (operation == EXECUTE ? 12 : 16);
	Word status = permitted ? 0 : (kind == SECTION ? 0x3d : 0x3f);
	Word data = 0xe1a0f002; /* mov pc, r2 */

	*(Memory)FIRST = data;
	run(mode, operation, TARGET, 0x5678, vector, status);
	if (permitted && operation == LOAD) {
		check(data, result.value);
	}
	if (operation == STORE) {
		check(permitted ? 0x5678 : data, *(Memory)FIRST);
	}
}

static void permissions(void)
{
	for (Word kind = SECTION; kind <= TINY; kind++) {
		for (Word sr = 0; sr < 4; sr++) {
			set_control(1 | (sr << 8));
			for (Word ap = 0; ap < 4; ap++) {
				map(kind, ap, FIRST);
				for (Word user = 0; user < 2; user++) {
					Word mode = user ? USR : SVC;
					Word read = ap ? (ap > 1 || !user) : (sr == 2 || (sr == 1 && !user));
					Word write = ap == 3 || (ap && !user);

					access(kind, mode, LOAD, read);
					access(kind, mode, STORE, write);
					access(kind, mode, EXECUTE, read);
				}
			}
		}
		set_control(1);
		map(kind, 0, FIRST);
		for (Word domain = 0; domain < 4; domain++) {
			set_domain(domain);
			Word status = kind == SECTION ? 0x39 : 0x3b;

			if (domain == 1) {
				status = kind == SECTION ? 0x3d : 0x3f;
			}
			run(USR, STORE, TARGET, 0x7654, domain == 3 ? 8 : 16, domain == 3 ? 0 : status);
		}
		set_domain(1);
	}
}

static void aborts(void)
{
	map(SMALL, 3, FIRST);
	COARSE[1] = 0;
	for (Word operation = LOAD_UPDATE; operation <= STORE_MULTIPLE; operation++) {
		run(SVC, operation, TARGET + 4092, 0x1234, 16, 0x37);
	}
	map(SECTION, 1, FIRST);
	for (Word operation = LOAD_USER; operation <= BYTE_STORE_USER; operation++) {
		run(SVC, operation, TARGET, 0x5678, 16, 0x3d);
	}
	map(SECTION, 2, FIRST);
	run(SVC, LOAD_USER, TARGET, 0, 8, 0);
	check(TARGET + 4, result.base);
	run(SVC, STORE_USER, TARGET, 0, 16, 0x3d);
	set_control(3);
	run(SVC, LOAD, TARGET + 1, 0, 16, 1);
	set_control(1);
}

static void changes(void)
{
	*(Memory)FIRST = 0x1111;
	*(Memory)SECOND = 0x2222;
	map(SECTION, 3, FIRST);
	run(SVC, LOAD, TARGET, 0, 8, 0);
	check(0x1111, result.value);
	TABLE[TARGET >> 20] = SECOND | 0xc62;
	invalidate_address(TARGET);
	run(SVC, LOAD, TARGET, 0, 8, 0);
	check(0x2222, result.value);
	map(SECTION, 3, FIRST);
	set_table(ALTERNATE);
	invalidate();
	run(SVC, LOAD, TARGET, 0, 8, 0);
	check(0x2222, result.value);
	set_table(TABLE);
	invalidate();
	set_domain(0);
	run(SVC, LOAD, TARGET, 0, 16, 0x39);
	set_domain(1);
	set_control(0);
	run(SVC, LOAD, FIRST, 0, 8, 0);
	check(0x1111, result.value);
}

void system_main(void)
{
	setup();
	exceptions();
	permissions();
	aborts();
	changes();
	if (errors) {
		put('!');
		hex(errors);
		put('\n');
	}
	put('e');
	put('n');
	put('d');
	put('\n');
}
