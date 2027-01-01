/* What the top screen has shown (queue.c, the beat); by itself for tour.c, which has the game's own types */
#pragma once
typedef struct { unsigned n, late[4]; unsigned spare_us; } QueueSeen; /* pictures with a beat put on the screen: on it, one vblank late, two, more; what they had waited, all together */
extern QueueSeen queue_seen;
typedef struct { unsigned char gap, wait; signed char late; } QueueLine; /* the last 256 of them: vblanks since the one before, ms it had waited, ms the game was behind its clock */
extern QueueLine queue_line[256];
extern volatile int queue_late_ms;
