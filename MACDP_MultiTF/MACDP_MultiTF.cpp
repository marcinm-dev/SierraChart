#include "sierrachart.h"

SCDLLName("MACDP_MultiTF")

SCSFExport scsf_MACDP_MultiTF(SCStudyInterfaceRef sc)
{
    // Subgraph[0] — rysowany na bieżącym wykresie (mapowane wartości HTF)
    // Subgraph[1..4] — storage wewnętrzny indeksowany po barach REF wykresu
    SCSubgraphRef Predictor  = sc.Subgraph[0];
    SCSubgraphRef FastEMA    = sc.Subgraph[1];
    SCSubgraphRef SlowEMA    = sc.Subgraph[2];
    SCSubgraphRef SignalLine = sc.Subgraph[3];
    SCSubgraphRef RefMACDP   = sc.Subgraph[4];

    if (sc.SetDefaults)
    {
        sc.GraphName = "DiNapoli MACD Predictor Multi-TF";
        sc.AutoLoop = 0;             // Manual looping — dwie osobne pętle: EMA ref + mapowanie
        sc.UpdateAlways = 0;
        sc.GraphRegion = 0;

        sc.DisplayStudyName = 0;
        sc.DisplayStudyInputValues = 0;
        sc.GlobalDisplayStudySubgraphsNameAndValue = 1;

        sc.Input[0].Name = "Numer Przycisku";
        sc.Input[0].SetInt(3);

        sc.Input[1].Name = "HTF Interwal";
        sc.Input[1].SetCustomInputStrings("M20;H1;H4;D1;W1;Monthly;Quarterly");
        sc.Input[1].SetCustomInputIndex(3);   // domyslnie D1

        sc.Input[2].Name = "Min Bars HTF";
        sc.Input[2].SetInt(30);

        Predictor.Name = "MACDP HTF";
        Predictor.DrawStyle = DRAWSTYLE_LINE;
        Predictor.PrimaryColor = RGB(255, 165, 0);
        Predictor.LineWidth = 1;
        Predictor.GraphicalDisplacement = 1;
        Predictor.DisplayNameValueInDataLine = 0;
        Predictor.DisplayNameValueInWindowsFlags = 1;
        Predictor.IncludeInSpreadsheet = 0;   // Spreadsheet Guard
        Predictor.IncludeInStudySummary = 0;
        Predictor.LineLabel = LL_DISPLAY_VALUE | LL_VALUE_ALIGN_VALUES_SCALE | LL_VALUE_ALIGN_CENTER;

        FastEMA.Name    = "FastEMA_ref";   FastEMA.DrawStyle    = DRAWSTYLE_IGNORE;
        SlowEMA.Name    = "SlowEMA_ref";   SlowEMA.DrawStyle    = DRAWSTYLE_IGNORE;
        SignalLine.Name = "Signal_ref";    SignalLine.DrawStyle  = DRAWSTYLE_IGNORE;
        RefMACDP.Name   = "RefMACDP";      RefMACDP.DrawStyle    = DRAWSTYLE_IGNORE;

        return;
    }

    // --- PERSISTENT VARIABLES ---
    int& refChartNumber = sc.GetPersistentInt(1);
    int& MasterState    = sc.GetPersistentInt(10);
    int& Initialized    = sc.GetPersistentInt(11);
    int& LastHideStudy  = sc.GetPersistentInt(12);

    int Btn     = sc.Input[0].GetInt();
    int HTFIdx  = sc.Input[1].GetIndex();
    int MinBars = sc.Input[2].GetInt();

    // --- ARCHITEKTURA MASTER STATE — INIT ---
    if (Initialized == 0)
    {
        MasterState   = !sc.HideStudy;
        LastHideStudy = sc.HideStudy;
        Initialized   = 1;
    }

    // --- SPRZĘŻENIE ZWROTNE (AutoLoop=0: funkcja wywoluje sie raz na cykl — bez warunku na sc.Index) ---
    if (sc.MenuEventID == Btn)
    {
        MasterState = !MasterState;
        if (MasterState == 1) sc.FlagFullRecalculate = 1;
    }
    else if (sc.HideStudy != LastHideStudy)
    {
        MasterState = !sc.HideStudy;
        if (MasterState == 1) sc.FlagFullRecalculate = 1;
    }

    // --- OTWIERANIE WYKRESU REFERENCYJNEGO (tylko przy pelnym przeliczeniu) ---
    if (sc.IsFullRecalculation)
    {
        s_ACSOpenChartParameters params;
        params.PriorChartNumber = refChartNumber;   // reuse — efektywny lookup
        params.Symbol   = sc.GetRealTimeSymbol();   // ten sam symbol co biezacy wykres
        params.DaysToLoad = 0;                      // tyle samo historii co wykres macierzysty
        params.HideNewChart = 0;                    // ← ZMIANA: tymczasowo widoczny do analizy (docelowo: 1)
        params.UpdatePriorChartNumberParametersToMatch = 1;

        if (HTFIdx <= 2)   // M20=0, H1=1, H4=2 — intraday
        {
            params.ChartDataType = INTRADAY_DATA;
            params.IntradayBarPeriodType = IBPT_DAYS_MINS_SECS;
            if      (HTFIdx == 0) params.IntradayBarPeriodLength = 20 * 60;    // M20: 1200s
            else if (HTFIdx == 1) params.IntradayBarPeriodLength = 60 * 60;    // H1:  3600s
            else                  params.IntradayBarPeriodLength = 240 * 60;   // H4: 14400s
        }
        else               // D1=3, W1=4, Monthly=5, Quarterly=6
        {
            params.ChartDataType = DAILY_DATA;
            if      (HTFIdx == 3) params.HistoricalChartBarPeriod = HISTORICAL_CHART_PERIOD_DAYS;
            else if (HTFIdx == 4) params.HistoricalChartBarPeriod = HISTORICAL_CHART_PERIOD_WEEKLY;
            else if (HTFIdx == 5) params.HistoricalChartBarPeriod = HISTORICAL_CHART_PERIOD_MONTHLY;
            else                  params.HistoricalChartBarPeriod = HISTORICAL_CHART_PERIOD_QUARTERLY;
        }

        refChartNumber = sc.OpenChartOrGetChartReference(params);
    }

    // --- POBIERANIE DANYCH + GUARD CONDITIONS + OBLICZENIA ---
    if (refChartNumber != 0)
    {
        SCGraphData RefData;
        // GetChartBaseData: automatycznie triggeruje pelne przeliczenie gdy ref wykres skonczy ladowanie
        sc.GetChartBaseData(refChartNumber, RefData);
        SCFloatArrayRef RefClose = RefData[SC_LAST];
        int refSize = RefClose.GetArraySize();

        if (refSize >= MinBars && refSize < sc.ArraySize)
        {
            // --- PETLA EMA NA BARACH REF WYKRESU ---
            // Subgraphy [1..4] uzywane jako storage per-ref-bar (indeksy 0..refSize-1)
            // Gwarantowane: refSize < sc.ArraySize, wiec nie wychodzimy poza tablice
            static const double alphaFast   = 0.213;   // ~2/(8.3896+1)  — replica TradeNavigator
            static const double alphaSlow   = 0.108;   // ~2/(17.5185+1)
            static const double alphaSignal = 0.199;   // ~2/(9.0503+1)
            static const double denominator = 0.105;   // alphaFast - alphaSlow

            // Przy pelnym recalc: od 0; przy przyrostowym: tylko ostatnie 2 bary ref
            int calcFrom = sc.IsFullRecalculation ? 0 : max(0, refSize - 2);

            for (int d = calcFrom; d < refSize; d++)
            {
                if (d == 0)
                {
                    FastEMA[0]    = RefClose[0];
                    SlowEMA[0]    = RefClose[0];
                    SignalLine[0] = 0;
                    RefMACDP[0]   = 0;
                    continue;
                }

                FastEMA[d]    = (float)(RefClose[d] * alphaFast    + FastEMA[d-1]    * (1.0 - alphaFast));
                SlowEMA[d]    = (float)(RefClose[d] * alphaSlow    + SlowEMA[d-1]    * (1.0 - alphaSlow));

                double macd   = (double)FastEMA[d] - (double)SlowEMA[d];
                SignalLine[d] = (float)(macd * alphaSignal + SignalLine[d-1] * (1.0 - alphaSignal));

                if (d >= MinBars)
                {
                    double rawPredictor = (SignalLine[d] - FastEMA[d] * 0.787 + SlowEMA[d] * 0.892) / denominator;
                    RefMACDP[d] = sc.RoundToTickSize((float)rawPredictor);
                }
                else
                {
                    RefMACDP[d] = 0;
                }
            }

            // --- PETLA MAPOWANIA NA BARY BIEZACEGO WYKRESU ---
            // GetNearestMatchForDateTimeIndex: wiele barow M20 tego samego dnia → ten sam refIdx D1
            // Efekt "schodkow" wynika automatycznie — zero dodatkowej logiki
            int mapFrom = sc.IsFullRecalculation ? 0 : sc.UpdateStartIndex;

            for (int i = mapFrom; i < sc.ArraySize; i++)
            {
                int refIdx = sc.GetNearestMatchForDateTimeIndex(refChartNumber, i);

                if (refIdx < 0 || refIdx < MinBars)
                    Predictor[i] = 0;
                else
                    Predictor[i] = RefMACDP[refIdx];
            }
        }
        else if (refSize > 0 && refSize < MinBars)
        {
            sc.AddMessageToLog("MACDP_MultiTF: za malo barow HTF — zwieksz zakres danych lub zmniejsz Min Bars.", 0);
            for (int i = sc.UpdateStartIndex; i < sc.ArraySize; i++)
                Predictor[i] = 0;
        }
        else if (refSize >= sc.ArraySize)
        {
            // HTF ma wiecej barow niz biezacy wykres — prawdopodobnie bledny wybor HTF
            sc.AddMessageToLog("MACDP_MultiTF: ref chart ma wiecej barow niz biezacy wykres — sprawdz HTF.", 0);
            for (int i = sc.UpdateStartIndex; i < sc.ArraySize; i++)
                Predictor[i] = 0;
        }
        // refSize == 0: dane wciaz sie laduja — czekamy na auto-trigger z GetChartBaseData
    }

    // --- FINALNY ZATRZASK I AKTUALIZACJA UI (AutoLoop=0 — bez warunku na sc.Index) ---
    sc.HideStudy  = !MasterState;
    LastHideStudy = sc.HideStudy;

    sc.SetCustomStudyControlBarButtonEnable(Btn, MasterState);

    const char* HTFNames[] = {"M20", "H1", "H4", "D1", "W1", "MON", "QTR"};
    char btnLabel[12];
    snprintf(btnLabel, sizeof(btnLabel), "MACD %s", HTFNames[HTFIdx]);
    sc.SetCustomStudyControlBarButtonText(Btn, btnLabel);

    Predictor.DrawStyle = (MasterState == 1) ? DRAWSTYLE_LINE : DRAWSTYLE_IGNORE;
}
