#include "sierrachart.h"

SCDLLName("MACDP_MultiTF2")

// A red text in the middle of the chart (same look as in D1BarReplay): the MACDPredictor study is missing on a reference chart
// or has not filled its array. The drawing number is kept in persistent 50. Show = false removes the text.
static void ShowPredictorWarning(SCStudyInterfaceRef sc, bool Show)
{
    int& Line = sc.GetPersistentInt(50);

    // The drawing may have vanished (chart reload): then the number is stale
    if (Line != 0 && sc.ChartDrawingExists(sc.ChartNumber, Line) == 0)
        Line = 0;

    if (!Show)
    {
        if (Line != 0)
        {
            sc.DeleteACSChartDrawing(sc.ChartNumber, TOOL_DELETE_CHARTDRAWING, Line);
            Line = 0;
        }
        return;
    }

    s_UseTool Tool;
    Tool.ChartNumber = sc.ChartNumber;
    Tool.DrawingType = DRAWING_TEXT;
    Tool.Region = sc.GraphRegion;
    Tool.AddMethod = UTAM_ADD_OR_ADJUST;
    Tool.BeginDateTime = 75;                    // horizontal position: scale 0-150, 75 = center
    Tool.BeginValue = 50.0f;                    // vertical position: 50% of the height (center)
    Tool.UseRelativeVerticalValues = 1;
    Tool.TextAlignment = DT_CENTER | DT_VCENTER;
    Tool.Color = RGB(255, 255, 255);
    Tool.FontBackColor = RGB(200, 0, 0);
    Tool.TransparentLabelBackground = 0;
    Tool.FontBold = 1;
    Tool.FontSize = 16;
    Tool.FontFace = sc.GetChartTextFontFaceName();
    Tool.Text = "MACDP Multi-TF - brak wskaznika MACDPredictor na wykresie referencyjnym albo jest niegotowy.\n"
                "Sprawdz, czy MACDPredictor_64.dll jest zbudowany. Linia HTF nie jest rysowana";
    Tool.DrawUnderneathMainGraph = 0;

    if (Line != 0)
        Tool.LineNumber = Line;

    if (sc.UseTool(Tool) > 0)
        Line = Tool.LineNumber;
}

// DIAG (temporary): one log line with the studies that exist on a reference chart, found by trying the study IDs 1-60
// (listing by index returned nothing on a reference chart, 2026-11-30 log). A new chart loads a template that may already
// contain MACDPredictor, so this shows how many studies are named like the predictor. Tag says when the line was written.
static void LogRefChartStudies(SCStudyInterfaceRef sc, const char* Tag, int Slot, int RefChartNum, int LookupID)
{
    SCString List;
    int Found = 0;
    int NamedLikePredictor = 0;
    for (int StudyID = 1; StudyID <= 60; StudyID++)
    {
        SCString StudyName = sc.GetStudyNameFromChart(RefChartNum, StudyID);
        if (StudyName.GetLength() == 0)
            continue;

        Found++;
        if (strstr(StudyName.GetChars(), "DiNapoli MACD Predictor") != NULL)
            NamedLikePredictor++;
        if (Found <= 20)   // a limit in case an unknown ID returns a name too
            List.AppendFormat(" [%d '%s']", StudyID, StudyName.GetChars());
    }

    SCString Msg;
    Msg.Format("MACDP DIAG studies %s slot %d: ref chart %d, lookup ID by name %d, IDs 1-60 with a name %d, named like the predictor %d:%s",
        Tag, Slot, RefChartNum, LookupID, Found, NamedLikePredictor, List.GetChars());
    sc.AddMessageToLog(Msg, 0);
}

// The key of the HTF period (trading day, trading week = date of its Monday, month, quarter) that a trading day belongs to.
// Slots: 0=Q1, 1=Monthly, 2=W1, 3=D1. Used by the forward projection to find the end of the current daily-slot bar.
static int HTFPeriodKey(int Slot, int TradingDay)
{
    SCDateTime D(TradingDay, 0);
    if (Slot == 3)
        return TradingDay;
    if (Slot == 2)
        return TradingDay - D.GetDayOfWeekMondayBased();
    if (Slot == 1)
        return D.GetYear() * 12 + D.GetMonth();
    if (Slot == 0)
        return D.GetYear() * 4 + (D.GetMonth() - 1) / 3;
    return 0;
}

