#include "sierrachart.h"

SCDLLName("MACDP_MultiTF2")

// A red text in the middle of the chart (same look as in D1BarReplay): a slot cannot draw its line (the MACDPredictor study is
// missing on a reference chart or has not filled its array, too few bars, a wrong interval). The drawing number is kept in
// persistent 50. An empty Text removes the text.
static void ShowChartWarning(SCStudyInterfaceRef sc, const char* Text)
{
    int& Line = sc.GetPersistentInt(50);

    // The drawing may have vanished (chart reload): then the number is stale
    if (Line != 0 && sc.ChartDrawingExists(sc.ChartNumber, Line) == 0)
        Line = 0;

    if (Text == NULL || Text[0] == '\0')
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
    Tool.Text = Text;
    Tool.DrawUnderneathMainGraph = 0;

    if (Line != 0)
        Tool.LineNumber = Line;

    if (sc.UseTool(Tool) > 0)
        Line = Tool.LineNumber;
}

// A slot that cannot draw its line: the problem is noted per slot. The first moments of a problem are normal (a button just
// pressed, a reference chart still loading, the new bar of the HTF chart whose predictor value is not calculated yet), so it
// is added to AllText (the text on the chart) only after it has lasted HoldSeconds: 3 s, and 10 s for a problem that
// can be only a slow load (the data of a continuous contract may take longer). Persistent SCDateTime 40-46 = when the
// problem started (0 = none). Channel 0 = the slot cannot draw its line; channel 1 = the time zone of the reference chart
// differs (the line is drawn); a channel has its own timer, at +100. Nothing is written to the Message Log.
static const double ProblemHoldSeconds = 3.0;
static const double LoadingProblemHoldSeconds = 10.0;

static void NoteSlotProblem(SCStudyInterfaceRef sc, int Slot, const char* SlotLabel, const char* Problem, SCString& AllText, int Channel = 0, double HoldSeconds = ProblemHoldSeconds)
{
    SCDateTime& Since = sc.GetPersistentSCDateTime(40 + Slot + 100 * Channel);
    if (Since.GetAsDouble() == 0.0)
        Since = sc.CurrentSystemDateTime;

    const double Seconds = (sc.CurrentSystemDateTime.GetAsDouble() - Since.GetAsDouble()) * 86400.0;
    if (Seconds < HoldSeconds)
        return;

    AllText.AppendFormat("%s%s: %s", AllText.GetLength() > 0 ? "\n" : "", SlotLabel, Problem);
}

