# MACDP_MultiTF

Shows the DiNapoli MACD Predictor of higher timeframes (M20, H1, H4, D1, W1, Monthly, Quarterly) on a lower-timeframe chart. Each higher timeframe is calculated on a hidden reference chart that the study opens on demand, and is drawn as a stepped line on the current chart.

## Versions

Versions are git tags: `macdp_multitf-v1`, `macdp_multitf-v2`, `macdp_multitf-v3`.

- **V1**: First working version: one study instance shows the MACD Predictor of one higher timeframe.
- **V2**: 7-in-1 manager: one study, seven higher timeframes, one Control Bar button each.
- **V3**: Higher-timeframe values shifted forward by one higher-timeframe bar.