SCSFExport scsf_MACDP_MultiTF2(SCStudyInterfaceRef sc)
{
    // Sloty HTF: 0=Q1, 1=Monthly, 2=W1, 3=D1, 4=H4, 5=H1, 6=M20
    // Subgraph[i]            = linia Predictor dla slotu i (widoczna na biezacym wykresie)
    // The predictor values are NOT calculated here: each reference chart gets the MACDPredictor study (added by this study),
    // and this study reads its subgraph 0 (indexed by reference bar). The subgraph arrays (Arrays) are not used.
    // PersistentInt(0..6)    = refChartNumber per slot
    // PersistentInt(10..16)  = active state per slot (1=wlaczony, 0=wylaczony)
    // PersistentInt(20..26)  = reference chart number of the last MACDPredictor add per slot (0 = none)
    // PersistentSCDateTime(20..26) = time of that add (a second add is held back for 5 s)
    // PersistentInt(50)      = number of the warning text drawing (predictor missing)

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
        sc.Input[7].Name = "Min Bars HTF";         sc.Input[7].SetInt(100);
        sc.Input[8].Name = "Ukryj wykresy referencyjne (HideNewChart)";
        sc.Input[8].SetYesNo(1);   // domyslnie ukryte
        sc.Input[9].Name = "Projekcja do konca baru HTF";  // ← ZMIANA
        sc.Input[9].SetYesNo(1);   // domyslnie wlaczona
        sc.Input[10].Name = "Zakres referencji przez wskaznik pomocniczy (wszystkie przyciski)";
        sc.Input[10].SetYesNo(1);  // stage 1 test: yes = the helper study sets the date range of the reference chart

        sc.NumberOfForwardColumns = 100;  // ← ZMIANA: rezerwuje 100 forward bars (~33h na M20)

        const char* SGNames[7] = {
            "MACDP Q1", "MACDP M1", "MACDP W1", "MACDP D1",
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

    // Projection stage 1A experiment: Sierra's own studies that write into the forward columns also set this on every
    // subgraph they write (Studies2.cpp 1610-1612: NumberOfForwardColumns - 1). Set outside SetDefaults, like the line above.
    for (int i = 0; i < 7; i++)
        sc.Subgraph[i].ExtendedArrayElementsToGraph = sc.NumberOfForwardColumns - 1;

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
            sc.GetPersistentInt(20 + i) = 0;
        }
        ShowPredictorWarning(sc, false);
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

    // Days of data on an intraday reference chart, counted back from the last bar of this chart (Sierra default is 50).
    static const int RefDays = 50;

    // Days of data kept after the last bar of this chart (Date Range To counts trading days: the evening session
    // of a calendar day belongs to the next trading day, and after a Friday comes a weekend).
    static const int RefForwardDays = 3;

    // Daily slots (Q1, Monthly, W1, D1): the span of the reference chart is Min Bars (+ RefExtraBars) bars of that interval,
    // converted to calendar days with these numbers (rounded up: weekends and holidays included), and counted back
    // from the last bar of this chart. Intraday slots keep the fixed RefDays.
    static const double HTFCalendarDaysPerBar[7] = { 91.0, 31.0, 7.0, 1.5, 0.0, 0.0, 0.0 };

    // Bars on top of Min Bars: the line shows reference bar - 1, so the last bar of this chart needs a bit more than Min Bars before it.
    static const int RefExtraBars = 10;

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
            sc.GetPersistentInt(20 + i) = 0;   // forget the predictor add of the closed reference chart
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
            // --- Never reuse a chart that the user opened himself ---
            // Without this flag, Sierra may hand back an already open chart with the same symbol and interval (a chart the user
            // works on, with his drawings), and switching the button OFF would then close it. A chart opened by this study
            // (refChartNum != 0) is found through PriorChartNumber; only the first open of a slot forces a brand new chart.
            if (refChartNum == 0)
                params.AlwaysOpenNewChart = 1;
            // --- Match the data symbol and the continuous futures option of this chart ---
            // Without the option the reference chart is a single-contract chart with a short history.
            params.Symbol   = sc.Symbol;
            params.ContinuousFuturesContractOption = sc.ContinuousFuturesContractOption;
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

                // --- Days to load: a fixed number of days (RefDays), independent of the span of this chart ---
                // The line is drawn from reference bar Min Bars on, so the span of this chart does not matter.
                params.DaysToLoad = RefDays;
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

            // --- Helper study on the reference chart: it sets the date range of that chart (all slots) ---
            // From = intraday slots: trading day of the last bar of this chart minus RefDays.
            //        daily slots: trading day of the FIRST bar of this chart minus Min Bars worth of days (the line then covers the whole chart).
            // To = trading day of the last bar of this chart plus RefForwardDays
            // when that is before today (a view in the past or a replay), else 0 = latest data.
            // The values are written only when they differ, so repeated full recalculations cannot reload the chart in a loop.
            if (refChartNum != 0 && sc.Input[10].GetYesNo() && sc.ArraySize > 0)
            {
                int workerID = sc.GetStudyIDByName(refChartNum, "MACDP Ref Range", 0);
                if (workerID == 0)
                {
                    n_ACSIL::s_AddStudy AddStudy;
                    AddStudy.ChartNumber = refChartNum;
                    AddStudy.StudyID = 0;
                    AddStudy.CustomStudyFileAndFunctionName = "MACDP_MultiTF.scsf_MACDP_RefRange";
                    // The return value is a success flag, not the study ID (the log showed 1 while the real IDs were 2 and 25),
                    // so the ID is looked up by name. A study just added may not be found yet: the next full recalculation
                    // (tagged when the reference chart finishes loading) finds it.
                    int AddResult = sc.AddStudyToChart(AddStudy);
                    workerID = sc.GetStudyIDByName(refChartNum, "MACDP Ref Range", 0);

                    SCString AddMsg;
                    AddMsg.Format("MACDP DIAG slot %d: ref chart %d, AddStudyToChart returned %d, worker ID by name %d", i, refChartNum, AddResult, workerID);
                    sc.AddMessageToLog(AddMsg, 0);
                }

                if (workerID > 0)
                {
                    int lastDay = sc.GetTradingDayDateForChartNumber(sc.ChartNumber, sc.BaseDateTimeIn[sc.ArraySize - 1]);
                    int refSpanDays = RefDays;
                    int refAnchorDay = lastDay;
                    if (!HTFIsIntraday[i])
                    {
                        double spanNeeded = (MinBars + RefExtraBars) * HTFCalendarDaysPerBar[i];
                        refSpanDays = (int)spanNeeded;
                        if ((double)refSpanDays < spanNeeded)
                            refSpanDays++;   // round up
                        refAnchorDay = sc.GetTradingDayDateForChartNumber(sc.ChartNumber, sc.BaseDateTimeIn[0]);
                    }
                    int refFromDate = refAnchorDay - refSpanDays;
                    int refToDate = (lastDay + RefForwardDays < sc.CurrentSystemDateTime.GetDate()) ? lastDay + RefForwardDays : 0;

                    int curUse = 0, curFrom = 0, curTo = 0;
                    sc.GetChartStudyInputInt(refChartNum, workerID, 0, curUse);
                    sc.GetChartStudyInputInt(refChartNum, workerID, 1, curFrom);
                    sc.GetChartStudyInputInt(refChartNum, workerID, 2, curTo);

                    if (curUse != 1 || curFrom != refFromDate || curTo != refToDate)
                    {
                        int r0 = sc.SetChartStudyInputInt(refChartNum, workerID, 0, 1);
                        int r1 = sc.SetChartStudyInputInt(refChartNum, workerID, 1, refFromDate);
                        int r2 = sc.SetChartStudyInputInt(refChartNum, workerID, 2, refToDate);

                        SCString SetMsg;
                        SetMsg.Format("MACDP DIAG slot %d: worker %d inputs set from %d to %d (was %d/%d/%d, results %d/%d/%d)",
                            i, workerID, refFromDate, refToDate, curUse, curFrom, curTo, r0, r1, r2);
                        sc.AddMessageToLog(SetMsg, 0);
                    }
                }
            }

            // The MACDPredictor study is NOT added here: a new reference chart loads a template that may already contain it,
            // and right after the chart is opened the lookup by name still returns 0 (2026-11-30 log), so adding it here
            // made a duplicate. It is looked up and, only when missing, added in the slot loop below, after the chart has data.
        }
    }

    // --- MAPOWANIE DLA KAZDEGO AKTYWNEGO SLOTA (wartosci predyktora czyta z MACDPredictora na wykresie ref) ---
    bool anyPredictorMissing = false;   // set when a slot has no usable MACDPredictor array on its reference chart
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

        // DIAG (temporary, daily slots): once per full recalculation, which reference bar the last bar of this chart maps to
        if (sc.IsFullRecalculation && !HTFIsIntraday[i] && sc.ArraySize > 0)
        {
            SCDateTimeArray DiagRefTimes;
            sc.GetChartDateTimeArray(refChartNum, DiagRefTimes);
            int DiagMatch = sc.GetNearestMatchForDateTimeIndex(refChartNum, sc.ArraySize - 1);
            if (DiagRefTimes.GetArraySize() > 0 && DiagMatch >= 0 && DiagMatch < DiagRefTimes.GetArraySize())
            {
                SCString DiagMsg;
                DiagMsg.Format("MACDP DIAG daily slot %d: ref bars %d, ref first %s, ref last %s, this chart last bar %s -> ref index %d = %s",
                    i, refSize,
                    sc.DateTimeToString(DiagRefTimes[0], FLAG_DT_COMPLETE_DATETIME).GetChars(),
                    sc.DateTimeToString(DiagRefTimes[DiagRefTimes.GetArraySize() - 1], FLAG_DT_COMPLETE_DATETIME).GetChars(),
                    sc.DateTimeToString(sc.BaseDateTimeIn[sc.ArraySize - 1], FLAG_DT_COMPLETE_DATETIME).GetChars(),
                    DiagMatch,
                    sc.DateTimeToString(DiagRefTimes[DiagMatch], FLAG_DT_COMPLETE_DATETIME).GetChars());
                sc.AddMessageToLog(DiagMsg, 0);
            }
        }

        if (refSize < MinBars)
        {
            sc.AddMessageToLog("MACDP_MultiTF2: za malo barow HTF — zwieksz zakres danych lub zmniejsz Min Bars.", 0);
            continue;
        }

        // Intraday slot: the reference bar must be longer than the bar of this chart.
        if (HTFIsIntraday[i] && sc.SecondsPerBar > 0 && HTFBarSeconds[i] <= sc.SecondsPerBar)
        {
            sc.AddMessageToLog("MACDP_MultiTF2: interwal HTF nie jest wiekszy niz interwal biezacego wykresu - sprawdz dobor HTF.", 0);
            continue;
        }

        // More reference bars than bars on this chart is wrong only when the reference chart does not start
        // earlier; one that starts earlier just covers a longer span (date range moved into the past).
        if (refSize >= sc.ArraySize)
        {
            SCDateTimeArray RefTimes;
            sc.GetChartDateTimeArray(refChartNum, RefTimes);
            bool refStartsEarlier = (RefTimes.GetArraySize() > 0 && sc.ArraySize > 0 && RefTimes[0] < sc.BaseDateTimeIn[0]);
            if (!refStartsEarlier)
            {
                sc.AddMessageToLog("MACDP_MultiTF2: ref chart ma wiecej barow niz biezacy — sprawdz dobor HTF.", 0);
                continue;
            }
        }

        // --- Predictor values: the MACDPredictor study on the reference chart (subgraph 0, one value per reference bar) ---
        // The array has the size of the reference chart and the same index as RefClose. Right after the study was added
        // it may not be found or filled yet: the slot is then skipped (the next call tries again) and the warning text
        // is shown when this lasts (see after the loop).
        int predID = sc.GetStudyIDByName(refChartNum, "DiNapoli MACD Predictor", 0);
        bool predAddInProgress = false;   // the study was just added (or an add is waiting to become findable): not an error yet

        // DIAG (temporary): once per full recalculation, which studies the reference chart holds (a template may have put MACDPredictor there)
        if (sc.IsFullRecalculation)
            LogRefChartStudies(sc, "slot loop", i, refChartNum, predID);

        // --- Check first, add only when the study is not on the reference chart ---
        // This point is reached only when the reference chart has data and passed the guards above, so the template of a new chart
        // is already applied (right after the chart is opened the lookup returns 0 although the template has the study).
        // After an add the study is not found for a short time (about 0.3 s in the log), so a second add is held back for 5 s.
        if (predID == 0)
        {
            int& predAddedOnChart = sc.GetPersistentInt(20 + i);              // reference chart number of the last add
            SCDateTime& predAddedAt = sc.GetPersistentSCDateTime(20 + i);     // time of the last add
            double secondsSinceAdd = (sc.CurrentSystemDateTime.GetAsDouble() - predAddedAt.GetAsDouble()) * 86400.0;

            if (predAddedOnChart == refChartNum && secondsSinceAdd < 5.0)
            {
                predAddInProgress = true;
                if (sc.IsFullRecalculation)   // DIAG (temporary)
                {
                    SCString SkipMsg;
                    SkipMsg.Format("MACDP DIAG predictor slot %d: ref chart %d, not found by name, add skipped: the last add was %.0f ms ago",
                        i, refChartNum, secondsSinceAdd * 1000.0);
                    sc.AddMessageToLog(SkipMsg, 0);
                }
            }
            else
            {
                // A repeated add (the earlier add never became findable) counts as an error, the first one does not
                bool isRetry = (predAddedOnChart == refChartNum);

                n_ACSIL::s_AddStudy AddPred;
                AddPred.ChartNumber = refChartNum;
                AddPred.StudyID = 0;
                AddPred.CustomStudyFileAndFunctionName = "MACDPredictor.scsf_DiNapoliMACDP";
                int AddPredResult = sc.AddStudyToChart(AddPred);   // the return value is a success flag, not the ID
                predAddedOnChart = refChartNum;
                predAddedAt = sc.CurrentSystemDateTime;
                predID = sc.GetStudyIDByName(refChartNum, "DiNapoli MACD Predictor", 0);
                predAddInProgress = !isRetry;

                SCString AddPredMsg;   // DIAG (temporary)
                AddPredMsg.Format("MACDP DIAG predictor slot %d: ref chart %d, ref bars %d, full recalc %d, not found by name -> AddStudyToChart returned %d, retry %d, ID by name now %d",
                    i, refChartNum, refSize, sc.IsFullRecalculation ? 1 : 0, AddPredResult, isRetry ? 1 : 0, predID);
                sc.AddMessageToLog(AddPredMsg, 0);
                LogRefChartStudies(sc, "after add", i, refChartNum, predID);   // DIAG (temporary)
            }
        }

        SCFloatArray PredArr;
        if (predID > 0)
            sc.GetStudyArrayFromChartUsingID(refChartNum, predID, 0, PredArr);
        int predSize = (predID > 0) ? PredArr.GetArraySize() : 0;
        // MACDPredictor writes its first value at reference bar 25, so a zero at the last closed bar means "not filled"
        bool predReady = (predID > 0 && predSize >= refSize && (refSize <= 26 || PredArr[refSize - 2] != 0.0f));
        if (!predReady)
        {
            if (!predAddInProgress)
                anyPredictorMissing = true;
            continue;
        }

        // Petla mapowania: kazdy bar biezacego wykresu → najblizszy bar ref wykresu
        // Efekt "schodkow" wynika automatycznie — ta sama wartosc D1 dla wielu barow H4
        int mapFrom = sc.IsFullRecalculation ? 0 : sc.UpdateStartIndex;

        // DIAG (temporary): once per full recalculation, the last 120 bars of this chart: where the reference bar changes,
        // for the match that is used and for a comparison match (intraday slots: the nearest match; daily slots: the match
        // by the time of the bar), with the start and end of the reference bar and, for daily slots, the trading day
        SCDateTimeArray MapDiagTimes;
        const int MapDiagFromBar = max(0, sc.ArraySize - 120);
        int MapDiagPrevContaining = -999;
        int MapDiagPrevNearest = -999;
        if (sc.IsFullRecalculation && sc.ArraySize > 0)
        {
            sc.GetChartDateTimeArray(refChartNum, MapDiagTimes);

            SCString MapZoneMsg;
            MapZoneMsg.Format("MACDP DIAG map slot %d: this chart zone %s, ref chart %d zone %s, seconds per bar %d, ref bars %d",
                i, sc.GetChartTimeZone(sc.ChartNumber).GetChars(), refChartNum, sc.GetChartTimeZone(refChartNum).GetChars(),
                sc.SecondsPerBar, refSize);
            sc.AddMessageToLog(MapZoneMsg, 0);
        }

        for (int j = mapFrom; j < sc.ArraySize; j++)
        {
            // Containing match: the reference bar whose start and end contain the time of bar j of this chart.
            // The nearest match (used before) picks the closest bar start, which moves the step by about half a reference bar.
            // Daily slots (Q1, Monthly, W1, D1): the bars of the reference chart carry the date of their trading day, and the evening
            // session (from 18:00) belongs to the NEXT trading day, so the key is the trading day of bar j, not its calendar time.
            int refIdx = 0;
            int MapTradingDay = 0;
            if (HTFIsIntraday[i])
            {
                refIdx = sc.GetContainingIndexForDateTimeIndex(refChartNum, j);  // ← ZMIANA
            }
            else
            {
                MapTradingDay = sc.GetTradingDayDateForChartNumber(sc.ChartNumber, sc.BaseDateTimeIn[j]);  // ← ZMIANA
                refIdx = sc.GetContainingIndexForSCDateTime(refChartNum, SCDateTime(MapTradingDay, 0));
            }
            int displayIdx = refIdx - 1;  // ← ZMIANA: shift o 1 bar HTF (jak GraphicalDisplacement=1, ale w skali HTF)

            sc.Subgraph[i][j] = (displayIdx >= MinBars && displayIdx < predSize) ? PredArr[displayIdx] : 0;

            if (sc.IsFullRecalculation && j >= MapDiagFromBar)
            {
                int MapDiagNearest = HTFIsIntraday[i] ? sc.GetNearestMatchForDateTimeIndex(refChartNum, j) : sc.GetContainingIndexForDateTimeIndex(refChartNum, j);
                if (refIdx != MapDiagPrevContaining || MapDiagNearest != MapDiagPrevNearest)
                {
                    int RefCount = MapDiagTimes.GetArraySize();
                    SCString ContStart = (refIdx >= 0 && refIdx < RefCount) ? sc.DateTimeToString(MapDiagTimes[refIdx], FLAG_DT_COMPLETE_DATETIME) : SCString("-");
                    SCString ContEnd   = (refIdx >= 0 && refIdx < RefCount) ? sc.DateTimeToString(sc.GetEndingDateTimeForBarIndexFromChart(refChartNum, refIdx), FLAG_DT_COMPLETE_DATETIME) : SCString("-");
                    SCString NearStart = (MapDiagNearest >= 0 && MapDiagNearest < RefCount) ? sc.DateTimeToString(MapDiagTimes[MapDiagNearest], FLAG_DT_COMPLETE_DATETIME) : SCString("-");

                    SCString MapDiagMsg;
                    SCString DayText = HTFIsIntraday[i] ? SCString("-") : sc.DateTimeToString(SCDateTime(MapTradingDay, 0), FLAG_DT_COMPLETE_DATE);
                    MapDiagMsg.Format("MACDP DIAG map slot %d: bar %d at %s, trading day %s -> used %d [%s .. %s], %s %d [%s]",
                        i, j, sc.DateTimeToString(sc.BaseDateTimeIn[j], FLAG_DT_COMPLETE_DATETIME).GetChars(), DayText.GetChars(),
                        refIdx, ContStart.GetChars(), ContEnd.GetChars(),
                        HTFIsIntraday[i] ? "nearest" : "by bar time", MapDiagNearest, NearStart.GetChars());
                    sc.AddMessageToLog(MapDiagMsg, 0);
                }
                MapDiagPrevContaining = refIdx;
                MapDiagPrevNearest = MapDiagNearest;
            }
        }

        // Forward projection: the line over the CURRENT HTF bar (the one that contains the last bar of this chart) continues,
        // with the same value, to the end of that HTF bar. The value of the next HTF bar is not drawn.
        // Only the forward columns of this chart are written (NumberOfForwardColumns + ExtendedArrayElementsToGraph).
        // The end is found from the times of the forward columns (sc.BaseDateTimeIn beyond ArraySize). In the DIAG log they
        // skip the daily break (17:00-18:00) but not the weekend, so a column does not mean an open market:
        //   intraday slots: the column time is before the nominal end of the HTF bar (its start + its length); the end time that
        //     Sierra reports for the live bar is only the time of its last tick (06:07 for an H4 bar that started at 06:00)
        //   daily slots: the trading day of the column is a weekday and lies in the same trading day, trading week, month or
        //     quarter as the last bar (a daily reference bar starts and ends at 00:00 of its date, so its end time is useless)
        {
            const int ProjMaxCols = sc.NumberOfForwardColumns - 1;   // Sierra's own studies extend the subgraph by NumberOfForwardColumns - 1
            int forwardBars = 0;
            int ProjFirstOut = -1;    // first forward column outside the HTF bar; -1 = none within ProjMaxCols (the line is cut)
            int ProjContIdx = -1;     // the HTF bar that contains the last bar of this chart (the lookup of the mapping, D-14)
            int ProjTradingDay = 0;
            SCDateTime ProjEnd;       // intraday slots: nominal end of that HTF bar

            if (sc.Input[9].GetYesNo() && sc.ArraySize > 0 && ProjMaxCols > 0)
            {
                const int ProjLastBar = sc.ArraySize - 1;
                ProjTradingDay = sc.GetTradingDayDateForChartNumber(sc.ChartNumber, sc.BaseDateTimeIn[ProjLastBar]);

                if (HTFIsIntraday[i])
                {
                    ProjContIdx = sc.GetContainingIndexForDateTimeIndex(refChartNum, ProjLastBar);
                    SCDateTimeArray ProjRefTimes;
                    sc.GetChartDateTimeArray(refChartNum, ProjRefTimes);
                    if (ProjContIdx >= 0 && ProjContIdx < ProjRefTimes.GetArraySize())
                    {
                        SCDateTime ProjStart = ProjRefTimes[ProjContIdx];
                        ProjEnd = ProjStart + SCDateTime::SECONDS(HTFBarSeconds[i]);
                    }
                    else
                        ProjContIdx = -1;
                }
                else
                {
                    ProjContIdx = sc.GetContainingIndexForSCDateTime(refChartNum, SCDateTime(ProjTradingDay, 0));
                }

                if (ProjContIdx >= 0)
                {
                    const int ProjLastKey = HTFPeriodKey(i, ProjTradingDay);
                    for (int k = 0; k < ProjMaxCols; k++)
                    {
                        const SCDateTime ColTime = sc.BaseDateTimeIn[sc.ArraySize + k];
                        bool Inside;
                        if (HTFIsIntraday[i])
                        {
                            Inside = (ProjEnd > ColTime);
                        }
                        else
                        {
                            const int ColDay = sc.GetTradingDayDateForChartNumber(sc.ChartNumber, ColTime);
                            Inside = (SCDateTime(ColDay, 0).GetDayOfWeekMondayBased() <= 4 && HTFPeriodKey(i, ColDay) == ProjLastKey);
                        }

                        if (!Inside)
                        {
                            ProjFirstOut = k;
                            break;
                        }
                        forwardBars++;
                    }
                }
            }

            const float projVal = sc.Subgraph[i][sc.ArraySize - 1];
            for (int k = 0; k < forwardBars; k++)
                sc.Subgraph[i][sc.ArraySize + k] = projVal;
            for (int k = forwardBars; k < ProjMaxCols; k++)
                sc.Subgraph[i][sc.ArraySize + k] = 0;   // stop the line after the projection and clear what an earlier call left

            // DIAG (temporary): logged at a full recalculation and when ArraySize, the reference bar count, the HTF bar of the
            // last bar or forwardBars change (not on every tick). Nothing here changes what is drawn.
            if (sc.ArraySize > 0 && ProjMaxCols > 0)
            {
                unsigned int DiagHash = (unsigned int)sc.ArraySize;
                DiagHash = DiagHash * 31u + (unsigned int)refSize;
                DiagHash = DiagHash * 31u + (unsigned int)(ProjContIdx + 1);
                DiagHash = DiagHash * 31u + (unsigned int)forwardBars;
                int& DiagSig = sc.GetPersistentInt(30 + i);   // persistents 30-36: last logged signature per slot

                if (sc.IsFullRecalculation || DiagSig != (int)DiagHash)
                {
                    DiagSig = (int)DiagHash;

                    SCString StartText("-");
                    if (ProjContIdx >= 0)
                    {
                        SCDateTimeArray DiagRefTimes;
                        sc.GetChartDateTimeArray(refChartNum, DiagRefTimes);
                        if (ProjContIdx < DiagRefTimes.GetArraySize())
                            StartText = sc.DateTimeToString(DiagRefTimes[ProjContIdx], FLAG_DT_COMPLETE_DATETIME);
                    }
                    SCString EndText("-");
                    if (ProjContIdx >= 0 && HTFIsIntraday[i])
                        EndText = sc.DateTimeToString(ProjEnd, FLAG_DT_COMPLETE_DATETIME);

                    SCString DiagMsg1;
                    DiagMsg1.Format("MACDP DIAG proj slot %d: full recalc %d, ArraySize %d, NCF %d, ExtElems %d, refSize %d, input9 %d | last bar %s, trading day %s -> HTF idx %d, start %s, nominal end %s | forwardBars %d of max %d, first outside k %d%s",
                        i, sc.IsFullRecalculation ? 1 : 0, sc.ArraySize, sc.NumberOfForwardColumns, sc.Subgraph[i].ExtendedArrayElementsToGraph, refSize, sc.Input[9].GetYesNo() ? 1 : 0,
                        sc.DateTimeToString(sc.BaseDateTimeIn[sc.ArraySize - 1], FLAG_DT_COMPLETE_DATETIME).GetChars(),
                        sc.DateTimeToString(SCDateTime(ProjTradingDay, 0), FLAG_DT_COMPLETE_DATE).GetChars(),
                        ProjContIdx, StartText.GetChars(), EndText.GetChars(),
                        forwardBars, ProjMaxCols, ProjFirstOut,
                        (ProjContIdx >= 0 && ProjFirstOut < 0) ? " CUT: the HTF bar is longer than the forward columns" : "");
                    sc.AddMessageToLog(DiagMsg1, 0);

                    // Times of some forward columns: the first, the last inside the HTF bar, the first outside, the last one
                    SCString ColsText;
                    const int DiagShow[4] = { 0, forwardBars - 1, ProjFirstOut, ProjMaxCols - 1 };
                    for (int s = 0; s < 4; s++)
                    {
                        const int k = DiagShow[s];
                        if (k < 0 || k >= ProjMaxCols)
                            continue;
                        const SCDateTime ColTime = sc.BaseDateTimeIn[sc.ArraySize + k];
                        ColsText.AppendFormat(" [k%d %s, trading day %s]", k,
                            sc.DateTimeToString(ColTime, FLAG_DT_COMPLETE_DATETIME).GetChars(),
                            sc.DateTimeToString(SCDateTime(sc.GetTradingDayDateForChartNumber(sc.ChartNumber, ColTime), 0), FLAG_DT_COMPLETE_DATE).GetChars());
                    }

                    // What was written (read back): last bar, first forward column, last projected column, the zero after it
                    const float RbFirst    = sc.Subgraph[i][sc.ArraySize];
                    const float RbLastProj = (forwardBars > 0) ? sc.Subgraph[i][sc.ArraySize + forwardBars - 1] : 0.0f;
                    const float RbAfter    = (forwardBars < ProjMaxCols) ? sc.Subgraph[i][sc.ArraySize + forwardBars] : 0.0f;

                    SCString DiagMsg2;
                    DiagMsg2.Format("MACDP DIAG proj cols slot %d:%s | read back: last bar %.2f, k0 %.2f, last projected %.2f, after %.2f",
                        i, ColsText.GetChars(), (double)sc.Subgraph[i][sc.ArraySize - 1], (double)RbFirst, (double)RbLastProj, (double)RbAfter);
                    sc.AddMessageToLog(DiagMsg2, 0);
                }
            }
        }

        // Dane gotowe — pokaz linie
        sc.Subgraph[i].DrawStyle = DRAWSTYLE_LINE;
    }

    // --- Warning text when a predictor is missing. Not on a full recalculation: the study was just added then and
    // is expected to be ready on the next one; the text is removed as soon as every active slot has its predictor. ---
    if (!anyPredictorMissing)
        ShowPredictorWarning(sc, false);
    else if (!sc.IsFullRecalculation)
        ShowPredictorWarning(sc, true);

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

