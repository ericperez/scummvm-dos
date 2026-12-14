/* DOS test helper: whether a DMA channel is still moving data, as a sound card left playing its buffer keeps it.
 * Reads the current count of channels 1 (8-bit sound) and 5 (16-bit sound) twice, a quarter of a second apart, and
 * their mask bits (registers 0Fh and DEh, which DOSBox-X lets a program read).
 *
 * Usage: DMACHECK.EXE [start]
 * Prints "DMACHECK: channel <n> running" for each channel whose count changed, "DMACHECK: channel <n> unmasked" for
 * each channel left unmasked, then "DMACHECK: done".
 * With "start", it first leaves the SB16 at the BLASTER variable's address playing a buffer in 16-bit auto-init DMA
 * on channel 5, as a program that crashed does.
 */
#include <dos.h>
#include <dpmi.h>
#include <pc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/movedata.h>
#include <unistd.h>

/* The current count of a channel: the low byte, then the high byte, after resetting the flip-flop */
static unsigned readCount(unsigned countPort, unsigned flipFlopPort) {
	unsigned low, high;
	outportb(flipFlopPort, 0);
	low = inportb(countPort);
	high = inportb(countPort);
	return low | (high << 8);
}

static void dspWrite(unsigned base, unsigned value) {
	unsigned tries;
	for (tries = 0; tries < 0x10000 && (inportb(base + 0xC) & 0x80); tries++) {
	}
	outportb(base + 0xC, value);
}

/* SB16 16-bit auto-init playback of a 4 KB buffer on channel 5, left running as ScummVM leaves it */
static int startLoop(void) {
	static unsigned char noise[4096];
	const char *blaster = getenv("BLASTER");
	const char *field;
	unsigned base = 0x220, irq = 7, physical, index;
	const unsigned words = sizeof(noise) / 2;
	int selector, segment;

	if (blaster && (field = strchr(blaster, 'A')) != NULL)
		base = strtoul(field + 1, NULL, 16);
	if (blaster && (field = strchr(blaster, 'I')) != NULL)
		irq = strtoul(field + 1, NULL, 10);

	/* twice the size, so that a 4 KB block not crossing a 128 KB boundary fits */
	segment = __dpmi_allocate_dos_memory(8192 / 16, &selector);
	if (segment == -1)
		return 1;
	physical = segment * 16;
	if ((physical & 0x1FFFF) + sizeof(noise) > 0x20000)
		physical = (physical + 0x1FFFF) & ~0x1FFFFu;
	for (index = 0; index < sizeof(noise); index++)
		noise[index] = (unsigned char)(index * 37);
	dosmemput(noise, sizeof(noise), physical);

	outportb(base + 0x6, 1);
	delay(1);
	outportb(base + 0x6, 0);
	delay(1);

	outportb(0xD4, 4 | 1);
	outportb(0xD8, 0);
	outportb(0xD6, 0x58 | 1);       /* single, auto-init, read */
	outportb(0xC4, (physical >> 1) & 0xFF);
	outportb(0xC4, (physical >> 9) & 0xFF);
	outportb(0x8B, (physical >> 16) & 0xFE);
	outportb(0xC6, (words - 1) & 0xFF);
	outportb(0xC6, (words - 1) >> 8);
	outportb(0xD4, 1);
	/* the card's IRQ unmasked, as the program that played had it; the BIOS's handler takes it */
	if (irq < 8)
		outportb(0x21, inportb(0x21) & ~(1 << irq));
	else if (irq < 16) {
		outportb(0xA1, inportb(0xA1) & ~(1 << (irq - 8)));
		outportb(0x21, inportb(0x21) & ~4);
	}

	dspWrite(base, 0x41);           /* output rate: 11025 Hz */
	dspWrite(base, 11025 >> 8);
	dspWrite(base, 11025 & 0xFF);
	dspWrite(base, 0xB6);           /* 16-bit, auto-init */
	dspWrite(base, 0x10);           /* mono, signed */
	dspWrite(base, (words / 2 - 1) & 0xFF);
	dspWrite(base, (words / 2 - 1) >> 8);
	usleep(100000);
	printf("DMACHECK: playing on channel 5\n");
	return 0;
}

int main(int argc, char **argv) {
	static const struct {
		int channel;
		unsigned countPort, flipFlopPort, maskPort;
	} channels[] = { { 1, 0x03, 0x0C, 0x0F }, { 5, 0xC6, 0xD8, 0xDE } };
	unsigned before[2];
	int index;

	if (argc > 1 && strcmp(argv[1], "start") == 0 && startLoop() != 0) {
		printf("DMACHECK: no conventional memory\n");
		return 1;
	}

	for (index = 0; index < 2; index++)
		before[index] = readCount(channels[index].countPort, channels[index].flipFlopPort);
	usleep(250000);
	for (index = 0; index < 2; index++) {
		if (readCount(channels[index].countPort, channels[index].flipFlopPort) != before[index])
			printf("DMACHECK: channel %d running\n", channels[index].channel);
		if (!(inportb(channels[index].maskPort) & 2))
			printf("DMACHECK: channel %d unmasked\n", channels[index].channel);
	}
	printf("DMACHECK: done\n");
	return 0;
}
