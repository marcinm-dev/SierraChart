# MACDP_MultiTF

Shows the DiNapoli MACD Predictor of higher timeframes (M20, H1, H4, D1, W1, Monthly, Quarterly) on a lower-timeframe chart. Each higher timeframe is calculated on a hidden reference chart that the study opens on demand, and is drawn as a stepped line on the current chart.

## Versions

Versions are git tags: `macdp_multitf-v1`, `macdp_multitf-v2`, `macdp_multitf-v3`, `macdp_multitf-v4`, `macdp_multitf-v5`, `macdp_multitf-v6`.

- **V1**: First working version: one study instance shows the MACD Predictor of one higher timeframe.
- **V2**: 7-in-1 manager: one study, seven higher timeframes, one Control Bar button each.
- **V3**: Higher-timeframe values shifted forward by one higher-timeframe bar.
- **V4**: The hidden reference chart of an intraday timeframe takes the session times and the time zone of the current chart, so the values come from the right higher-timeframe bar. The Weekly and Daily input names and the monthly button label (MACD M1) were renamed.
- **V5**: The hidden reference chart takes the symbol and the continuous futures option of the current chart. For H4, H1 and M20 a small helper study (`MACDP Ref Range`, added to the reference chart by the manager) sets the date range of the reference chart (50 days, ending 3 days after the last bar of the current chart), so the line is drawn when the date of the chart is moved into the past and in Bar Replay. The helper reads its inputs on every chart update, so it does not depend on Sierra Chart calling it after the manager has written them. New input: range of the reference chart by the helper study (yes or no). The default of Min Bars HTF is now 100 (a saved instance keeps its value).
- **V6**: Two fixes in how the line of a higher timeframe is placed on the current chart. (1) A bar of the current chart is now mapped to the reference bar that contains it; the nearest match used before could put the step about half a reference bar too early. (2) For D1, W1, Monthly and Quarterly the bar is mapped by its trading day, so the evening session (from 18:00) and Sunday evening already belong to the next D1 and W1 bar instead of the previous one. The helper study now also sets the date range of the reference charts of D1, W1, Monthly and Quarterly: it starts before the first bar of the current chart by Min Bars + 10 bars of that timeframe (converted to calendar days), so the line covers the whole chart; the input name of the helper option now ends with "(wszystkie przyciski)" (all buttons). More diagnostic lines ("MACDP DIAG map") are written to the Message Log.

## Notes

- The version numbers are the number of the author's working session. There is no saved code for session 0 (a question about how many daily bars must be loaded in the background to draw a higher-timeframe MACD Predictor correctly; its answer is not a code change).
- V1 is the first study (function `scsf_MACDP_MultiTF`, DLL name `MACDP_MultiTF`): one instance per higher timeframe. V2 to V6 are the manager study (function `scsf_MACDP_MultiTF2`, DLL name `MACDP_MultiTF2`) that handles all seven higher timeframes in one instance; the "2" stays in those names inside the code. Since V5 the same file also holds the helper study `scsf_MACDP_RefRange`, which the manager finds by the file name `MACDP_MultiTF` and the graph name "MACDP Ref Range": do not rename the file, the function or the graph name.
- V3 contains a forward projection block that was still unfinished when the snapshot was saved (the line is not yet extended to the end of the current higher-timeframe bar). V4 to V6 keep this block unchanged; it still does not work.
- V5 and V6 write diagnostic lines ("MACDP DIAG", "MACDP DIAG map" and "MACDP RefRange DIAG") to the Message Log when a reference chart is opened, when its range changes and at every full recalculation.
- The history was added to this repository later, from the author's own notes. The commit date of each version is the date on which that code snapshot was saved (US Eastern time), not the day it was uploaded. The code is copied unchanged, including the Polish comments.
