// NSMBW-3DS - how the memory is split. libctru gives graphics and sound at most 32 MB,
// however much there is. A New 3DS has 124 MB for us: the story scenes, with twenty
// characters and a castle at once, get 56 of them there. An old 3DS has 80, and gives 44.
#include <3ds.h>

u32 __ctru_linear_heap_size = 0;
// libctru's own 32 KB is close to what loading and posing a big model takes. Running over the
// end is a crash.
u32 __stacksize__ = 128 * 1024;

void __real___system_allocateHeaps(void);

void __wrap___system_allocateHeaps(void)        // -Wl,--wrap in the Makefile
{
	Handle limit = 0;
	if (R_SUCCEEDED(svcGetResourceLimit(&limit, CUR_PROCESS_HANDLE))) {
		ResourceLimitType what = RESLIMIT_COMMIT;
		s64 most = 0, used = 0;
		svcGetResourceLimitLimitValues(&most, limit, &what, 1);
		svcGetResourceLimitCurrentValues(&used, limit, &what, 1);
		svcCloseHandle(limit);
		if (most - used > 100 << 20)
			__ctru_linear_heap_size = 56 << 20;
		else if (most - used > 72 << 20)
			__ctru_linear_heap_size = 44 << 20;
	}
	__real___system_allocateHeaps();
}
