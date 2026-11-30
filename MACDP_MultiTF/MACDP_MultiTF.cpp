#include "sierrachart.h"

SCDLLName("MACDP_MultiTF2")

SCSFExport scsf_MACDP_MultiTF2(SCStudyInterfaceRef sc)
{
    // Sloty HTF: 0=Q1, 1=Monthly, 2=W1, 3=D1, 4=H4, 5=H1, 6=M20
    // Subgraph[i]            = linia Predictor dla slotu i (widoczna na biezacym wykresie)
    // Subgraph[i].Arrays[0]  = FastEMA    (storage per-ref-bar)
    // Subgraph[i].Arrays[1]  = SlowEMA    (storage per-ref-bar)
    // Subgraph[i].Arrays[2]  = SignalLine (storage per-ref-bar)
    // Subgraph[i].Arrays[3]  = RefMACDP   (gotowa wartosc MACDP per ref bar)
    // PersistentInt(0..6)    = refChartNumber per slot
    // PersistentInt(10..16)  = active state per slot (1=wlaczony, 0=wylaczony)

    if (sc.SetDefaults)
    {
        sc.GraphName = "DiNapoli MACD Predictor Multi-TF Manager";
        sc.AutoLoop = 0;           // Manual looping — wiele osobnych petli per HTF
        sc.UpdateAlways = 0;
        sc.GraphRegion = 0;

        sc.DisplayStudyName = 0;
        sc.DisplayStudyInputValues = 0;
        sc.GlobalDisplayStudySubgraphsNameAndValue = 1;

        // 7 inputow na numery przyciskow (Q1→M20, numeracja od 6)
        sc.Input[0].Name = "Przycisk Quarterly";   sc.Input[0].SetInt(6);
        sc.Input[1].Name = "Przycisk Monthly";     sc.Input[1].SetInt(7);
        sc.Input[2].Name = "Przycisk Weekly";      sc.Input[2].SetInt(8);
        sc.Input[3].Name = "Przycisk Daily";       sc.Input[3].SetInt(9);
        sc.Input[4].Name = "Przycisk H4";          sc.Input[4].SetInt(10);
        sc.Input[5].Name = "Przycisk H1";          sc.Input[5].SetInt(11);
        sc.Input[6].Name = "Przycisk M20";         sc.Input[6].SetInt(12);
        sc.Input[7].Name = "Min Bars HTF";         sc.Input[7].SetInt(30);
        sc.Input[8].Name = "Ukryj wykresy referencyjne (HideNewChart)";
        sc.Input[8].SetYesNo(1);   // domyslnie ukryte
        sc.Input[9].Name = "Projekcja do konca baru HTF";  // ← ZMIANA
        sc.Input[9].SetYesNo(1);   // domyslnie wlaczona

        sc.NumberOfForwardColumns = 100;  // ← ZMIANA: rezerwuje 100 forward bars (~33h na M20)

        const char* SGNames[7] = {
            "MACDP Q1", "MACDP Monthly", "MACDP W1", "MACDP D1",
            "MACDP H4", "MACDP H1",     "MACDP M20"
        };

        for (int i = 0; i < 7; i++)
        {
            sc.Subgraph[i].Name        = SGNames[i];
            sc.Subgraph[i].DrawStyle   = DRAWSTYLE_IGNORE;    // ukryty dopoki przycisk nie wcisniety
            sc.Subgraph[i].PrimaryColor = RGB(255, 165, 0);   // domyslny kolor — uzytkownik zmieni pozniej
            sc.Subgraph[i].LineWidth   = 1;
            sc.Subgraph[i].GraphicalDisplacement = 0;  // ← ZMIANA: shift HTF realizowany ręcznie w danych (refIdx-1), nie przez SC
            sc.Subgraph[i].DisplayNameValueInDataLine    = 0;
            sc.Subgraph[i].DisplayNameValueInWindowsFlags = 1;
            sc.Subgraph[i].IncludeInSpreadsheet  = 0;         // Spreadsheet Guard
            sc.Subgraph[i].IncludeInStudySummary = 0;
            sc.Subgraph[i].LineLabel = LL_DISPLAY_VALUE | LL_VALUE_ALIGN_VALUES_SCALE | LL_VALUE_ALIGN_CENTER;
        }

        return;
    }

    // Wymuszamy NumberOfForwardColumns dla istniejacych instancji (SetDefaults nie nadpisuje zapisanych)  // ← ZMIANA
    if (sc.NumberOfForwardColumns < 100)
        sc.NumberOfForwardColumns = 100;

    // --- CLEANUP: zamknij wszystkie ref wykresy przy usuwaniu wskaznika z wykresu ---
    if (sc.LastCallToFunction)
    {
        for (int i = 0; i < 7; i++)
        {
            int& refNum = sc.GetPersistentInt(i);
            if (refNum != 0)
            {
                sc.CloseChart(refNum);
                refNum = 0;
            }
        }
        return;
    }

    // --- STALE PARAMETRY HTF (wspolne dla wszystkich instancji, const = bezpieczne) ---
    static const int HTFIsIntraday[7] = {0, 0, 0, 0, 1, 1, 1};

    static const int HTFBarPeriod[7]  = {
        HISTORICAL_CHART_PERIOD_QUARTERLY,  // slot 0: Q1
        HISTORICAL_CHART_PERIOD_MONTHLY,    // slot 1: Monthly
        HISTORICAL_CHART_PERIOD_WEEKLY,     // slot 2: W1
        HISTORICAL_CHART_PERIOD_DAYS,       // slot 3: D1
        0, 0, 0                             // slot 4-6: intraday (nieuzywane)
    };

    static const int HTFBarSeconds[7] = {
        0, 0, 0, 0,     // slot 0-3: daily (nieuzywane)
        240 * 60,        // slot 4: H4
        60  * 60,        // slot 5: H1
        20  * 60         // slot 6: M20
    };

    // Przyblizone sekundy sesji tradingowej per 1 bar HTF (do forward projection)
    // Daily: 1 sesja US = 6.5h = 23400s; tygodniowe/miesieczne/kwartalne = wielokrotnosc
    static const int HTFApproxTradingSeconds[7] = {
        63 * 23400,   // slot 0: Q1      (~63 sesje)
        21 * 23400,   // slot 1: Monthly (~21 sesji)
         5 * 23400,   // slot 2: W1      (~5 sesji)
             23400,   // slot 3: D1      (1 sesja)
         240 * 60,    // slot 4: H4
          60 * 60,    // slot 5: H1
          20 * 60     // slot 6: M20
    };

    static const char* HTFBtnLabels[7] = {
        "MACD Q1", "MACD M1", "MACD W1", "MACD D1", "MACD H4", "MACD H1", "MACD M20"
    };

    // Hardkodowane stale DiNapolego (replica TradeNavigatora)
    static const double alphaFast   = 0.213;
    static const double alphaSlow   = 0.108;
    static const double alphaSignal = 0.199;
    static const double denominator = 0.105;

    int MinBars = sc.Input[7].GetInt();

    // --- WYKRYWANIE ZDARZENIA PRZYCISKU ---
    // sc.MenuEventID == numer przycisku ktory zostal wcisniety
    for (int i = 0; i < 7; i++)
    {
        if (sc.MenuEventID != sc.Input[i].GetInt()) continue;

        int& active      = sc.GetPersistentInt(10 + i);
        int& refChartNum = sc.GetPersistentInt(i);

        active = !active;   // toggle

        if (active == 1)
        {
            // Wlaczenie: zaplanuj otwarcie ref wykresu i pelne przeliczenie
            sc.FlagFullRecalculate = 1;
        }
        else
        {
            // Wylaczenie: zamknij ref wykres, natychmiast ukryj linie
            if (refChartNum != 0)
            {
                sc.CloseChart(refChartNum);
                refChartNum = 0;
            }
            for (int k = 0; k < sc.NumberOfForwardColumns; k++)  // ← ZMIANA: czysci forward positions
                sc.Subgraph[i][sc.ArraySize + k] = 0;
            sc.Subgraph[i].DrawStyle = DRAWSTYLE_IGNORE;
        }
        break;   // tylko jeden przycisk pasuje na raz
    }

    // --- OTWIERANIE REF WYKRESOW DLA AKTYWNYCH SLOTOW (tylko przy pelnym przeliczeniu) ---
    if (sc.IsFullRecalculation)
    {
        for (int i = 0; i < 7; i++)
        {
            if (sc.GetPersistentInt(10 + i) == 0) continue;   // slot nieaktywny

            int& refChartNum = sc.GetPersistentInt(i);

            s_ACSOpenChartParameters params;
            params.PriorChartNumber = refChartNum;             // reuse jesli juz otwarty
            params.Symbol   = sc.GetRealTimeSymbol();
            params.DaysToLoad = 0;
            params.HideNewChart = sc.Input[8].GetYesNo();
            params.UpdatePriorChartNumberParametersToMatch = 1;

            if (HTFIsIntraday[i])
            {
                params.ChartDataType         = INTRADAY_DATA;
                params.IntradayBarPeriodType  = IBPT_DAYS_MINS_SECS;
                params.IntradayBarPeriodLength = HTFBarSeconds[i];

                // --- Copy the session settings of this chart to the reference chart (intraday slots only) ---
                n_ACSIL::s_ChartSessionTimes curSession;
                sc.GetSessionTimesFromChart(sc.ChartNumber, curSession);
                params.SessionStartTime        = curSession.StartTime;
                params.SessionEndTime          = curSession.EndTime;
                params.EveningSessionStartTime = curSession.EveningStartTime;
                params.EveningSessionEndTime   = curSession.EveningEndTime;
                params.UseEveningSession       = curSession.UseEveningSessionTimes;
                params.LoadWeekendData         = curSession.LoadWeekendDataSetting;
            }
            else
            {
                params.ChartDataType           = DAILY_DATA;
                params.HistoricalChartBarPeriod = (HistoricalChartBarPeriodEnum)HTFBarPeriod[i];
            }

            refChartNum = sc.OpenChartOrGetChartReference(params);

            // --- Match the reference chart's time zone to this chart's (bars are mapped by date-time) ---
            // Called only when the zones differ, so it cannot loop on repeated full recalculations.
            if (refChartNum != 0)
            {
                SCString curTimeZone = sc.GetChartTimeZone(sc.ChartNumber);
                SCString refTimeZone = sc.GetChartTimeZone(refChartNum);
                if (curTimeZone.CompareNoCase(refTimeZone) != 0)
                {
                    TimeZonesEnum wantedZone = GetTimeZoneFromPosixString(curTimeZone.GetChars());
                    if (wantedZone != TIMEZONE_NOT_SPECIFIED && wantedZone != TIMEZONE_CUSTOM)
                        sc.SetChartTimeZone(refChartNum, wantedZone);
                }
            }
        }
    }

    // --- OBLICZENIA I MAPOWANIE DLA KAZDEGO AKTYWNEGO SLOTA ---
    for (int i = 0; i < 7; i++)
    {
        int& active      = sc.GetPersistentInt(10 + i);
        int& refChartNum = sc.GetPersistentInt(i);

        if (active == 0 || refChartNum == 0) continue;

        SCGraphData RefData;
        sc.GetChartBaseData(refChartNum, RefData);   // auto-trigger gdy ref wykres skonczy ladowanie
        SCFloatArrayRef RefClose = RefData[SC_LAST];
        int refSize = RefClose.GetArraySize();

        // Guard conditions
        if (refSize == 0) continue;   // dane sie laduja — GetChartBaseData wywoła auto-trigger

        if (refSize < MinBars)
        {
            sc.AddMessageToLog("MACDP_MultiTF2: za malo barow HTF — zwieksz zakres danych lub zmniejsz Min Bars.", 0);
            continue;
        }

        if (refSize >= sc.ArraySize)
        {
            sc.AddMessageToLog("MACDP_MultiTF2: ref chart ma wiecej barow niz biezacy — sprawdz dobor HTF.", 0);
            continue;
        }

        // Storage EMA w Arrays biezacego subgrafu (indeksowane po barach ref wykresu)
        SCFloatArrayRef FastEMA    = sc.Subgraph[i].Arrays[0];
        SCFloatArrayRef SlowEMA    = sc.Subgraph[i].Arrays[1];
        SCFloatArrayRef SignalLine = sc.Subgraph[i].Arrays[2];
        SCFloatArrayRef RefMACDP   = sc.Subgraph[i].Arrays[3];

        // Petla EMA na barach ref wykresu
        // Pelny recalc: od 0 | Przyrostowy: tylko ostatnie 2 bary ref (live bar + poprzedni)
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

            RefMACDP[d] = (d >= MinBars)
                ? sc.RoundToTickSize((float)((SignalLine[d] - FastEMA[d] * 0.787 + SlowEMA[d] * 0.892) / denominator))
                : 0;
        }

        // Petla mapowania: kazdy bar biezacego wykresu → najblizszy bar ref wykresu
        // Efekt "schodkow" wynika automatycznie — ta sama wartosc D1 dla wielu barow H4
        int mapFrom = sc.IsFullRecalculation ? 0 : sc.UpdateStartIndex;

        for (int j = mapFrom; j < sc.ArraySize; j++)
        {
            int refIdx    = sc.GetNearestMatchForDateTimeIndex(refChartNum, j);
            int displayIdx = refIdx - 1;  // ← ZMIANA: shift o 1 bar HTF (jak GraphicalDisplacement=1, ale w skali HTF)

            sc.Subgraph[i][j] = (displayIdx >= MinBars) ? RefMACDP[displayIdx] : 0;
        }

        // Forward projection: zapisz wartosc do forward columns  // ← ZMIANA
        // ExtendedArrayElementsToGraph nie dziala — trzeba uzyc NumberOfForwardColumns
        // i recznie zapisac wartosci do sc.Subgraph[i][sc.ArraySize + k]
        {
            int forwardBars = 0;
            if (sc.Input[9].GetYesNo() && sc.SecondsPerBar > 0)
            {
                SCDateTime htfBarEndDT = sc.GetEndingDateTimeForBarIndexFromChart(refChartNum, refSize - 1);
                SCDateTime currentDT   = sc.BaseDateTimeIn[sc.ArraySize - 1];
                if (htfBarEndDT > currentDT)
                {
                    int barsElapsed = 0;
                    for (int j = sc.ArraySize - 1; j >= 0 && barsElapsed < 2000; j--)
                    {
                        if (sc.GetNearestMatchForDateTimeIndex(refChartNum, j) == refSize - 1)
                            barsElapsed++;
                        else
                            break;
                    }
                    int approxTotal = HTFApproxTradingSeconds[i] / sc.SecondsPerBar;
                    forwardBars = min(sc.NumberOfForwardColumns, max(0, approxTotal - barsElapsed) + 2);
                }
            }
            float projVal = sc.Subgraph[i][sc.ArraySize - 1];
            for (int k = 0; k < forwardBars; k++)
                sc.Subgraph[i][sc.ArraySize + k] = projVal;
            if (forwardBars < sc.NumberOfForwardColumns)
                sc.Subgraph[i][sc.ArraySize + forwardBars] = 0;  // przerwij linie po projekcji
        }

        // Dane gotowe — pokaz linie
        sc.Subgraph[i].DrawStyle = DRAWSTYLE_LINE;
    }

    // --- AKTUALIZACJA UI: etykiety i stany przyciskow dla wszystkich 7 slotow ---
    for (int i = 0; i < 7; i++)
    {
        int btn    = sc.Input[i].GetInt();
        int active = sc.GetPersistentInt(10 + i);

        // ← ZMIANA: wymuszamy GraphicalDisplacement=0 w kodzie, nie tylko w SetDefaults.
        // Powod: SetDefaults nie nadpisuje zapisanych ustawien istniejacego wskaznika.
        // Bez tego wymuszenia stare ustawienie (=1) powodowalo podwojne przesuniecie
        // razem z przesuniciem refIdx-1 w danych -> rozjazd wartosci o 2 bary HTF.
        sc.Subgraph[i].GraphicalDisplacement = 0;

        sc.SetCustomStudyControlBarButtonEnable(btn, active);
        sc.SetCustomStudyControlBarButtonText(btn, HTFBtnLabels[i]);
    }
}
