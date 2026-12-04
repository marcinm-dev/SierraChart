# HighlightBar MACDP CROSS

Two small ACSIL studies that colour a bar on the main price panel when its Low (or High) goes through the DiNapoli MACD Predictor line after the bars before it stayed on the other side of the line. They do not recompute the predictor: they read the line from the [MACDPredictor](../MACDPredictor/) study that is already on the same chart. Each study is its own source file and builds to its own DLL.

Status: both studies were built and tried on a chart by their author (V1).

## Studies

| File | Bar is coloured when | Colour | Button | Caption |
|---|---|---|---|---|
| `HighlightBar_UpStopGrabber.cpp` | `Low` is below the line, and the two nearest earlier bars that did not close exactly on the line both closed above it | green | 70 | `UP SG` |
| `HighlightBar_DownStopGrabber.cpp` | `High` is above the line, and the two nearest earlier bars that did not close exactly on the line both closed below it | red | 71 | `DN SG` |

The two studies are mirror images of each other. The comparison with the line is strict (`<` and `>`). The Open of the bar is not tested: a bar that opens on the far side of the line already has its Low (or High) through it, and a bar that opens on the near side has to reach the line with its Low (or High).

Which line belongs to which bar: MACDPredictor draws its line shifted forward by one bar, so the line under bar `k` is the predictor value of bar `k-1`. The studies compare every bar with the line as it is drawn on the chart. A bar that closed exactly on its line decides nothing and is skipped when looking back for the two bars.

## MACDPredictor

The studies find MACDPredictor on the same chart by its name, `DiNapoli MACD Predictor`. If that fails, pick it in the input `MACDP (manual)` (study and subgraph). Put these studies below MACDPredictor in the study list so that they are calculated after it.

When MACDPredictor is switched off with its own button, its history is no longer updated, so the studies colour nothing and show a red text on the chart (`Turn on MACDPredictor`). When MACDPredictor is not found at all, they show another red text at once, also when no data is streaming. The two texts sit at different heights, so both can be read when both studies are on the chart.

## Control Bar buttons

The button number is an input (`Numer Przycisku`) and must match the Custom Study button number added to the Control Bar. The show/hide logic is the "Master State" pattern of MACDPredictor and DMA3x3, the same as in the [Highlight Bar](../Highlight%20Bar/) studies.

## Building

Copy the `.cpp` files into your Sierra Chart `ACS_Source` folder and build the 64-bit DLL with **Analysis > Build Custom Studies DLL**.

## Versions

Versions are git tags: `highlightbar_upstopgrabber-v1`, `highlightbar_downstopgrabber-v1`.

- **V1**: Stop Grabber UP (green) and Stop Grabber DOWN (red): a bar is coloured when its Low (High) goes through the DiNapoli MACD Predictor line after the two nearest earlier bars that did not close exactly on the line stayed on the other side of it. Each study has its own Control Bar show/hide button, finds MACDPredictor by name with a manual input as a fallback, and shows a red text on the chart when MACDPredictor is switched off or missing.
