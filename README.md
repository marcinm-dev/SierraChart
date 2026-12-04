# SierraChart

Custom studies for [Sierra Chart](https://www.sierrachart.com/) written in ACSIL (C++). Each study lives in its own folder with its source file and a README that describes what it does, how to build it and what it cannot do.

## Studies

| Study | What it does | Latest version |
|---|---|---|
| [ChangeInterval](ChangeInterval/) | Two Control Bar buttons, 20M and 3M, that change the chart interval to 20 or 3 minutes with one click, by sending the interval command to the chart window. | V2 (`changeinterval-v2`) |
| [ChartInfo](ChartInfo/) | A single header line pinned to a corner of the chart: market date and time, range of the visible bars and a colored bar count. | V6 (`chartinfo-v6`) |
| [D1BarReplay](D1BarReplay/) | Lets daily and higher-timeframe historical charts show the state of a trading day as of any moment of a Bar Replay. Works on chart data in memory only. | V1 (`d1barreplay-v1`) |
| [DetrendedOscillator](DetrendedOscillator/) | DiNapoli Detrended Oscillator (close minus a 7-bar SMA) in its own pane with levels at 0 and +/-100. | V8 (`detrendedoscillator-v8`) |
| [DiNapoliABC](DiNapoliABC/) | DiNapoli expansion drawn with three clicks (points A, B, C): 0.618, 1.000 and 1.618 levels from point C, ring markers, optional text prefix and Control Bar buttons. | V26 (`dinapoliabc-v26`) |
| [DiNapoliRetracement](DiNapoliRetracement/) | DiNapoli retracement grids drawn with two clicks: a Focus point and one or more Reaction points give the 0.382, 0.618 and 1.000 levels. Has Control Bar buttons. | V26 (`dinapoliretracement-v26`) |
| [DMA3x3](DMA3x3/) | Displaced Moving Average 3x3 (SMA of the last 3 closes shifted forward by 3 bars) with a Control Bar show/hide button. | V2 (`dma3x3-v2`) |
| [FibonacciGrid](FibonacciGrid/) | Fibonacci grid of up to 10 levels drawn with two clicks between swing points (wick snapping), with four presets, a settings window and Control Bar buttons. | V23 (`fibonaccigrid-v23`) |
| [Highlight Bar](Highlight%20Bar/) | Ten small studies that colour a bar on the price panel when it meets one condition: a new lower low, higher high, higher low or lower high, or a close in the top or bottom 25% or 50% of the bar range. Each has a Control Bar show/hide button. | V1 (`highlightbar-v1`) |
| [HighlightBar MACDP CROSS](HighlightBar%20MACDP%20CROSS/) | Four small studies in two kinds that colour a bar by its relation to the DiNapoli MACD Predictor line. Stop Grabber UP and DOWN: the Low or High goes through the line after the two earlier bars stayed on the other side of it. MACDP Close UP and DOWN: the Close is above or below the line, blue when exactly on it. Each has a Control Bar show/hide button. | V1 (`highlightbar_upstopgrabber-v1`, `highlightbar_downstopgrabber-v1`, `highlightbar_macdp_up_close-v1`, `highlightbar_macdp_down_close-v1`) |
| [HorizontalGrid](HorizontalGrid/) | Dotted horizontal price grid drawn with GDI; the step is chosen automatically and the Y-axis scale labels follow it (tuned for ES). | V10 (`horizontalgrid-v10`) |
| [MACDP_MultiTF](MACDP_MultiTF/) | DiNapoli MACD Predictor of higher timeframes (M20 up to Quarterly) drawn as a stepped line on a lower-timeframe chart; one study, one Control Bar button per timeframe. | V11 (`macdp_multitf-v11`) |
| [MACDPredictor](MACDPredictor/) | DiNapoli MACD Predictor with a Control Bar toggle. | V5 (`macdpredictor-v5`) |
| [ScreenShooter](ScreenShooter/) | Screenshot tool for Sierra Chart in three parts: an ACSIL study saves the chart, a Python engine turns it into a Trade Navigator style PNG with a header and tinted axes, and a Python note window sets the screenshot number. | V28 (`screenshooter-v28`) |
| [VerticalGrid](VerticalGrid/) | Dotted vertical time grid drawn with GDI; the line spacing follows the chart interval (daily, weekly, monthly, yearly), like TradeNavigator. | V11 (`verticalgrid-v11`) |

## Other tools

| Tool | What it does | Latest version |
|---|---|---|
| [IntervalTimer](IntervalTimer/) | A small Python (tkinter) desktop timer: counts down a set interval, plays a sound at the end and repeats. Not a Sierra Chart study. | V8 (`intervaltimer-v8`) |
| [RenameTool](RenameTool/) | A small Python (tkinter) desktop tool that renames the files of one folder to a fixed series of names and can add a numeric prefix. Not a Sierra Chart study. | V1 (`renametool-v1`) |

## Building a study

1. Copy the study's `.cpp` file into your Sierra Chart `ACS_Source` folder.
2. In Sierra Chart choose **Analysis > Build Custom Studies DLL**, select the file and build the 64-bit DLL.

## Versions

Versions of a study are git tags named `<study>-v<n>` (for example `chartinfo-v5`). Open the tag to see the exact source of that version. The history of a single study is the history of its folder.
