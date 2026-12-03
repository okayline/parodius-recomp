#pragma once
/* Announcer clip tracking (src/voices.c). */
int VoiceCurrentClip(void);   /* 1..229 = sheet voice.NNN, 0 none yet */
void VoicesAfterFrame(void);
/* The clip that is still being spoken (1..229, 0 = none). frames_left counts
 * the video frames until it ends, and frames_total is its whole length. */
int VoiceActiveClip(int *frames_left, int *frames_total);
