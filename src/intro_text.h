#pragma once
#include <stdint.h>
/* Intro text swap (src/intro_text.c). */
void IntroTextInit(void);
void IntroTextAfterFrame(void);
uint64_t IntroTextFingerprint(void);
