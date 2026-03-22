#include "sierrachart.h"
#include <windows.h>
#include <shellapi.h>
#include <fstream>
#include <commdlg.h>

#pragma comment(lib, "Shell32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "user32.lib")

SCDLLName("TN_Transmitter_V33_Clean")

SCSFExport scsf_TN_Transmitter(SCStudyInterfaceRef sc)
{
    SCInputRef PythonExe = sc.Input[0];
    SCInputRef ScriptPath = sc.Input[1];
    SCInputRef SaveFolder = sc.Input[2];

    if (sc.SetDefaults)
    {
        sc.GraphName = "TN Transmitter (V33 Clean Stream)";
        sc.AutoLoop = 0;
        sc.UpdateAlways = 1;

        PythonExe.SetString("C:\\Users\\Dzik\\AppData\\Local\\Programs\\Python\\Python313\\python.exe");
        ScriptPath.SetString("C:\\SierraChart\\TN_Engine\\engine.py");
        SaveFolder.SetString("C:\\SierraChart\\Screenshots\\");

        sc.Input[3].SetCustomInputIndex(3); 
        sc.Input[4].SetCustomInputIndex(4); 
        return;
    }

    sc.SetCustomStudyControlBarButtonText(3, "SHOOT");
    sc.SetCustomStudyControlBarButtonText(4, "SET FLD");

    int Event = sc.MenuEventID;
    sc.MenuEventID = 0;

    // --- LOGIKA 1: WYBÓR FOLDERU (ZAMROŻONA) ---
    if (Event == 4)
    {
        char szFile[MAX_PATH] = "FOLDER_SELECT.txt";
        OPENFILENAMEA ofn;
        ZeroMemory(&ofn, sizeof(ofn));
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = (HWND)sc.ChartWindowHandle;
        ofn.lpstrFile = szFile;
        ofn.nMaxFile = sizeof(szFile);
        ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
        if (GetOpenFileNameA(&ofn)) {
            char* lastSlash = strrchr(szFile, '\\');
            if (lastSlash) *(lastSlash + 1) = '\0';
            SaveFolder.SetString(szFile);
        }
    }

    // --- LOGIKA 2: STRZAŁ ---
    if (Event == 3)
    {
        SCDateTime Now = sc.CurrentSystemDateTime;
        SCString FileName;
        FileName.Format("RAW_%s_%02d%02d%02d", sc.Symbol.GetChars(), Now.GetHour(), Now.GetMinute(), Now.GetSecond());
        
        SCString FullPngPath;
        FullPngPath.Format("%s%s.png", SaveFolder.GetString(), FileName.GetChars());
        SCString FullTxtPath;
        FullTxtPath.Format("%s%s.txt", SaveFolder.GetString(), FileName.GetChars());

        sc.SaveChartImageToFileExtended(sc.ChartNumber, FullPngPath, 0, 0, 100);

        // Pobieramy pelny tekst belki tytulowej
        char windowTitle[512];
        GetWindowTextA((HWND)sc.ChartWindowHandle, windowTitle, 512);

        // ZAPIS TYLKO NIEZBĘDNYCH 3 LINII
        std::ofstream sidecar(FullTxtPath.GetChars());
        if (sidecar.is_open()) {
            sidecar << sc.Symbol.GetChars() << "\n";                       // LINIA 1: Symbol
            sidecar << sc.GetChartName(sc.ChartNumber).GetChars() << "\n"; // LINIA 2: Chart Name (Interval)
            sidecar << windowTitle << "\n";                                // LINIA 3: Window Title (Full)
            sidecar.close();
        }

        SCString Params;
        Params.Format("\"%s\" \"%s\"", ScriptPath.GetString(), FullPngPath.GetChars());
        ShellExecuteA(NULL, "open", PythonExe.GetString(), Params.GetChars(), NULL, SW_HIDE);
    }
}
