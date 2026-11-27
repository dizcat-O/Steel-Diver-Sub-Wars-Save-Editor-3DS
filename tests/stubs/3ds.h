/* Minimal host stand-in for libctru, only what the editor sources touch (used by tests/ui_sim.c). */
#ifndef STUB_3DS_H
#define STUB_3DS_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <time.h>
static inline uint64_t svcGetSystemTick(void) { return 0; }
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64; typedef int32_t s32;
typedef u32 Result;
typedef u32 Handle;
typedef int FS_MediaType;
#define MEDIATYPE_SD 1
#define KEY_A (1u << 0)
#define KEY_B (1u << 1)
#define KEY_SELECT (1u << 2)
#define KEY_START (1u << 3)
#define KEY_DRIGHT (1u << 4)
#define KEY_DLEFT (1u << 5)
#define KEY_DUP (1u << 6)
#define KEY_DDOWN (1u << 7)
#define KEY_R (1u << 8)
#define KEY_L (1u << 9)
#define KEY_X (1u << 10)
#define KEY_Y (1u << 11)
#define KEY_TOUCH (1u << 20)
#define KEY_UP KEY_DUP
#define KEY_DOWN KEY_DDOWN
#define KEY_LEFT KEY_DLEFT
#define KEY_RIGHT KEY_DRIGHT
typedef struct { u16 px, py; } touchPosition;
u32 hidKeysDown(void); u32 hidKeysDownRepeat(void); u32 hidKeysHeld(void); u32 hidKeysUp(void);
void hidTouchRead(touchPosition *t);
void hidSetRepeatParameters(u32 delay, u32 interval);
typedef struct { int dummy; } SwkbdState;
typedef enum { SWKBD_BUTTON_NONE = -1, SWKBD_BUTTON_LEFT = 0, SWKBD_BUTTON_MIDDLE = 1, SWKBD_BUTTON_CONFIRM = 2 } SwkbdButton;
#define SWKBD_TYPE_WESTERN 0
#define SWKBD_NOTBLANK 1
#define SWKBD_ALLOW_HOME 1
#define SWKBD_ALLOW_RESET 2
#define SWKBD_ALLOW_POWER 4
void swkbdInit(SwkbdState *s, int type, int buttons, int maxlen);
void swkbdSetHintText(SwkbdState *s, const char *t);
void swkbdSetInitialText(SwkbdState *s, const char *t);
void swkbdSetValidation(SwkbdState *s, int v, int a, int b);
void swkbdSetFeatures(SwkbdState *s, int f);
SwkbdButton swkbdInputText(SwkbdState *s, char *buf, size_t n);
#endif
