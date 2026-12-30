# How it works

Everything here was measured on the Steam version 1.9.8.

## What the game does

KCD renders the scene in 16-bit float. Its last HDR pass puts a film curve over it and writes the result into 8-bit targets between 0 and 1. Anti-aliasing, sharpening, menus and HUD follow in 8 bit. A sky that is four times as bright as a white wall ends up as the same white, and because each colour channel stops at 1.0 on its own, bright colours are bleached on the way.

## What the plugin does

`KCDHDR.asi` uses no address of the game's code. It works at the Direct3D 11 level:

1. **Swap chain.** The game gets an ordinary texture as its back buffer. The real swap chain is 10 bit, HDR10 (BT.2020, PQ). With frame generation from the DLSS mod (1.2.0 or newer) that mod owns the swap chain and asks this one for the HDR10 step, so generated frames are HDR too.
2. **Shaders.** Nine pixel shaders are replaced, recognised by checksum: four versions of the tone mapping, two of the temporal anti-aliasing, sharpening, lens effects and the stretch to the screen. With values between 0 and 1 the replacements give the same result as the originals.
3. **16-bit targets.** From the tone mapping to the end of the frame every 8-bit target of the screen's size (or a half, quarter, eighth) is swapped for a 16-bit float twin. The game's own textures stay as they are.
4. **Output.** The finished picture is converted to HDR10 for the display's peak brightness. Above half way between white and the peak it rolls off smoothly instead of clipping.

If one of the steps fails, the game keeps its own picture, and `KCDHDR.log` says why.

## Tone mapping

Up to a start point (30 % of white) the picture is the game's own. Above it the film curve goes on with the slope it has there instead of flattening out. Two versions of the bright parts are mixed at equal brightness:

- the bleached colour of the original;
- the scene's own colour, sent through the game's film curve and colour chart. It is squeezed into the chart's range first and the squeeze is undone afterwards (an idea from RenoDX).

Strongly saturated colours can be read as P3 instead of BT.709, which takes them beyond what SDR can show.

| Look | Highlights | Colour | Beyond SDR | Glow |
|---|---|---|---|---|
| Neutral | 0.50 | 0.50 | 0 | 1.00 |
| Balanced (default) | 1.00 | 0.70 | 1.00 | 0.75 |
| Strong | 1.40 | 0.90 | 1.00 | 0.50 |

Measured brightness (99th percentile, paper white 203 nits, 1000 nit display):

| Scene | Original | Neutral | Balanced | Strong |
|---|---|---|---|---|
| Lake, noon | 198 | 270 | 328 | 455 |
| Village, noon | 157 | 187 | 263 | 428 |
| Sun in view | 181 | 289 | 306 | 415 |

Shadows at night are unchanged, torches reach about 600 nits.

## Menus and HUD

Menus and HUD are blended into the 16-bit picture exactly as before. To dim them alone, the scene is scaled up just before the first menu draw and the whole picture back down at the end.

Some of the game's menu shaders return a transparency below 0 while something fades out. An 8-bit target cuts that off, a 16-bit one would subtract light and leave black patches. The plugin uses copies of these shaders with the limit switched on.

While saving, the game shows frames without a 3D scene and draws on top of what is on its screen. The plugin keeps the last HDR picture there until the game clears the screen.
