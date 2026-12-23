/* host tests: S6d thrash latch */
#include <stdio.h>
#include "../wd24adv_s6d_thrash.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; \
	printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void)
{
	struct wd24s6d_thrash t;
	u32 i;

	wd24s6d_thrash_init(&t, 4);
	CHECK(wd24s6d_thrash_note(&t, 0) == 0, "first win");
	CHECK(t.switches == 0 && !t.latched, "quiet after first");
	CHECK(wd24s6d_thrash_note(&t, 0) == 0, "same win resets");
	CHECK(t.switches == 0, "still quiet");

	CHECK(wd24s6d_thrash_note(&t, 0x10) == 0, "forward scan");
	CHECK(t.switches == 0, "forward scan is not thrash");
	CHECK(wd24s6d_thrash_note(&t, 0) == 0, "back 1");
	CHECK(wd24s6d_thrash_note(&t, 0x10) == 0, "forward 2");
	CHECK(wd24s6d_thrash_note(&t, 0) == 0, "back 2");
	CHECK(wd24s6d_thrash_note(&t, 0x10) == -1, "alternation latches");
	CHECK(t.latched && t.trips == 1, "latched");
	CHECK(wd24s6d_thrash_note(&t, 0x10) == -1, "stays latched");

	wd24s6d_thrash_reset(&t);
	CHECK(!t.latched && t.trips == 1, "reset clears latch, keeps trips");
	CHECK(wd24s6d_thrash_note(&t, 0) == 0, "works after reset");

	/* quiet mid-stream clears the counter */
	wd24s6d_thrash_init(&t, 3);
	CHECK(wd24s6d_thrash_note(&t, 0) == 0, "a");
	CHECK(wd24s6d_thrash_note(&t, 16) == 0, "b sw1");
	CHECK(wd24s6d_thrash_note(&t, 16) == 0, "quiet same");
	CHECK(t.switches == 0, "quiet cleared");
	CHECK(wd24s6d_thrash_note(&t, 0) == 0, "sw1 again");
	CHECK(wd24s6d_thrash_note(&t, 16) == 0, "sw2");
	CHECK(wd24s6d_thrash_note(&t, 0) == -1, "sw3 latches");

	/* A stay between crossings is what a 640x480 paint does. Thirty-two
	 * crossings with no stay is the latch. The same crossings with a
	 * stay after each one are not.
	 */
	wd24s6d_thrash_init(&t, WD24S6D_THRASH_BOUND_DEFAULT);
	for (i = 0; i < WD24S6D_THRASH_BOUND_DEFAULT + 8u; i++) {
		CHECK(wd24s6d_thrash_note(&t, i * 16u) == 0, "cross %u", i);
		wd24s6d_thrash_quiet(&t);
		CHECK(t.switches == 0 && !t.latched, "stay %u", i);
	}

	/* A shadow memcpy walks windows 0,16,32,48,64 and starts over.
	 * That must not latch. The bound stays for adjacent alternation.
	 */
	wd24s6d_thrash_init(&t, WD24S6D_THRASH_BOUND_DEFAULT);
	for (i = 0; i < 64; i++) {
		u32 win = (i % 5u) * 16u;

		CHECK(wd24s6d_thrash_note(&t, win) == 0, "scan %u", i);
		CHECK(!t.latched, "scan latch %u", i);
	}

	/* default bound */
	wd24s6d_thrash_init(&t, 0);
	CHECK(t.bound == WD24S6D_THRASH_BOUND_DEFAULT, "default bound");
	/* Adjacent alternation latches once the back-and-forth count
	 * reaches the bound. The first forward step is a scan, not thrash.
	 */
	{
		int latched_at = -1;

		for (i = 0; i < WD24S6D_THRASH_BOUND_DEFAULT + 4u; i++) {
			u32 win = (i & 1) ? 0x10u : 0u;
			int r = wd24s6d_thrash_note(&t, win);

			if (r == -1) {
				latched_at = (int)i;
				break;
			}
		}
		CHECK(latched_at == (int)WD24S6D_THRASH_BOUND_DEFAULT + 1,
		      "bound trip at %d", latched_at);
	}

	if (fails) {
		printf("test_s6d_thrash: %d/%d FAILED\n", fails, checks);
		return 1;
	}
	printf("test_s6d_thrash: %d checks OK\n", checks);
	return 0;
}
