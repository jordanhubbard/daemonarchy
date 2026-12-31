/*
 * USDT test program for the aarch64 fasttrap acceptance case.
 *
 * It declares what it uses by hand so that it builds where the base image has no
 * C headers. The probe functions are the stubs that dtrace -G rewrites.
 *
 *	clang -nostdinc -c usdt_test.c
 *	dtrace -G -s testprov.d -o testprov.o usdt_test.o
 *	ld.lld ... crt1.o usdt_test.o testprov.o /usr/lib/dtrace/drti.o /lib/libc.so.7
 */
int printf(const char *, ...);
unsigned int sleep(unsigned int);

extern void __dtrace_testprov___probe1(int, char *);
extern void __dtrace_testprov___probe2(int);
extern int __dtraceenabled_testprov___probe1(void);

__attribute__((noinline)) int
work(int i)
{

	return (i * 3 + 1);
}

int
main(void)
{
	int i, sum = 0;

	for (i = 0; i < 10; i++) {
		if (__dtraceenabled_testprov___probe1())
			printf("usdt_test: probe1 is enabled\n");
		else
			printf("usdt_test: probe1 is not enabled\n");
		__dtrace_testprov___probe1(i, "hello");
		__dtrace_testprov___probe2(work(i));
		sum += work(i);
		sleep(1);
	}
	printf("usdt_test: sum %d\n", sum);
	return (0);
}
