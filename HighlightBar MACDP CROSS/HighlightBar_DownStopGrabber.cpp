#include "sierrachart.h"

// DLL name definition - key for remote compilation
SCDLLName("Stop Grabber DOWN")

/*==========================================================================*/
// On-chart red text (pattern of D1BarReplay / MACDP_MultiTF). The drawing number is kept in persistent 16.
// Code 0 = remove the text, 1 = MACDPredictor is switched off, 2 = MACDPredictor was not found on this chart.
static void ShowWarning(SCStudyInterfaceRef sc, int Code)
{
	int& Line = sc.GetPersistentInt(16);

	// The drawing may have vanished (chart reload): then the number is stale
	if (Line != 0 && sc.ChartDrawingExists(sc.ChartNumber, Line) == 0)
		Line = 0;

	if (Code == 0)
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
	Tool.BeginValue = 42.0f;                    // vertical position in % of the height (Stop Grabber UP uses 58)
	Tool.UseRelativeVerticalValues = 1;
	Tool.TextAlignment = DT_CENTER | DT_VCENTER;
	Tool.Color = RGB(255, 255, 255);
	Tool.FontBackColor = RGB(200, 0, 0);
	Tool.TransparentLabelBackground = 0;
	Tool.FontBold = 1;
	Tool.FontSize = 16;
	Tool.FontFace = sc.GetChartTextFontFaceName();
	if (Code == 1)
		Tool.Text = "Turn on MACDPredictor\n"
		            "Stop Grabber DOWN highlights nothing while MACDPredictor is switched off";
	else
		Tool.Text = "MACDPredictor not found on this chart\n"
		            "Add it, or select it in the input 'MACDP (manual)'. Stop Grabber DOWN highlights nothing";
	Tool.DrawUnderneathMainGraph = 0;

	if (Line != 0)
		Tool.LineNumber = Line;

	if (sc.UseTool(Tool) > 0)
		Line = Tool.LineNumber;
}

