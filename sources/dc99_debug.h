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

/* For measuring: a scripted driver that does the same thing offline and online. Test disc word "drive",
 * or DC99_DRIVE=1 on Linux. t = seconds since kick-off */
bool dc99_driving();
void dc99_drive(float t, float& x, float& y, float& boost);
extern float dc99_drive_time;
