# MACDP_MultiTF

Shows the DiNapoli MACD Predictor of higher timeframes (M20, H1, H4, D1, W1, Monthly, Quarterly) on a lower-timeframe chart. Each higher timeframe is calculated on a hidden reference chart that the study opens on demand, and is drawn as a stepped line on the current chart.

## Versions

Versions are git tags: `macdp_multitf-v1`, `macdp_multitf-v2`, `macdp_multitf-v3`, `macdp_multitf-v4`.

- **V1**: First working version: one study instance shows the MACD Predictor of one higher timeframe.
- **V2**: 7-in-1 manager: one study, seven higher timeframes, one Control Bar button each.
- **V3**: Higher-timeframe values shifted forward by one higher-timeframe bar.
- **V4**: The hidden reference chart of an intraday timeframe takes the session times and the time zone of the current chart, so the values come from the right higher-timeframe bar. The Weekly and Daily input names and the monthly button label (MACD M1) were renamed.

## Notes

- The version numbers are the number of the author's working session. There is no saved code for session 0 (a question about how many daily bars must be loaded in the background to draw a higher-timeframe MACD Predictor correctly; its answer is not a code change).
- V1 is the first study (function `scsf_MACDP_MultiTF`, DLL name `MACDP_MultiTF`): one instance per higher timeframe. V2 to V4 are the manager study (function `scsf_MACDP_MultiTF2`, DLL name `MACDP_MultiTF2`) that handles all seven higher timeframes in one instance; the "2" stays in those names inside the code.
- V3 contains a forward projection block that was still unfinished when the snapshot was saved (the line is not yet extended to the end of the current higher-timeframe bar). V4 keeps this block unchanged.
- The history was added to this repository later, from the author's own notes. The commit date of each version is the date on which that code snapshot was saved (US Eastern time), not the day it was uploaded. The code is copied unchanged, including the Polish comments.