/*==========================================================================*/
SCSFExport scsf_DownStopGrabber(SCStudyInterfaceRef sc)
{
	// Reference to the subgraph - pattern taken from scsf_InsideBar
	SCSubgraphRef Subgraph_Highlight = sc.Subgraph[0];

	// STAGE 1: Default configuration (Stealth mode V5 - Fix)
	if (sc.SetDefaults)
	{
		sc.GraphName = "Stop Grabber DOWN";
		sc.GraphRegion = 0;
		sc.AutoLoop = 1;

		// --- UI OPTIMISATION FLAGS (STEALTH V7 - FINAL FIX) ---
		sc.UpdateAlways = 0; // CPU Guard: update only on a new tick

		// FIX: pass the required ChartNumber and StudyID parameters
		int32_t StudyID = sc.StudyGraphInstanceID;
		int32_t DisableValue = 0;
		sc.SetStudyAlwaysShowNameValueLabelsWhenEnabled(sc.ChartNumber, StudyID, DisableValue);

		sc.DisplayStudyName = 0; // Hides the study name on the chart
		sc.DisplayStudyInputValues = 0; // Hides the input values
		sc.GlobalDisplayStudySubgraphsNameAndValue = 0; // Hides subgraph values in the header

		// --- CONTROL BAR BUTTON ---
		sc.Input[0].Name = "Numer Przycisku";
		sc.Input[0].SetInt(71);

		// --- MACDPREDICTOR: MANUAL CHOICE (used only when the automatic detection finds nothing) ---
		sc.Input[1].Name = "MACDP (manual)";
		sc.Input[1].SetStudySubgraphValues(0, 0);

		// --- SUBGRAPH CONFIGURATION ---
		Subgraph_Highlight.Name = "Stop Grabber DOWN";
		Subgraph_Highlight.DrawStyle = DRAWSTYLE_COLOR_BAR;
		Subgraph_Highlight.PrimaryColor = RGB(255, 0, 0);
		Subgraph_Highlight.DrawZeros = false;

		// LABEL FIX: turn off names and values at the subgraph level
		Subgraph_Highlight.LineLabel = 0; // Clears "Name Label" and "Value Label"

		Subgraph_Highlight.IncludeInStudySummary = 0;
		Subgraph_Highlight.IncludeInSpreadsheet = 0;
		Subgraph_Highlight.DisplayNameValueInDataLine = 0;
		Subgraph_Highlight.DisplayNameValueInWindowsFlags = 0;

		return;
	}

	// --- CLEANUP: remove the on-chart text when the study is removed ---
	if (sc.LastCallToFunction)
	{
		ShowWarning(sc, 0);
		return;
	}

	// Hidden study: only the event bar (click / F6) and the last bar (latch) must run
	if (sc.HideStudy && sc.Index != sc.UpdateStartIndex && sc.Index != sc.ArraySize - 1)
		return;

	// --- CONTROL BAR BUTTON: MASTER STATE ---
	// Stays above the HideStudy return below: a hidden study must still see the click.
	int Btn = sc.Input[0].GetInt();
	int& MasterState = sc.GetPersistentInt(10);   // 1 visible, 0 hidden = single source of truth
	int& Initialized = sc.GetPersistentInt(11);
	int& LastHideStudy = sc.GetPersistentInt(12);

	if (Initialized == 0)
	{
		MasterState = !sc.HideStudy;
		LastHideStudy = sc.HideStudy;
		Initialized = 1;
	}

	// Change state once per pass, never per bar
	if (sc.Index == sc.UpdateStartIndex)
	{
		if (sc.MenuEventID == Btn)                 // button click (MenuEventID is NOT zeroed)
		{
			MasterState = !MasterState;
			if (MasterState == 1) sc.FlagFullRecalculate = 1;
		}
		else if (sc.HideStudy != LastHideStudy)    // Hide Study changed in the settings (F6)
		{
			MasterState = !sc.HideStudy;
			if (MasterState == 1) sc.FlagFullRecalculate = 1;
		}
	}

	// Latch and UI update, once per pass
	if (sc.Index == sc.ArraySize - 1)
	{
		sc.HideStudy = !MasterState;
		LastHideStudy = sc.HideStudy;

		sc.SetCustomStudyControlBarButtonEnable(Btn, MasterState);
		sc.SetCustomStudyControlBarButtonText(Btn, "DN SG");

		// This study is hidden: no text about MACDPredictor
		if (sc.HideStudy)
			ShowWarning(sc, 0);
	}

	// If the study is hidden, stop executing the logic immediately
	if (sc.HideStudy)
		return;

	// --- MACDPREDICTOR LOOKUP (once per pass) ---
	// Persistent 13 = study ID, 14 = subgraph index, 15 = status (0 not found, 1 switched off, 2 ready),
	// 17 = status of the previous pass + 1 (0 = first pass), SCDateTime 1 = since when the study is not found.
	int& PredID = sc.GetPersistentInt(13);
	int& PredSub = sc.GetPersistentInt(14);
	int& PredStatus = sc.GetPersistentInt(15);
	int& LastStatusPlus1 = sc.GetPersistentInt(17);

	if (sc.Index == sc.UpdateStartIndex)
	{
		// 1. Automatic detection by the study name; 2. the manual input when the name is not found
		PredID = sc.GetStudyIDByName(sc.ChartNumber, "DiNapoli MACD Predictor", 0);
		PredSub = 0;
		if (PredID <= 0)
		{
			PredID = (int)sc.Input[1].GetStudyID();
			PredSub = (int)sc.Input[1].GetSubgraphIndex();
		}

		if (PredID <= 0)
			PredStatus = 0;
		else if (sc.GetChartStudyHideStudy(sc.ChartNumber, PredID) != 0)
			PredStatus = 1;
		else
			PredStatus = 2;

		// The status changed (found, lost, switched on or off): recalculate the whole chart once
		if (LastStatusPlus1 != 0 && LastStatusPlus1 - 1 != PredStatus)
			sc.FlagFullRecalculate = 1;
		LastStatusPlus1 = PredStatus + 1;
	}

	// --- ON-CHART TEXT (last bar, every pass; a loading chart gets 3 s before "not found" is shown) ---
	if (sc.Index == sc.ArraySize - 1)
	{
		SCDateTime& MissingSince = sc.GetPersistentSCDateTime(1);
		int WarnCode = 0;

		if (PredStatus == 1)
		{
			WarnCode = 1;
		}
		else if (PredStatus == 0)
		{
			if (MissingSince.GetAsDouble() == 0.0)
				MissingSince = sc.CurrentSystemDateTime;
			if ((sc.CurrentSystemDateTime.GetAsDouble() - MissingSince.GetAsDouble()) * 86400.0 >= 3.0)
				WarnCode = 2;
		}

		if (PredStatus != 0)
			MissingSince.Clear();

		ShowWarning(sc, WarnCode);
	}

	// STAGE 2 & 3: Surgical logic and rendering (Stop Grabber DOWN)
	// The line drawn under bar i is the predictor value of bar i-1 (GraphicalDisplacement = 1 in MACDPredictor).
	// Lit when the High of this bar goes above its own line (strictly) and the two nearest previous bars that do not
	// close exactly on their line both closed below it. The Open needs no test: a bar that opens on or below the line
	// must reach it with its High, a bar that opens above the line has its High above it already.
	// Walk back from bar i-1: the line drawn under bar k is PredArr[k-1]. A close below its line counts as one bar
	// below (two are needed), a close above its line ends the walk with no, a close exactly on the line is skipped.
	// Reaching the start of the chart before two bars were found = no.
	// Before the first predictor value the line is 0: Close < 0 never holds, so the walk ends with no and nothing is lit there.

	bool Lit = false;

	// Guard against stepping before index 0 when checking the previous bars (the Index Guard: two bars back are read)
	if (sc.Index > 1 && PredStatus == 2)
	{
		SCFloatArray PredArr;
		sc.GetStudyArrayUsingID((unsigned int)PredID, (unsigned int)PredSub, PredArr);

		if (sc.Index - 1 < PredArr.GetArraySize())
		{
			float Line = PredArr[sc.Index - 1];
			if (sc.High[sc.Index] > Line)
			{
				int BarsBelow = 0;
				for (int Back = sc.Index - 1; Back >= 1; Back--)
				{
					float BackLine = PredArr[Back - 1];
					if (sc.Close[Back] < BackLine)
					{
						BarsBelow++;
						if (BarsBelow == 2)
						{
							Lit = true;
							break;
						}
					}
					else if (sc.Close[Back] > BackLine)
					{
						break;
					}
					// exactly on the line: skip this bar and look one bar further back
				}
			}
		}
	}

	if (Lit)
	{
		// Turn the highlight on for the current bar
		Subgraph_Highlight[sc.Index] = 1.0f;
		Subgraph_Highlight.DataColor[sc.Index] = Subgraph_Highlight.PrimaryColor;
	}
	else
	{
		// Reset the state to keep the chart clean
		Subgraph_Highlight[sc.Index] = 0.0f;
	}
}
