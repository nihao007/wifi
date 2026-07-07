#ifndef __DISPLAY_H
#define __DISPLAY_H

extern void displayInit(void);
extern void displayStart(void);
extern void displayStop(void);
extern void displayWake(void);
extern bool displayIsActive(void);
extern void displaySetEmoji(const char *emoji);

#endif