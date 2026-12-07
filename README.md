Hi, I have this Thumby keyboard running with ZMK

Hardware:
nice!nano V2 clone
4 physical keys: N, O, S, A
GPIO pins: 2, 4, 5, 7
Firmware
Custom ZMK behavior: zmk,behavior-swipe
Main implementation: src/swipe.c
Keymap: config/thumby.keymap
Custom logical definitions: include/dt-bindings/behaviors/thumby.h
Working features
Single-key gestures / virtual keys (same as combos)
Multi-key gestures.
Shift and numeric output selection.
Special gestures: plus, left brace, bootloader.
Hold support configured directly in thumby.keymap.
Single-key taps and gestures.
Important working configuration
dts
hold-timeout-ms = <500>;
transition-debounce-ms = <50>;
How gestures work: gestures identification happens when all keys are released
and swipes are always "connected"/holding a button, transition-debounce-ms is needed
only to catch virtual keys transition.

# How the keyboard work:

## Physical keys:
 - Up left (N)
 - Up right (O)
 - Down left (S)
 - Down right (A)

## Virtual keys (Combos like):

Virtual keys make keyboard taps to form a 3x3 keyboard from 2x2 physical keys.
 - middle up = Up left + up right (M = N + O)
 - middle left = up left + down left (R = N + S)
 - center = up left + up right + down left + down right (D = N + O + S + A)
 - middle right = up right + down right (E = O + A)
 - middle down = down left + down right (I = S + A)

with that we can form the 3x3 grid like:
from 2x2:
N O
S A
to 3x3:
N M O
R D E
S I A

## Swipe gestures:

For default gestures we have 64 made up from the physical + virtual keys.

### Corners / physical keys:

For corner keys (physical) have 6 gestures + 1 tap and 1 hold.
to be short, I'll use the default key chars to demonstrate.
on N top right we have:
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
2. Press and hold O, so now we have N and O holded, so, we have M pressed (N to M)
3. Release both, then identification happens and output proper key assigned to this gesture

##### Swipe right long:
1. hold N
2. hold O -> N + O = M = N to M
3. release N, so now we have only O holded = N to M to O
4. release O, all keys released: identification and output.


### Virtual keys:

In each virtual key (M R D E I / up left center right down) we have 8 default swipe possibility.
In center key / D:
1. swipe up: D to M
2. swipe up right: D to O
3. swipe right: D to E
4. swipe down right: D to A
5. swipe down: D to I
6. swipe down left: D to S
7. swipe left: D to R
8. swipe up left: D to N

For each middle key (up, right, down, left) we have for example to M / up:
1. swipe left: M to O
2. swipe right: M to N
3. swipe down: M to D
4. swipe down long: M to D to I
5. swipe down left: M to R
6. swipe down left long: M to R to S
7. swipe down right: M to E
8. swipe down right long: M to E to A

And the same pattern apply to others combining swipe directions:
 - down / I can swipe to up, left and right
 - left / R can swipe to up, down and right
 - right / E can swipe to up, down and left

Now adding all of those gestures + our 9 taps we have 73 virtual keys without counting to hold.

We have those 3 integrated "layers" into swipe.c (base, shifted and numeric) and I want to remove them from there to make a keyboard of 73 virtual keys, that way can
configure layers, holds and tap dance from ZMK without implementing myself and
make swipe.c much more reduced and concise.
I want to still be able to create another long gestures like the gesture_bootloader.
Can we do that?

That way the gestures, physical and virtual keys can be swapped with no problem
in ZMK layers.
