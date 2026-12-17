/* Vorläufige Stubs für den Dummy-Build (nicht für den Betrieb). */
#include <sys/times.h>

clock_t times(struct tms *buf)
{
	(void)buf;
	return 0;
}
