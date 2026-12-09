#pragma once

/* Physical key indices */
#define TOP_LEFT_SWITCH     0
#define TOP_RIGHT_SWITCH    1
#define BOTTOM_LEFT_SWITCH  2
#define BOTTOM_RIGHT_SWITCH 3

/* Virtual grid positions */
#define TOP_LEFT_KEY     0
#define TOP_KEY          1
#define TOP_RIGHT_KEY    2
#define LEFT_KEY         3
#define CENTER_KEY       4
#define RIGHT_KEY        5
#define BOTTOM_LEFT_KEY  6
#define BOTTOM_KEY       7
#define BOTTOM_RIGHT_KEY 8

/* Position taps: 0-8 */
#define TOP_LEFT_TAP     0
#define TOP_TAP          1
#define TOP_RIGHT_TAP    2
#define LEFT_TAP         3
#define CENTER_TAP       4
#define RIGHT_TAP        5
#define BOTTOM_LEFT_TAP  6
#define BOTTOM_TAP       7
#define BOTTOM_RIGHT_TAP 8

/* Top-left: 9-14 */
#define TOP_LEFT_SWIPE_RIGHT           9
#define TOP_LEFT_SWIPE_RIGHT_LONG     10
#define TOP_LEFT_SWIPE_DOWN           11
#define TOP_LEFT_SWIPE_DOWN_LONG      12
#define TOP_LEFT_SWIPE_DOWN_RIGHT     13
#define TOP_LEFT_SWIPE_DOWN_RIGHT_LONG 14

/* Top: 15-22 */
#define TOP_SWIPE_LEFT                 15
#define TOP_SWIPE_RIGHT                16
#define TOP_SWIPE_DOWN                 17
#define TOP_SWIPE_DOWN_LONG            18
#define TOP_SWIPE_DOWN_LEFT            19
#define TOP_SWIPE_DOWN_LEFT_LONG       20
#define TOP_SWIPE_DOWN_RIGHT           21
#define TOP_SWIPE_DOWN_RIGHT_LONG      22

/* Top-right: 23-28 */
#define TOP_RIGHT_SWIPE_LEFT           23
#define TOP_RIGHT_SWIPE_LEFT_LONG      24
#define TOP_RIGHT_SWIPE_DOWN           25
#define TOP_RIGHT_SWIPE_DOWN_LONG      26
#define TOP_RIGHT_SWIPE_DOWN_LEFT      27
#define TOP_RIGHT_SWIPE_DOWN_LEFT_LONG 28

/* Left: 29-36 */
#define LEFT_SWIPE_UP                  29
#define LEFT_SWIPE_DOWN                30
#define LEFT_SWIPE_RIGHT               31
#define LEFT_SWIPE_RIGHT_LONG          32
#define LEFT_SWIPE_UP_RIGHT            33
#define LEFT_SWIPE_UP_RIGHT_LONG       34
#define LEFT_SWIPE_DOWN_RIGHT          35
#define LEFT_SWIPE_DOWN_RIGHT_LONG     36

/* Center: 37-44 */
#define CENTER_SWIPE_UP                37
#define CENTER_SWIPE_UP_RIGHT          38
#define CENTER_SWIPE_RIGHT             39
#define CENTER_SWIPE_DOWN_RIGHT        40
#define CENTER_SWIPE_DOWN              41
#define CENTER_SWIPE_DOWN_LEFT         42
#define CENTER_SWIPE_LEFT              43
#define CENTER_SWIPE_UP_LEFT           44

/* Right: 45-52 */
#define RIGHT_SWIPE_UP                 45
#define RIGHT_SWIPE_DOWN               46
#define RIGHT_SWIPE_LEFT               47
#define RIGHT_SWIPE_LEFT_LONG          48
#define RIGHT_SWIPE_UP_LEFT            49
#define RIGHT_SWIPE_UP_LEFT_LONG       50
#define RIGHT_SWIPE_DOWN_LEFT          51
#define RIGHT_SWIPE_DOWN_LEFT_LONG     52

/* Bottom-left: 53-58 */
#define BOTTOM_LEFT_SWIPE_UP           53
#define BOTTOM_LEFT_SWIPE_UP_LONG      54
#define BOTTOM_LEFT_SWIPE_RIGHT        55
#define BOTTOM_LEFT_SWIPE_RIGHT_LONG   56
#define BOTTOM_LEFT_SWIPE_UP_RIGHT     57
#define BOTTOM_LEFT_SWIPE_UP_RIGHT_LONG 58

/* Bottom: 59-66 */
#define BOTTOM_SWIPE_UP                59
#define BOTTOM_SWIPE_UP_LONG           60
#define BOTTOM_SWIPE_LEFT              61
#define BOTTOM_SWIPE_RIGHT             62
#define BOTTOM_SWIPE_UP_LEFT           63
#define BOTTOM_SWIPE_UP_LEFT_LONG      64
#define BOTTOM_SWIPE_UP_RIGHT          65
#define BOTTOM_SWIPE_UP_RIGHT_LONG     66

/* Bottom-right: 67-72 */
#define BOTTOM_RIGHT_SWIPE_UP          67
#define BOTTOM_RIGHT_SWIPE_UP_LONG     68
#define BOTTOM_RIGHT_SWIPE_LEFT        69
#define BOTTOM_RIGHT_SWIPE_LEFT_LONG   70
#define BOTTOM_RIGHT_SWIPE_UP_LEFT     71
#define BOTTOM_RIGHT_SWIPE_UP_LEFT_LONG 72

/* Special gestures: 73+ */
#define SPECIAL_BOOTLOADER             73
#define BASE_LAYER                     75
#define NUMBER_LAYER                   74

#define THUMBY_STANDARD_GESTURE_COUNT 73
#define THUMBY_GESTURE_COUNT          75
