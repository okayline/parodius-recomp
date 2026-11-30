#pragma once
/* Announcer clip tracking (src/voices.c). */
int VoiceCurrentClip(void);   /* 1..229 = sheet voice.NNN, 0 none yet */
void VoicesAfterFrame(void);