// Helper study, added by scsf_MACDP_MultiTF2 to its hidden reference charts (all slots).
// It sets the date range of the chart it sits on from three inputs that the manager writes
// (the API cannot set the range of another chart). Idle while input 0 is 0.
SCSFExport scsf_MACDP_RefRange(SCStudyInterfaceRef sc)
{
    SCInputRef Input_UseRange = sc.Input[0];
    SCInputRef Input_FromDate = sc.Input[1];
    SCInputRef Input_ToDate   = sc.Input[2];

    if (sc.SetDefaults)
    {
        sc.GraphName = "MACDP Ref Range";
        sc.StudyDescription = "Helper of MACDP Multi-TF: sets the date range of the reference chart it is added to.";
        sc.AutoLoop = 0;
        sc.UpdateAlways = 1;       // polls the inputs: the call after SetChartStudyInputInt from the manager is not guaranteed
        sc.GraphRegion = 0;

        sc.DisplayStudyName = 0;
        sc.DisplayStudyInputValues = 0;

        Input_UseRange.Name = "Use date range (0 = leave the chart alone)";
        Input_UseRange.SetInt(0);
        Input_FromDate.Name = "Date from (date number)";
        Input_FromDate.SetInt(0);
        Input_ToDate.Name = "Date to (date number, 0 = latest)";
        Input_ToDate.SetInt(0);

        return;
    }

    if (sc.LastCallToFunction)
        return;

    // SetDefaults does not overwrite the saved settings of an existing instance, so the polling is also forced here.
    sc.UpdateAlways = 1;

    // DIAG (temporary): log what this study sees, whenever one of the values changes
    {
        int Seen[6] = { Input_UseRange.GetInt(), Input_FromDate.GetInt(), Input_ToDate.GetInt(),
            sc.LoadChartDataByDateRange, sc.ChartDataStartDate, sc.ChartDataEndDate };
        int& DiagInit = sc.GetPersistentInt(7);
        bool DiagChanged = (DiagInit == 0);
        for (int k = 0; k < 6; k++)
        {
            if (sc.GetPersistentInt(1 + k) != Seen[k])
            {
                DiagChanged = true;
                sc.GetPersistentInt(1 + k) = Seen[k];
            }
        }
        DiagInit = 1;

        if (DiagChanged)
        {
            SCString DiagMsg;
            DiagMsg.Format("MACDP RefRange DIAG chart %d: call, inputs use %d from %d to %d, chart mode %d from %d to %d, full recalc %d, bars %d",
                sc.ChartNumber, Seen[0], Seen[1], Seen[2], Seen[3], Seen[4], Seen[5], sc.IsFullRecalculation, sc.ArraySize);
            sc.AddMessageToLog(DiagMsg, 0);
        }
    }

    if (Input_UseRange.GetInt() == 0)
        return;

    int WantedFrom = Input_FromDate.GetInt();
    int WantedTo   = Input_ToDate.GetInt();
    int& Reasserts = sc.GetPersistentInt(0);

    bool InEffect = (sc.LoadChartDataByDateRange == 1 && sc.ChartDataStartDate == WantedFrom && sc.ChartDataEndDate == WantedTo);

    if (InEffect)
    {
        if (sc.IsFullRecalculation && sc.ArraySize > 0)
        {
            SCString InEffectMsg;
            InEffectMsg.Format("MACDP RefRange chart %d: range in effect, bars %d, first %s, last %s", sc.ChartNumber, sc.ArraySize,
                sc.DateTimeToString(sc.BaseDateTimeIn[0], FLAG_DT_COMPLETE_DATETIME).GetChars(),
                sc.DateTimeToString(sc.BaseDateTimeIn[sc.ArraySize - 1], FLAG_DT_COMPLETE_DATETIME).GetChars());
            sc.AddMessageToLog(InEffectMsg, 0);
        }
        Reasserts = 0;
        return;
    }

    // The change takes effect after this function returns (the chart reloads). A reload may bring back
    // the old range, so at most 3 attempts in a row to avoid a reload loop.
    if (Reasserts >= 3)
        return;
    Reasserts++;

    int OldMode = sc.LoadChartDataByDateRange;
    int OldFrom = sc.ChartDataStartDate;
    int OldTo   = sc.ChartDataEndDate;

    sc.LoadChartDataByDateRange = 1;
    sc.ChartDataStartDate = WantedFrom;
    sc.ChartDataEndDate   = WantedTo;

    SCString SetMsg;
    SetMsg.Format("MACDP RefRange chart %d: range requested from %d to %d (attempt %d, was mode %d from %d to %d)", sc.ChartNumber,
        WantedFrom, WantedTo, Reasserts, OldMode, OldFrom, OldTo);
    sc.AddMessageToLog(SetMsg, 0);
}
