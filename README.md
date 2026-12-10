# Thumby: 4 keys swiping gestures keyboard powered by ZMK

With only 4 keys we map them to **73** default keys!  

![Keyboard layout](assets/keyboard-layout.png)

- **red**: physical key
- **light** red: virtual tap key (combo like)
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

We have those 3 integrated "layers" into swipe.c (base, shifted and numeric) and I want to remove them from there to make a keyboard of 73 virtual keys, that way can
configure layers, holds and tap dance from ZMK without implementing myself and
make swipe.c much more reduced and concise.
I want to still be able to create another long gestures like the gesture_bootloader.
Can we do that?

That way the gestures, physical and virtual keys can be swapped with no problem
in ZMK layers.
