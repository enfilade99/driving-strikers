#pragma once

/* DC99: if the console crashes or stops drawing, say so on the TV, with enough detail to find the
 * cause from a photo (addresses are looked up in funcs.txt of the same build). Costs nothing while
 * all is well. Does nothing on other platforms. */

void dc99_debug_start();

/* What the game is busy with, e.g. the file being loaded. The text is copied */
void dc99_doing(const char* what);

/* Something that should finish by itself (the boot logos): complain if it takes longer than this
 * many seconds even though pictures are still being drawn. 0 = finished */
void dc99_expect_done_in(int seconds);

void dc99_run_tests();