// The slot is fine (or switched off): forget its problem.
static void ClearSlotProblem(SCStudyInterfaceRef sc, int Slot, int Channel = 0)
{
    sc.GetPersistentSCDateTime(40 + Slot + 100 * Channel) = 0.0;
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
    // HTF slots: 0=Q1, 1=Monthly, 2=W1, 3=D1, 4=H4, 5=H1, 6=M20
    // Subgraph[i]            = the Predictor line of slot i (visible on the current chart)
    // The predictor values are NOT calculated here: each reference chart gets the MACDPredictor study (added by this study),
    // and this study reads its subgraph 0 (indexed by reference bar). The extra arrays of the subgraphs (Subgraph[i].Arrays) are not used; the main data array Subgraph[i][j] holds the drawn line.
    // PersistentInt(0..6)    = refChartNumber per slot (kept while the slot is off if its chart takes part in Bar Replay: closed later)
    // PersistentInt(10..16)  = active state per slot (1=on, 0=off)
    // PersistentInt(20..26)  = reference chart number of the last MACDPredictor add per slot (0 = none)
    // PersistentSCDateTime(20..26) = time of that add (a second add is held back for 5 s)
    // PersistentInt(50)      = number of the warning text drawing (a slot cannot draw its line)
    // PersistentInt(60..66)  = reference chart number of the last helper (MACDP Ref Range) add per slot (0 = none)
    // PersistentSCDateTime(60..66) = time of that add (a second add is held back for 5 s)
    // PersistentSCDateTime(40..46) = when a slot's problem started (0 = none)
    // PersistentSCDateTime(140..146) = the same for the time-zone warning (channel 1 of NoteSlotProblem)
    // PersistentInt(30..36)  = MACDPredictor adds on the current reference chart of the slot (at most MaxStudyAddTries)
    // PersistentInt(90..96)  = helper adds on the current reference chart of the slot (at most MaxStudyAddTries)
    // PersistentInt(110..116) = 1 when the last attempt to open the reference chart of the slot returned no chart
    // PersistentSCDateTime(240..246) = the same as 40..46 for the 'helper study missing' text (channel 2 of NoteSlotProblem)
    // PersistentInt(80) = the startup cleanup of leftover reference charts is finished; PersistentSCDateTime(80) = its first call
    // Input(12..18)         = reference chart number per slot, mirrored from PersistentInt(0..6) and saved with the chart (hidden)

    // Line colour (R, G, B) and width of each slot. Set in SetDefaults and forced again on every call (see the end of the
    // function), so a saved instance and the Settings dialog cannot change them.
    static const int SGColorRGB[7][3] = {
        { 192,  64,   0 },   // slot 0: Q1
        {   0,   0, 255 },   // slot 1: M1
        {   0, 192,   0 },   // slot 2: W1
        {   0,   0,   0 },   // slot 3: D1
        { 255,   0,   0 },   // slot 4: H4
        { 255,   0, 255 },   // slot 5: H1
        { 255, 128,   0 }    // slot 6: M20
    };
    static const int SGLineWidth[7] = { 6, 6, 6, 6, 5, 4, 3 };

    if (sc.SetDefaults)
    {
        sc.GraphName = "DiNapoli MACD Predictor Multi-TF Manager";
        sc.AutoLoop = 0;           // Manual looping: a separate loop per HTF
        sc.UpdateAlways = 0;
        sc.GraphRegion = 0;

        sc.DisplayStudyName = 0;
        sc.DisplayStudyInputValues = 0;
        sc.GlobalDisplayStudySubgraphsNameAndValue = 1;

        // 7 inputs for the button numbers (Q1 to M20, numbering from 6)
        sc.Input[0].Name = "Button Quarterly";     sc.Input[0].SetInt(6);
        sc.Input[1].Name = "Button Monthly";       sc.Input[1].SetInt(7);
        sc.Input[2].Name = "Button Weekly";        sc.Input[2].SetInt(8);
        sc.Input[3].Name = "Button Daily";         sc.Input[3].SetInt(9);
        sc.Input[4].Name = "Button H4";            sc.Input[4].SetInt(10);
        sc.Input[5].Name = "Button H1";            sc.Input[5].SetInt(11);
        sc.Input[6].Name = "Button M20";           sc.Input[6].SetInt(12);
        for (int i = 0; i < 7; i++)
            sc.Input[i].SetIntLimits(1, 150);   // a Control Bar button number (0 would match every call without a button event)
        sc.Input[7].Name = "Min Bars HTF";         sc.Input[7].SetInt(100);
        sc.Input[7].SetIntLimits(0, 1000);   // a negative number of bars makes no sense; 1000 is the upper limit chosen by the user (a huge value gave a huge date span)
        sc.Input[8].Name = "Hide reference charts (HideNewChart)";
        sc.Input[8].SetYesNo(1);   // hidden by default
        sc.Input[9].Name = "Projection to the end of the HTF bar";  // ← ZMIANA
        sc.Input[9].SetYesNo(1);   // on by default
        // Input 10 (the helper study sets the date range of the reference chart) has no Name: it is hidden in the settings
        // window but still read by the code. It stays Yes; without it moving the date back, Bar Replay and Q1 do not work.
        sc.ProcessStudyUnsetInputs = 1;   // input 10 is unnamed and input 11 after it is named; inputs 12-18 are unnamed
        sc.Input[10].SetYesNo(1);  // yes = the helper study sets the date range of the reference chart
        sc.Input[11].Name = "Continuous chart for Q1 M1 W1 (Date Rule Rollover)";
        sc.Input[11].SetCustomInputStrings("Same as main chart;Yes;No");
        sc.Input[11].SetCustomInputIndex(0);   // 0 = same as the main chart (the behaviour before this input existed)
        // Inputs 12-18 (no Name = hidden): the reference chart number of each slot, written by the study. They are saved with the
        // chart, so after a Sierra restart they tell which hidden reference charts an earlier session left in the chartbook
        // (see STARTUP CLEANUP). Do not change them by hand.
        for (int i = 12; i < 19; i++)
            sc.Input[i].SetInt(0);

        sc.NumberOfForwardColumns = 100;  // ← ZMIANA: reserves 100 forward bars (~33 h on M20)

        const char* SGNames[7] = {
            "MACDP Q1", "MACDP M1", "MACDP W1", "MACDP D1",
            "MACDP H4", "MACDP H1",     "MACDP M20"
        };

        for (int i = 0; i < 7; i++)
        {
            sc.Subgraph[i].Name        = SGNames[i];
            sc.Subgraph[i].DrawStyle   = DRAWSTYLE_IGNORE;    // hidden until the button is pressed
            sc.Subgraph[i].PrimaryColor = RGB(SGColorRGB[i][0], SGColorRGB[i][1], SGColorRGB[i][2]);
            sc.Subgraph[i].LineWidth   = SGLineWidth[i];
            sc.Subgraph[i].GraphicalDisplacement = 0;  // ← ZMIANA: the HTF shift is done by hand in the data (refIdx-1), not by Sierra
            sc.Subgraph[i].DisplayNameValueInDataLine    = 0;
            sc.Subgraph[i].DisplayNameValueInWindowsFlags = 1;
            sc.Subgraph[i].IncludeInSpreadsheet  = 0;         // Spreadsheet Guard
            sc.Subgraph[i].IncludeInStudySummary = 0;
            sc.Subgraph[i].LineLabel = LL_DISPLAY_VALUE | LL_VALUE_ALIGN_VALUES_SCALE | LL_VALUE_ALIGN_CENTER;
        }

        return;
    }

    // Force NumberOfForwardColumns for existing instances (SetDefaults does not overwrite the saved settings)  // ← ZMIANA
    if (sc.NumberOfForwardColumns < 100)
        sc.NumberOfForwardColumns = 100;

    // Forward projection: Sierra's own studies that write into the forward columns also set this on every subgraph they
    // write (Studies2.cpp 1610-1612: NumberOfForwardColumns - 1), so that those columns are graphed. Set outside SetDefaults,
    // like the line above.
    for (int i = 0; i < 7; i++)
        sc.Subgraph[i].ExtendedArrayElementsToGraph = sc.NumberOfForwardColumns - 1;

    // --- CLEANUP: close all reference charts when the study is removed from the chart ---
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
            sc.GetPersistentInt(60 + i) = 0;
            sc.GetPersistentInt(10 + i) = 0;   // the reference chart is closed, so the slot is no longer active
            ClearSlotProblem(sc, i);
            ClearSlotProblem(sc, i, 1);
            ClearSlotProblem(sc, i, 2);
        }
        ShowChartWarning(sc, "");
        return;
    }

    // --- FIXED HTF PARAMETERS (shared by all instances, const = safe) ---
    static const int HTFIsIntraday[7] = {0, 0, 0, 0, 1, 1, 1};

    static const int HTFBarPeriod[7]  = {
        HISTORICAL_CHART_PERIOD_QUARTERLY,  // slot 0: Q1
        HISTORICAL_CHART_PERIOD_MONTHLY,    // slot 1: Monthly
        HISTORICAL_CHART_PERIOD_WEEKLY,     // slot 2: W1
        HISTORICAL_CHART_PERIOD_DAYS,       // slot 3: D1
        0, 0, 0                             // slot 4-6: intraday (unused)
    };

    static const int HTFBarSeconds[7] = {
        0, 0, 0, 0,     // slot 0-3: daily (unused)
        240 * 60,        // slot 4: H4
        60  * 60,        // slot 5: H1
        20  * 60         // slot 6: M20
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

    // How many times the manager adds MACDPredictor, and the helper, to one reference chart. A study that was just added is not
    // found by name for a short time, so an add is repeated only after 5 s; after this many adds only the warning text stays.
    static const int MaxStudyAddTries = 3;

    // Seconds after an add of MACDPredictor or of the helper during which a second add is held back and the study is not yet
    // reported as missing (a study that was just added is not found by name for about 0.3 s).
    static const double StudyAddHoldSeconds = 5.0;

    int MinBars = sc.Input[7].GetInt();

    // --- BUTTON EVENT DETECTION ---
    // sc.MenuEventID == the number of the button that was pressed
    for (int i = 0; i < 7; i++)
    {
        if (sc.MenuEventID == 0 || sc.MenuEventID != sc.Input[i].GetInt()) continue;

        int& active      = sc.GetPersistentInt(10 + i);
        int& refChartNum = sc.GetPersistentInt(i);

        active = !active;   // toggle

        if (active == 1)
        {
            // Switched on: schedule opening the reference chart and a full recalculation
            sc.FlagFullRecalculate = 1;
        }
        else
        {
            // Switched off: close the reference chart, hide the line at once
            if (refChartNum != 0)
            {
                // A reference chart that takes part in Bar Replay (replay of all charts in the chartbook) is NOT closed now:
                // closing it closes the Replay Chart window. It stays open, hidden, and is closed below once the replay has stopped.
                const int refReplayStatus = sc.GetReplayStatusFromChart(refChartNum);
                if (refReplayStatus != REPLAY_RUNNING && refReplayStatus != REPLAY_PAUSED)
                {
                    sc.CloseChart(refChartNum);
                    refChartNum = 0;
                }
            }
            if (refChartNum == 0)
            {
                sc.GetPersistentInt(20 + i) = 0;   // forget the predictor add of the closed reference chart
                sc.GetPersistentInt(60 + i) = 0;   // forget the helper add of the closed reference chart
            }
            ClearSlotProblem(sc, i);
            ClearSlotProblem(sc, i, 1);
            ClearSlotProblem(sc, i, 2);
            sc.GetPersistentInt(110 + i) = 0;   // forget a failed open of the closed reference chart
            // The projection writes NumberOfForwardColumns - 1 columns (ProjMaxCols), so the same number is cleared
            for (int k = 0; k < sc.NumberOfForwardColumns - 1; k++)  // ← ZMIANA: clears the forward positions
                sc.Subgraph[i][sc.ArraySize + k] = 0;
            sc.Subgraph[i].DrawStyle = DRAWSTYLE_IGNORE;
        }
        break;   // only one button matches at a time
    }

    // --- DEFERRED CLOSE: a slot that was switched off during Bar Replay still has its reference chart open ---
    // (slot not active, chart number kept). The chart is closed here as soon as it no longer takes part in the replay.
    // Switching the slot on again before that reuses the open chart (the open step below passes its number as PriorChartNumber).
    for (int i = 0; i < 7; i++)
    {
        int& pendingRefChartNum = sc.GetPersistentInt(i);
        if (sc.GetPersistentInt(10 + i) != 0 || pendingRefChartNum == 0) continue;   // slot active, or no chart left open

        const int pendingReplayStatus = sc.GetReplayStatusFromChart(pendingRefChartNum);
        if (pendingReplayStatus == REPLAY_RUNNING || pendingReplayStatus == REPLAY_PAUSED) continue;   // still in the replay

        sc.CloseChart(pendingRefChartNum);
        pendingRefChartNum = 0;
        sc.GetPersistentInt(20 + i) = 0;   // forget the predictor add of the closed reference chart
        sc.GetPersistentInt(60 + i) = 0;   // forget the helper add of the closed reference chart
    }

    // --- STARTUP CLEANUP: hidden reference charts that an earlier session left in the saved chartbook ---
    // The persistents are lost at a Sierra restart (every slot is OFF), but a chartbook saved while a slot was ON still holds its
    // hidden reference chart. Inputs 12-18 remember the chart number per slot (written at the end of this function and saved with
    // the chart), so a number found there while the slot is OFF in this session is a leftover. It is closed only when that chart
    // still carries the helper study "MACDP Ref Range" (our mark), so a chart of the user is never closed. The charts of a chartbook
    // load one after another and a chart that is not loaded yet looks like a missing one, so the attempts go on for a while.
    static const double CleanupWindowSeconds = 30.0;
    int& CleanupDone = sc.GetPersistentInt(80);
    if (CleanupDone == 0 && sc.ArraySize > 0)
    {
        SCDateTime& CleanupStart = sc.GetPersistentSCDateTime(80);
        if (CleanupStart.GetAsDouble() == 0.0)
            CleanupStart = sc.CurrentSystemDateTime;

        bool AllHandled = true;
        for (int i = 0; i < 7; i++)
        {
            const int StoredNum = sc.Input[12 + i].GetInt();
            if (StoredNum == 0) continue;
            if (sc.GetPersistentInt(10 + i) != 0 || sc.GetPersistentInt(i) != 0) continue;   // the slot is in use in this session

            if (StoredNum != sc.ChartNumber && sc.GetStudyIDByName(StoredNum, "MACDP Ref Range", 0) > 0)
            {
                sc.CloseChart(StoredNum);
                sc.Input[12 + i].SetInt(0);
            }
            else
                AllHandled = false;   // not found (yet): the chart may still be loading, or it is gone
        }

        if (AllHandled || (sc.CurrentSystemDateTime.GetAsDouble() - CleanupStart.GetAsDouble()) * 86400.0 > CleanupWindowSeconds)
        {
            CleanupDone = 1;   // the numbers that were never found are overwritten by the next step
        }
    }

    // --- INTERVAL GUARD: the reference bar must be longer than the bar of this chart ---
    // Worked out before the reference charts are opened, so that a slot that can never draw does not load a chart for nothing.
    // Intraday main chart: compare seconds per bar (only an intraday slot can be too short). Daily-type main chart (Daily, Weekly,
    // Monthly, Quarterly): sc.SecondsPerBar is stale there, so the chart is judged by its historical period (1 = days, 2 = weekly,
    // 3 = monthly, 4 = quarterly): an intraday slot is always too short, a daily-type slot must have a longer period than this chart.
    n_ACSIL::s_BarPeriod ThisBarPeriod;
    sc.GetBarPeriodParametersForChart(sc.ChartNumber, ThisBarPeriod);
    const bool ThisChartIsDailyType = (ThisBarPeriod.ChartDataType == DAILY_DATA);

    bool HTFNotLarger[7];
    for (int i = 0; i < 7; i++)
    {
        if (ThisChartIsDailyType)
            HTFNotLarger[i] = HTFIsIntraday[i] || (HTFBarPeriod[i] <= (int)ThisBarPeriod.HistoricalChartBarPeriodType);
        else
            HTFNotLarger[i] = (HTFIsIntraday[i] && sc.SecondsPerBar > 0 && HTFBarSeconds[i] <= sc.SecondsPerBar);
    }

    // --- OPEN REFERENCE CHARTS FOR ACTIVE SLOTS (only on a full recalculation) ---
    if (sc.IsFullRecalculation)
    {
        for (int i = 0; i < 7; i++)
        {
            if (sc.GetPersistentInt(10 + i) == 0) continue;   // slot not active
            if (HTFNotLarger[i]) continue;   // it can never draw: no chart is opened for it (the slot loop shows the text)

            int& refChartNum = sc.GetPersistentInt(i);

            s_ACSOpenChartParameters params;
            params.PriorChartNumber = refChartNum;             // reuse if already open
            // --- Never reuse a chart that the user opened himself ---
            // Without this flag, Sierra may hand back an already open chart with the same symbol and interval (a chart the user
            // works on, with his drawings), and switching the button OFF would then close it. A chart opened by this study
            // (refChartNum != 0) is found through PriorChartNumber; only the first open of a slot forces a brand new chart.
            if (refChartNum == 0)
                params.AlwaysOpenNewChart = 1;
            // --- Match the data symbol and the continuous futures option of this chart ---
            // Without the option the reference chart is a single-contract chart with a short history.
            params.Symbol   = sc.Symbol;
            // Q1, Monthly and W1 (slots 0-2) can be forced to a continuous contract (date rule rollover, not back adjusted) or
            // to a single contract by input 11; index 0 = copy the option of this chart. Other slots always copy it.
            int refContinuousOption = sc.ContinuousFuturesContractOption;
            if (i <= 2)
            {
                const unsigned int ContinuousMode = sc.Input[11].GetIndex();
                if (ContinuousMode == 1)
                    refContinuousOption = CFCO_DATE_RULE_ROLLOVER;
                else if (ContinuousMode == 2)
                    refContinuousOption = CFCO_NONE;
            }
            params.ContinuousFuturesContractOption = refContinuousOption;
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

            // A failed open is remembered, so that the slot loop can tell it from 'just switched on' and show a text
            int& openFailed = sc.GetPersistentInt(110 + i);
            if (refChartNum == 0)
                openFailed = 1;
            else if (openFailed != 0)
            {
                openFailed = 0;
                ClearSlotProblem(sc, i);   // the timer of the 'could not be opened' text must not count for a later problem
            }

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

                // A study that was just added is not found by name for a short time (the predictor: about 0.3 s), and a second full
                // recalculation in that time added a second helper (log 2026-12-01 06:21). A second add is held back for 5 s.
                int& helperAddedOnChart = sc.GetPersistentInt(60 + i);                 // reference chart number of the last add
                SCDateTime& helperAddedAt = sc.GetPersistentSCDateTime(60 + i);       // time of the last add
                const bool helperAddHeld = (helperAddedOnChart == refChartNum
                    && (sc.CurrentSystemDateTime.GetAsDouble() - helperAddedAt.GetAsDouble()) * 86400.0 < StudyAddHoldSeconds);

                int& helperAddTries = sc.GetPersistentInt(90 + i);   // adds on this reference chart
                if (helperAddedOnChart != refChartNum)
                    helperAddTries = 0;   // a new reference chart: count again

                if (workerID == 0 && !helperAddHeld && helperAddTries < MaxStudyAddTries)
                {
                    helperAddTries++;
                    n_ACSIL::s_AddStudy AddStudy;
                    AddStudy.ChartNumber = refChartNum;
                    AddStudy.StudyID = 0;
                    AddStudy.CustomStudyFileAndFunctionName = "MACDP_MultiTF.scsf_MACDP_RefRange";
                    // The return value is a success flag, not the study ID (the log showed 1 while the real IDs were 2 and 25),
                    // so the ID is looked up by name. A study just added may not be found yet: the next full recalculation
                    // (tagged when the reference chart finishes loading) finds it.
                    sc.AddStudyToChart(AddStudy);
                    helperAddedOnChart = refChartNum;
                    helperAddedAt = sc.CurrentSystemDateTime;
                    workerID = sc.GetStudyIDByName(refChartNum, "MACDP Ref Range", 0);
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
                        sc.SetChartStudyInputInt(refChartNum, workerID, 0, 1);
                        sc.SetChartStudyInputInt(refChartNum, workerID, 1, refFromDate);
                        sc.SetChartStudyInputInt(refChartNum, workerID, 2, refToDate);
                    }
                }
            }

            // The MACDPredictor study is NOT added here: a new reference chart loads a template that may already contain it,
            // and right after the chart is opened the lookup by name still returns 0 (2026-11-30 log), so adding it here
            // made a duplicate. It is looked up and, only when missing, added in the slot loop below, after the chart has data.
        }
    }

    // --- MAPPING FOR EACH ACTIVE SLOT (the predictor values are read from MACDPredictor on the reference chart) ---
    SCString WarningText;   // one line per slot that cannot draw its line for longer than 3 or 10 s (NoteSlotProblem)
    SCString ZoneWarningText;   // one line per slot whose reference chart has another time zone for longer than 3 s
    SCString RangeWarningText;   // one line per slot whose reference chart has no helper study (its date range is not set)
    SCString ThisTimeZone = sc.GetChartTimeZone(sc.ChartNumber);

    for (int i = 0; i < 7; i++)
    {
        int& active      = sc.GetPersistentInt(10 + i);
        int& refChartNum = sc.GetPersistentInt(i);

        if (active == 0) continue;

        // A slot that can never draw has no reference chart (the open step skips it): only the text. The check comes first
        // so that the text shows although no chart exists. Hold 0 s: nothing is loading here, so there is nothing to wait for,
        // and no chart means no further calls that could bring the text later (the text shows in the call of the click).
        if (HTFNotLarger[i])
        {
            NoteSlotProblem(sc, i, HTFBtnLabels[i], "the HTF interval is not larger than the interval of this chart - check the HTF choice", WarningText, 0, 0.0);
            continue;
        }

        if (refChartNum == 0)
        {
            // Just switched on, the reference chart is not opened yet: nothing is wrong. But when the last attempt to open it
            // returned no chart (the open step sets the flag), the text shows at once (hold 0 s): with no reference chart no
            // further call would bring it later, like the interval text above.
            ClearSlotProblem(sc, i, 1);
            ClearSlotProblem(sc, i, 2);
            if (sc.GetPersistentInt(110 + i) != 0)
                NoteSlotProblem(sc, i, HTFBtnLabels[i], "the reference chart could not be opened - switch the button off and on", WarningText, 0, 0.0);
            else
                ClearSlotProblem(sc, i);
            continue;
        }

        SCGraphData RefData;
        sc.GetChartBaseData(refChartNum, RefData);   // auto-trigger when the reference chart finishes loading
        SCFloatArrayRef RefClose = RefData[SC_LAST];
        int refSize = RefClose.GetArraySize();

        // Guard conditions
        if (refSize == 0)
        {
            // Data is still loading (GetChartBaseData will trigger a call when it is ready) or the chart is gone: the problem
            // is shown only when it lasts (NoteSlotProblem holds a loading problem back for 10 s)
            NoteSlotProblem(sc, i, HTFBtnLabels[i], "the reference chart has no data (still loading, or the chart was closed) - if this stays, switch the button off and on", WarningText, 0, LoadingProblemHoldSeconds);
            continue;
        }

        // --- Time zone: both charts must use the same one, otherwise the bars are matched at the wrong times and the line is shifted ---
        // The open step sets the zone of the reference chart when it differs; this check tells when that did not work (a zone that
        // Sierra cannot map, for example a custom one). The line is still drawn, only the warning shows.
        SCString RefTimeZone = sc.GetChartTimeZone(refChartNum);
        if (ThisTimeZone.CompareNoCase(RefTimeZone) != 0)
            NoteSlotProblem(sc, i, HTFBtnLabels[i], "the time zone of the reference chart differs from this chart", ZoneWarningText, 1);
        else
            ClearSlotProblem(sc, i, 1);

        // --- Helper study: without it the date range of the reference chart is not set (the line may be missing or cut) ---
        // Reported only when the helper was added the full number of times, the last add is older than the hold time (a study just
        // added is not found by name for a short time) and the lookup by name still finds nothing. The line is still drawn
        // where the data allow it, so this has its own text (channel 2).
        if (sc.Input[10].GetYesNo()
            && sc.GetPersistentInt(90 + i) >= MaxStudyAddTries
            && sc.GetPersistentInt(60 + i) == refChartNum
            && (sc.CurrentSystemDateTime.GetAsDouble() - sc.GetPersistentSCDateTime(60 + i).GetAsDouble()) * 86400.0 >= StudyAddHoldSeconds
            && sc.GetStudyIDByName(refChartNum, "MACDP Ref Range", 0) == 0)
            NoteSlotProblem(sc, i, HTFBtnLabels[i], "the helper study MACDP Ref Range could not be added - switch the button off and on", RangeWarningText, 2);
        else
            ClearSlotProblem(sc, i, 2);

        // The line shows reference bar - 1 and only from index Min Bars on, and the last reference bar is never used, so fewer
        // than Min Bars + 2 reference bars can never draw anything. The text says how many bars there are and what limits them.
        if (refSize < MinBars + 2)
        {
            SCString TooFewText;
            if (HTFIsIntraday[i])
                TooFewText.Format("too few bars on the reference chart (%d, needed %d) - decrease Min Bars HTF (this slot loads only about %d days of data)", refSize, MinBars + 2, RefDays);
            else
                TooFewText.Format("too few bars on the reference chart (%d, needed %d) - decrease Min Bars HTF", refSize, MinBars + 2);
            NoteSlotProblem(sc, i, HTFBtnLabels[i], TooFewText.GetChars(), WarningText, 0, LoadingProblemHoldSeconds);
            continue;
        }

        // This chart has no bars yet (still loading): nothing to map, and the forward projection reads its last bar
        if (sc.ArraySize == 0)
            continue;

        // --- Predictor values: the MACDPredictor study on the reference chart (subgraph 0, one value per reference bar) ---
        // The array has the size of the reference chart and the same index as RefClose. Right after the study was added
        // it may not be found or filled yet: the slot is then skipped (the next call tries again) and the warning text
        // is shown when this lasts (see after the loop).
        int predID = sc.GetStudyIDByName(refChartNum, "DiNapoli MACD Predictor", 0);
        bool predAddInProgress = false;   // the study was just added (or an add is waiting to become findable): not an error yet

        // --- Check first, add only when the study is not on the reference chart ---
        // This point is reached only when the reference chart has data and passed the guards above, so the template of a new chart
        // is already applied (right after the chart is opened the lookup returns 0 although the template has the study).
        // After an add the study is not found for a short time (about 0.3 s in the log), so a second add is held back for 5 s.
        if (predID == 0)
        {
            int& predAddedOnChart = sc.GetPersistentInt(20 + i);              // reference chart number of the last add
            SCDateTime& predAddedAt = sc.GetPersistentSCDateTime(20 + i);     // time of the last add
            double secondsSinceAdd = (sc.CurrentSystemDateTime.GetAsDouble() - predAddedAt.GetAsDouble()) * 86400.0;

            if (predAddedOnChart == refChartNum && secondsSinceAdd < StudyAddHoldSeconds)
            {
                predAddInProgress = true;
            }
            else
            {
                // A repeated add (the earlier add never became findable) counts as an error, the first one does not
                bool isRetry = (predAddedOnChart == refChartNum);
                int& predAddTries = sc.GetPersistentInt(30 + i);   // adds on this reference chart
                if (!isRetry)
                    predAddTries = 0;   // a new reference chart: count again

                // After MaxStudyAddTries adds nothing is added any more; the warning text below stays
                if (predAddTries < MaxStudyAddTries)
                {
                    n_ACSIL::s_AddStudy AddPred;
                    AddPred.ChartNumber = refChartNum;
                    AddPred.StudyID = 0;
                    // Built at run time from two pieces: a literal containing "scsf_" would sit in this DLL as plain text and the
                    // Add Study list would show it as a study of this DLL (error 127). The name is "MACDPredictor.scsf_DiNapoliMACDP".
                    AddPred.CustomStudyFileAndFunctionName.Format("%s%s", "MACDPredictor.scs", "f_DiNapoliMACDP");
                    sc.AddStudyToChart(AddPred);   // the return value is a success flag, not the ID
                    predAddTries++;
                    predAddedOnChart = refChartNum;
                    predAddedAt = sc.CurrentSystemDateTime;
                    predID = sc.GetStudyIDByName(refChartNum, "DiNapoli MACD Predictor", 0);
                    predAddInProgress = !isRetry;
                }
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
            {
                // Two different causes, two texts: no study found (the DLL may be missing) and a study without values (still
                // calculating, or switched off in the template of the reference chart)
                if (predID <= 0)
                    NoteSlotProblem(sc, i, HTFBtnLabels[i], "the MACDPredictor study is missing on the reference chart (check that MACDPredictor_64.dll is built, then switch the button off and on)", WarningText, 0, LoadingProblemHoldSeconds);
                else
                    NoteSlotProblem(sc, i, HTFBtnLabels[i], "the MACDPredictor study on the reference chart gives no values (still calculating, or switched off in the chart template - check its settings)", WarningText, 0, LoadingProblemHoldSeconds);
            }
            continue;
        }

        // Mapping loop: each bar of the current chart -> the corresponding bar of the reference chart
        // The "steps" come out automatically: the same D1 value for many H4 bars
        int mapFrom = sc.IsFullRecalculation ? 0 : sc.UpdateStartIndex;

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
            int displayIdx = refIdx - 1;  // ← ZMIANA: shift by 1 HTF bar (like GraphicalDisplacement=1, but on the HTF scale)

            sc.Subgraph[i][j] = (displayIdx >= MinBars && displayIdx < predSize) ? PredArr[displayIdx] : 0;
        }

        // Forward projection: the line over the CURRENT HTF bar (the one that contains the last bar of this chart) continues,
        // with the same value, to the end of that HTF bar. The value of the next HTF bar is not drawn.
        // Only the forward columns of this chart are written (NumberOfForwardColumns + ExtendedArrayElementsToGraph).
        // The end is found from the times of the forward columns (sc.BaseDateTimeIn beyond ArraySize). They skip the
        // daily break (17:00-18:00) but not the weekend, so a column does not mean an open market:
        //   intraday slots: the column time is before the nominal end of the HTF bar (its start + its length); the end time that
        //     Sierra reports for the live bar is only the time of its last tick (06:07 for an H4 bar that started at 06:00)
        //   daily slots: the trading day of the column (a weekday for W1 and D1 only) lies in the same trading day, trading week, month or
        //     quarter as the last bar (a daily reference bar starts and ends at 00:00 of its date, so its end time is useless)
        {
            const int ProjMaxCols = sc.NumberOfForwardColumns - 1;   // Sierra's own studies extend the subgraph by NumberOfForwardColumns - 1
            int forwardBars = 0;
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
                            // The weekday test applies to W1 and D1 only: Q1 and Monthly go on through a weekend inside the period
                            const bool WeekdayRequired = (i == 2 || i == 3);
                            Inside = ((!WeekdayRequired || SCDateTime(ColDay, 0).GetDayOfWeekMondayBased() <= 4) && HTFPeriodKey(i, ColDay) == ProjLastKey);
                        }

                        if (!Inside)
                            break;   // the first forward column outside the HTF bar: the line is cut here
                        forwardBars++;
                    }
                }
            }

            const float projVal = sc.Subgraph[i][sc.ArraySize - 1];
            for (int k = 0; k < forwardBars; k++)
                sc.Subgraph[i][sc.ArraySize + k] = projVal;
            for (int k = forwardBars; k < ProjMaxCols; k++)
                sc.Subgraph[i][sc.ArraySize + k] = 0;   // stop the line after the projection and clear what an earlier call left
        }

        // Data ready: show the line
        ClearSlotProblem(sc, i);
        sc.Subgraph[i].DrawStyle = DRAWSTYLE_LINE;
    }

    // --- Warning text when a slot cannot draw its line (NoteSlotProblem holds a problem back for 3 or 10 s, 0 s for the interval).
    // Also on a full recalculation: a full recalculation removes the text that an earlier call drew, and with no ticks no later
    // call would draw it again (a click on a slot that cannot draw showed the text and made it vanish). The text is removed as
    // soon as no slot has a problem. ---
    if (WarningText.GetLength() == 0 && ZoneWarningText.GetLength() == 0 && RangeWarningText.GetLength() == 0)
        ShowChartWarning(sc, "");
    else
    {
        SCString FullWarning;
        if (WarningText.GetLength() > 0)
            FullWarning.Format("MACDP Multi-TF - the line is not drawn:\n%s", WarningText.GetChars());
        if (ZoneWarningText.GetLength() > 0)
            FullWarning.AppendFormat("%sMACDP Multi-TF - the line may be shifted in time:\n%s", FullWarning.GetLength() > 0 ? "\n" : "", ZoneWarningText.GetChars());
        if (RangeWarningText.GetLength() > 0)
            FullWarning.AppendFormat("%sMACDP Multi-TF - the date range of the reference chart is not set (the line may be missing or cut):\n%s", FullWarning.GetLength() > 0 ? "\n" : "", RangeWarningText.GetChars());
        ShowChartWarning(sc, FullWarning.GetChars());
    }

    // --- Remember the reference chart number of each slot in the hidden inputs 12-18 (read by STARTUP CLEANUP after a restart) ---
    // Written only when it differs, and only after the cleanup has read the numbers of the earlier session.
    if (CleanupDone != 0)
    {
        for (int i = 0; i < 7; i++)
        {
            if (sc.Input[12 + i].GetInt() != sc.GetPersistentInt(i))
                sc.Input[12 + i].SetInt(sc.GetPersistentInt(i));
        }
    }

    // --- UI UPDATE: button labels and states for all 7 slots ---
    for (int i = 0; i < 7; i++)
    {
        int btn    = sc.Input[i].GetInt();
        int active = sc.GetPersistentInt(10 + i);

        // ← ZMIANA: force GraphicalDisplacement=0 in the code, not only in SetDefaults.
        // Reason: SetDefaults does not overwrite the saved settings of an existing study.
        // Without this, the old setting (=1) caused a double shift together with the
        // refIdx-1 shift in the data -> values off by 2 HTF bars.
        sc.Subgraph[i].GraphicalDisplacement = 0;

        // Colour and width are fixed (the user's table at the top of the function): forced here like the displacement
        sc.Subgraph[i].PrimaryColor = RGB(SGColorRGB[i][0], SGColorRGB[i][1], SGColorRGB[i][2]);
        sc.Subgraph[i].LineWidth    = SGLineWidth[i];

        // A slot that is off draws nothing: forced here too, so a saved chart cannot bring back a visible line of an off slot
        if (active == 0)
            sc.Subgraph[i].DrawStyle = DRAWSTYLE_IGNORE;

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

    if (Input_UseRange.GetInt() == 0)
        return;

    int WantedFrom = Input_FromDate.GetInt();
    int WantedTo   = Input_ToDate.GetInt();
    int& Reasserts = sc.GetPersistentInt(0);

    // New dates from the manager (a date moved, a replay day) start the attempts again: after 3 failed attempts in a row
    // the helper used to stay idle for good, because the counter was reset only when a range was already in effect.
    int& LastWantedFrom = sc.GetPersistentInt(10);
    int& LastWantedTo   = sc.GetPersistentInt(11);
    if (WantedFrom != LastWantedFrom || WantedTo != LastWantedTo)
    {
        LastWantedFrom = WantedFrom;
        LastWantedTo   = WantedTo;
        Reasserts = 0;
    }

    bool InEffect = (sc.LoadChartDataByDateRange == 1 && sc.ChartDataStartDate == WantedFrom && sc.ChartDataEndDate == WantedTo);

    if (InEffect)
    {
        Reasserts = 0;
        return;
    }

    // The change takes effect after this function returns (the chart reloads). A reload may bring back
    // the old range, so at most 3 attempts in a row to avoid a reload loop.
    if (Reasserts >= 3)
        return;
    Reasserts++;

    sc.LoadChartDataByDateRange = 1;
    sc.ChartDataStartDate = WantedFrom;
    sc.ChartDataEndDate   = WantedTo;
}
