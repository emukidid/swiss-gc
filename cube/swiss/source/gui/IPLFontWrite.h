/* -----------------------------------------------------------
      IPLFontWrite.h - Font blitter for IPL ROM fonts
	      - by emu_kidid
	   
      Version 1.0 11/11/2009
        - Initial Code
   ----------------------------------------------------------- */

#ifndef IPLFontWrite_H
#define IPLFontWrite_H

#include "FrameBufferMagic.h"
#include "input.h"

#define wait_press_A() ({while((padsButtonsHeld() & BUTTON_A)){VIDEO_WaitVSync();} while(!(padsButtonsHeld() & BUTTON_A)){VIDEO_WaitVSync();}})
#define wait_press_AB() ({ \
	u32 btns; \
	while(((btns=padsButtonsHeld()) & (BUTTON_A|BUTTON_B))){VIDEO_WaitVSync();} \
	while(!((btns=padsButtonsHeld()) & (BUTTON_A|BUTTON_B))){VIDEO_WaitVSync();} \
	!(btns & BUTTON_B); \
})

#define ALIGN_LEFT 0
#define ALIGN_CENTER 1
#define ALIGN_RIGHT 2

extern GXColor defaultColor;
extern GXColor disabledColor;
extern GXColor deSelectedColor;
extern char txtbuffer[2048];

void init_font(void);
void drawString(int x, int y, const char *string, float scale, int align, GXColor fontColor);
void drawStringWithCaret(int x, int y, const char *string, float scale, int align, GXColor fontColor, int caretPosition, GXColor caretColor);
void drawStringEllipsis(int x, int y, const char *string, float scale, int align, GXColor fontColor, bool rotateVertical, int maxSize);
int GetFontHeight(float scale);
int GetTextSizeInPixels(const char *string);
float GetTextScaleToFitInWidth(const char *string, int width);
float GetTextScaleToFitInWidthWithMax(const char *string, int width, float max);

#endif
