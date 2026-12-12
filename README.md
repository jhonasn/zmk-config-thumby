# Thumby: 4 keys swiping gestures keyboard powered by ZMK

With only 4 keys we map them to **73** default keys!  

![Keyboard layout](assets/keyboard-layout.png)

- **red**: physical key
- **yellow**: virtual tap key (combo like)
- **white**: short swipe
- **blue**: long swipe

This is done by combining **64** swiping gestures and 9 tapping keys in a virtual 3x3 grid  
Another special gestures can be mapped and layers, holds, tap-dance, etc can be used to expand this keyboard actions even more.  
The inspiration of the gestures come from [Thumb key android keyboard](https://github.com/dessalines/thumb-key) and [Ben Vallack 5 keys keyboard](https://youtu.be/S8INv2Q9GbA).

## Hardware:

- nice!nano V2 clone
- 4 kaihl low profile switches and keycaps
- 150mah lithium battery
- A 3D printed PCB (holding the wires in place)
- A 3D printed case

# How this keyboard work:

## 4 Physical keys:
 - Up left (N)
 - Up right (O)
 - Down left (S)
 - Down right (A)

And of course, all of those keys can be changed, I'm just using thumb key portuguese layout.

## 9 Virtual keys (Combos like):

Virtual keys make keyboard taps to form a 3x3 keyboard from 2x2 physical keys.
 - middle up = Up left + up right (M = N + O)
 - middle left = up left + down left (R = N + S)
 - center = up left + up right + down left + down right (D = N + O + S + A)
 - middle right = up right + down right (E = O + A)
 - middle down = down left + down right (I = S + A)

With that we can form the 3x3 grid like:

**From 2x2**:
```
N O
S A
```

**To 3x3**:
```
N M O
R D E
S I A
```

## Swipe gestures:

For default gestures we have 64 made up from the physical + virtual keys.

### Corners / physical keys:

For corner keys (physical) have 6 gestures + 1 tap and 1 hold.  
To be short, I'll use the default key chars to demonstrate.  
On N top right we have:
1. swipe right: N to M
2. swipe right long: N to M to O
3. swipe down right: N to D
4. swipe down right long: N to D to A
5. swipe down: N to R
6. swipe down long: N to R to S

Same for the other sides:
- top right / O we can swipe left and down
- bottom left / S we can swipe up and right
- bottom right / A we can swipe up and left

Combining those we have 6 swipes for each corner.

#### Note about swipe identification:
To better understand how those swipes work for short and long swipes
lets look in detail to on of those, note that this happens in milliseconds we're magnifying this to understand,
and remember that the gesture identification and output will happen only when all keys are released.

##### Swipe right short:
1. Press and hold N
2. Press and hold O, so now we have N and O hold, so, we have M pressed (N to M)
3. Release both, then identification happens and output proper key assigned to this gesture

##### Swipe right long:
1. Hold N
2. Hold O -> N + O = M = N to M
3. Release N, so now we have only O hold = N to M to O
4. Release O, all keys released: identification and output.


### Virtual keys:

In each virtual key (M R D E I / up left center right down) we have 8 default swipe possibility.
In center key / D:
1. Swipe up: D to M
2. Swipe up right: D to O
3. Swipe right: D to E
4. Swipe down right: D to A
5. Swipe down: D to I
6. Swipe down left: D to S
7. Swipe left: D to R
8. Swipe up left: D to N

For each middle key (up, right, down, left) we have for example to M / up:
1. Swipe left: M to O
2. Swipe right: M to N
3. Swipe down: M to D
4. Swipe down long: M to D to I
5. Swipe down left: M to R
6. Swipe down left long: M to R to S
7. Swipe down right: M to E
8. Swipe down right long: M to E to A

And the same pattern apply to others combining swipe directions:
 - Down / I can swipe to up, left and right
 - Left / R can swipe to up, down and right
 - Right / E can swipe to up, down and left

Now adding all of those gestures + our 9 taps we have 73 virtual keys without counting to hold.

## Custom gestures

We have 73 default swipe gestures as 73 keys in our keymap, but you could want some more complex and longer gestures, for that there is the custom gestures.  
They will not go in the keymap swipes, but externally, like zmk combos but without needing to reference in the keys, the custom gestures work in any layer.

```c
#include "../include/thumby-keys.h"

/ {
    gestures: gestures {
        compatible = "thumby,virtual-keymap-gestures";
        bootloader {
            path = <
                TOP_LEFT_KEY TOP_KEY TOP_RIGHT_KEY
                RIGHT_KEY BOTTOM_RIGHT_KEY BOTTOM_KEY
                BOTTOM_LEFT_KEY LEFT_KEY TOP_LEFT_KEY
            >;
            bindings = <&bootloader>;
        };
        base_layer {
            path = <TOP_KEY CENTER_KEY TOP_KEY>;
            bindings = <&to 0>;
        };
        number_layer {
            path = <BOTTOM_KEY CENTER_KEY BOTTOM_KEY>;
            bindings = <&to 1>;
        };
    };

    keymap {
...
```


## Input modes

Swiping gestures are nice, but sometimes we need the good old regular key presses like for mouse emulation in the keys, for that cases we can enable the regular (direct) mode pointing the layer that will behave like that in the thumby.overlay file, so that the pointed layer you map the 4 keys the way you want.  
In the direct mode none of the gestures will work, not even the custom ones, so don't forget to create a way out!

```c
// --- thumby.overlay ---
...
    kscan0: kscan {
        compatible = "thumby,kscan-gesture";

        transition-debounce-ms = <30>;
        gesture-hold-timeout-ms = <200>;
        scan-interval-ms = <2>;
        direct-layers = <3 4>;
...

// --- thumby-keymap ---
...
    keymap {
        compatible = "zmk,keymap";
        #include "thumby-virtual-keymap.dtsi"

        mouse_layer {
            display-name = "Base";
            bindings = <
                  &kp LEFT  /* top left */
                  &kp RIGHT /* top right */
                  &kp DOWN  /* bottom left */
                  &kp UP    /* bottom right */
              >;
        };
...
```
```

```
