# HighlightBar MACDP CROSS

Small ACSIL studies that colour a bar on the main price panel by its relation to the DiNapoli MACD Predictor line. There are two kinds: the Stop Grabber pair (the Low or High of the bar goes through the line after the bars before it stayed on the other side) and the MACDP Close pair (the Close of the bar is on one side of the line, or exactly on it). They do not recompute the predictor: they read the line from the [MACDPredictor](../MACDPredictor/) study that is already on the same chart. Each study is its own source file and builds to its own DLL.

Status: all four studies were built and tried on a chart by their author (V1 of each kind).

## Stop Grabber (UP and DOWN)

| File | Bar is coloured when | Colour | Button | Caption |
|---|---|---|---|---|
| `HighlightBar_StopGrabberUp.cpp` | `Low` is below the line, and the two nearest earlier bars that did not close exactly on the line both closed above it | green | 70 | `SG UP` |
| `HighlightBar_StopGrabberDown.cpp` | `High` is above the line, and the two nearest earlier bars that did not close exactly on the line both closed below it | red | 71 | `SG DOWN` |

The two studies are mirror images of each other. The comparison with the line is strict (`<` and `>`). The Open of the bar is not tested: a bar that opens on the far side of the line already has its Low (or High) through it, and a bar that opens on the near side has to reach the line with its Low (or High).

Which line belongs to which bar: MACDPredictor draws its line shifted forward by one bar, so the line under bar `k` is the predictor value of bar `k-1`. The studies compare every bar with the line as it is drawn on the chart. A bar that closed exactly on its line decides nothing and is skipped when looking back for the two bars.

## MACDP Close (UP and DOWN)

| File | Bar is coloured when | Colour | Button | Caption |
|---|---|---|---|---|
| `HighlightBar_MACDP_Up_Close.cpp` | `Close` is above the line | green, blue when `Close` is exactly on the line | 72 | `MACDP UP` |
| `HighlightBar_MACDP_Down_Close.cpp` | `Close` is below the line | red, blue when `Close` is exactly on the line | 73 | `MACDP DOWN` |

These two studies are the simple kind: only the Close of the bar itself is compared with the line, no earlier bars are looked at. The comparison is strict and exact, with no tolerance; a Close exactly on the line gets the second subgraph colour, blue, which can be changed in the study settings. The line is the one drawn under the bar, as for Stop Grabber (see above).

There is no guard for the warm-up of MACDPredictor: its line is 0 before its first value, so MACDP Close UP colours every bar of that stretch green (a Close is above 0), and MACDP Close DOWN colours nothing there. The bar that is still forming can change its colour with every tick until it closes.

## MACDPredictor

The studies find MACDPredictor on the same chart by its name, `DiNapoli MACD Predictor`. If that fails, pick it in the input `MACDP (manual)` (study and subgraph). Put these studies below MACDPredictor in the study list so that they are calculated after it.

When MACDPredictor is switched off with its own button, its history is no longer updated, so the studies colour nothing and show a red text on the chart (`Turn on MACDPredictor`). When MACDPredictor is not found at all, they show another red text at once, also when no data is streaming. The UP and DOWN studies of one kind show their texts at different heights, so both can be read. The two UP studies (and the two DOWN studies) use the same height, so on a chart that holds both kinds one text covers the other.

## Control Bar buttons

The button number is an input (`Numer Przycisku`) and must match the Custom Study button number added to the Control Bar. The show/hide logic is the "Master State" pattern of MACDPredictor and DMA3x3, the same as in the [Highlight Bar](../Highlight%20Bar/) studies. Buttons 70 and 71 belong to Stop Grabber, buttons 72 and 73 to MACDP Close.

## Building

Copy the `.cpp` files into your Sierra Chart `ACS_Source` folder and build the 64-bit DLL with **Analysis > Build Custom Studies DLL**.

## Versions

Versions are git tags: `highlightbar_upstopgrabber-v1`, `highlightbar_downstopgrabber-v1`, `highlightbar_macdp_up_close-v1`, `highlightbar_macdp_down_close-v1`.

- **V1**: Stop Grabber UP (green) and Stop Grabber DOWN (red): a bar is coloured when its Low (High) goes through the DiNapoli MACD Predictor line after the two nearest earlier bars that did not close exactly on the line stayed on the other side of it. Each study has its own Control Bar show/hide button, finds MACDPredictor by name with a manual input as a fallback, and shows a red text on the chart when MACDPredictor is switched off or missing.
- **MACDP Close V1**: MACDP Close UP (green) and MACDP Close DOWN (red): a bar is coloured when its Close is above (UP) or below (DOWN) the DiNapoli MACD Predictor line, and blue when the Close is exactly on the line. Each study has its own Control Bar show/hide button (72 and 73), finds MACDPredictor by name with a manual input as a fallback, and shows a red text on the chart when MACDPredictor is switched off or missing. Same shell as Stop Grabber; only the bar condition differs.
