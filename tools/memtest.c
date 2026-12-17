/* memtest.c – Speicheraufteilung unter JADOS ausgeben (Stapel, Programmende, RAM-Ende). */
#include <stdio.h>
#include <stdint.h>
extern char _end;
extern char *_mem_top;
int main(void)
{
	register uint32_t sp asm("sp");
	printf("MEMTEST: _end 0x%06lx  Stapel 0x%06lx  _mem_top 0x%06lx\r\n",
	       (unsigned long)&_end, (unsigned long)sp, (unsigned long)_mem_top);
	printf("Vektoren: 2=0x%06lx 4=0x%06lx 11=0x%06lx 32(trap0)=0x%06lx\r\n",
	       *(unsigned long *)8, *(unsigned long *)16, *(unsigned long *)44, *(unsigned long *)128);
	return 0;
}
