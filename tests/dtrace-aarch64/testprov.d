/*
 * A USDT provider for the aarch64 fasttrap acceptance case. dtrace -G turns the
 * calls to __dtrace_testprov___<probe>() and __dtraceenabled_testprov___<probe>()
 * in usdt_test.c into probe sites and is-enabled sites.
 */
provider testprov {
	probe probe1(int, char *);
	probe probe2(int);
};
