#include "sierrachart.h"
#include <windows.h>
#include <shellapi.h> // Niezbędne dla ShellExecuteA
#include <fstream>
#include <shobjidl.h> // Niezbędne dla nowoczesnego IFileOpenDialog

// Linkowanie bibliotek systemowych dla Visual Studio 2022 i Sierra Chart Build 2891
#pragma comment(lib, "Shell32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "Ole32.lib")

SCDLLName("Screenshooter")

// --- STAŁE KOMUNIKACJI MIĘDZYPROCESOWEJ (IPC) ---
const char* SHARED_MEM_NAME = "Local\\TN_Transmitter_Shared_Path_2026";
const char* SHARED_EVENT_NAME = "Local\\TN_Transmitter_File_Ready_2026";
const char* NOTE_PATH_MEM_NAME = "Local\\TN_Transmitter_Active_Note_Path_2026";
const char* NOTE_EVENT_NAME = "Local\\TN_Transmitter_Note_Request_2026";

// --- DYNAMICZNE WYSZUKIWANIE ID MENU (Z DiNapoliABC.cpp) ---
int FindSierraMenuCommandID(HWND hRoot, const char* menuName, const char* itemName) {
    HMENU hMenu = GetMenu(hRoot);
    if (!hMenu) return -1;
    int menuCount = GetMenuItemCount(hMenu);
    for (int i = 0; i < menuCount; i++) {
        char buf[128];
        GetMenuStringA(hMenu, i, buf, 128, MF_BYPOSITION);
        if (strstr(buf, menuName)) {
            HMENU hSub = GetSubMenu(hMenu, i);
            if (!hSub) continue;
            int subCount = GetMenuItemCount(hSub);
            for (int j = 0; j < subCount; j++) {
                GetMenuStringA(hSub, j, buf, 128, MF_BYPOSITION);
                if (strstr(buf, itemName)) return GetMenuItemID(hSub, j);
            }
        }
    }
    return -1;
}


// --- V84: OPTIMIZED HWND HUNT (THREAD-SPECIFIC SCAN) ---

// Funkcja pomocnicza (Callback) - skanuje tylko okna należące do wątku Sierry
BOOL CALLBACK EnumSierraWindowsProc(HWND hWnd, LPARAM lParam) {
    if (IsWindowVisible(hWnd)) {
        char title[256];
        if (GetWindowTextA(hWnd, title, sizeof(title)) > 0) {
            if (strstr(title, "Values For Tools")) {
                ::PostMessageA(hWnd, WM_CLOSE, 0, 0);
                return FALSE; // Znaleziono i zamknięto, można przerwać skanowanie
            }
        }
    }
    return TRUE;
}

void CloseToolValuesIfOpen(HWND hSierraRoot) {
    static DWORD CachedThreadID = 0; // Cache dla ID wątku
    if (CachedThreadID == 0) {
        CachedThreadID = GetWindowThreadProcessId(hSierraRoot, NULL);
    }
    
    if (CachedThreadID != 0) {
        // Używamy zbuforowanego ID wątku, oszczędzając wywołanie systemowe
        EnumThreadWindows(CachedThreadID, EnumSierraWindowsProc, 0);
    }
}


SCSFExport scsf_TN_Transmitter(SCStudyInterfaceRef sc)
{
    // Definicja wejść (Inputs)
    SCInputRef PythonExe = sc.Input[0];
    SCInputRef EngineScript = sc.Input[1];
    SCInputRef DefaultSaveFolder = sc.Input[2];
    SCInputRef ResidentScript = sc.Input[3];
SCInputRef ButtonSetFldID = sc.Input[4]; // Teraz Input 4 to SET FLD
    SCInputRef ButtonShootID = sc.Input[5];  // Teraz Input 5 to SHOOT
    SCInputRef ButtonNoteID = sc.Input[6];   // Note pozostaje jako 6

  
  
  if (sc.SetDefaults)
    {
        sc.GraphName = "Screenshooter";
        sc.StudyDescription = "Professional TN-Style Screenshoter with Resident IPC Engine (Edit-Friendly)";
        sc.StudyVersion = 52;
        sc.AutoLoop = 0;
        sc.UpdateAlways = 1;
        
        // --- KLUCZOWY STATUS STEALTH ---
        sc.HideStudy = 1; // Wymusza ukrycie wskaźnika w interfejsie (V52 Standard)

        // KONFIGURACJA PÓL WEJŚCIOWYCH (NAZWY I DOMYŚLNE WARTOŚCI)
        PythonExe.Name = "Path to python.exe";
        PythonExe.SetString("C:\\Users\\Dzik\\AppData\\Local\\Programs\\Python\\Python313\\python.exe");

        EngineScript.Name = "Path to engine.py";
        EngineScript.SetString("C:\\SierraChart\\TN_Engine\\engine.py");

        DefaultSaveFolder.Name = "Default Screenshot Path";
        DefaultSaveFolder.SetString("C:\\SierraChart\\Screenshots\\");

        ResidentScript.Name = "Path to note_shot_RESIDENT.py";
        ResidentScript.SetString("C:\\SierraChart\\TN_Engine\\note_shot_RESIDENT.py");

        ButtonSetFldID.Name = "Control Bar Button ID (SET FLD)";
        ButtonSetFldID.SetInt(28); 

        ButtonShootID.Name = "Control Bar Button ID (SHOOT)";
        ButtonShootID.SetInt(29); 

        ButtonNoteID.Name = "Control Bar Button ID (NOTE)";
        ButtonNoteID.SetInt(30); 

        return;
    }
  
  


   // Dynamiczne etykiety przycisków na Control Barze (zawsze aktywne)
    sc.SetCustomStudyControlBarButtonText(ButtonShootID.GetInt(), "SHOOT");
    sc.SetCustomStudyControlBarButtonText(ButtonSetFldID.GetInt(), "SET FLD");
   

sc.SetCustomStudyControlBarButtonText(ButtonNoteID.GetInt(), "NOTE");

    // PRZYWRÓCENIE DEKLARACJI (V81.1 Fix)
    int Event = sc.MenuEventID;
    
	// --- PERSISTENT RAM SYNC (V85 - Idle Optimized) ---
    static SCString CurrentPath; // Statyczna, by pamiętać ścieżkę między tikami
    if (CurrentPath.GetLength() == 0) CurrentPath = DefaultSaveFolder.GetString();
	
    // Używamy zmiennych statycznych, aby uchwyt (Handle) NIE ginął między tickami
    static HANDLE hGlobalMapPersistent = NULL;
    int& LastSync = sc.GetPersistentInt(99);

    // Inicjalizacja uchwytu (raz na sesję wykresu)
    if (hGlobalMapPersistent == NULL) {
        hGlobalMapPersistent = OpenFileMappingA(FILE_MAP_READ, FALSE, SHARED_MEM_NAME);
    }

   
   // Synchronizacja (Throttling 1000ms) - Zoptymalizowana struktura logiczna
    if (Event != 0 || (GetTickCount() - LastSync) > 1000) {
        LastSync = GetTickCount();
        
        if (hGlobalMapPersistent == NULL) {
            hGlobalMapPersistent = OpenFileMappingA(FILE_MAP_READ, FALSE, SHARED_MEM_NAME);
        }

        if (hGlobalMapPersistent != NULL) { // Wykonaj MapView tylko jeśli uchwyt jest pewny
            char* pBuf = (char*)MapViewOfFile(hGlobalMapPersistent, FILE_MAP_READ, 0, 0, MAX_PATH);
            if (pBuf) {
                if (strlen(pBuf) > 3) {
                    SCString GlobalPath = pBuf;
                    if (GlobalPath != CurrentPath) {
                        CurrentPath = GlobalPath;
                        DefaultSaveFolder.SetString(CurrentPath.GetChars());
                    }
                    else {
                        // Jeśli RAM się nie zmienił, upewnij się, że CurrentPath 
                        // jest zsynchronizowany z tym, co widnieje w Input (na wypadek ręcznej zmiany)
                        CurrentPath = DefaultSaveFolder.GetString();
                    }
					                }
                UnmapViewOfFile(pBuf);
            }
        }
    }
   

    SCString DynamicNotePath;
    DynamicNotePath.Format("%scurrent_note.txt", CurrentPath.GetChars());
	
    // --- EVENT 28: SET FOLDER (MODERN UI + GLOBAL SYNC) ---
  if (Event == ButtonSetFldID.GetInt())
    {
        HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        if (SUCCEEDED(hr)) {
            IFileOpenDialog *pFileOpen;
            if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, NULL, CLSCTX_ALL, IID_IFileOpenDialog, reinterpret_cast<void**>(&pFileOpen)))) {
                DWORD dwOptions;
                pFileOpen->GetOptions(&dwOptions);
                pFileOpen->SetOptions(dwOptions | FOS_PICKFOLDERS);
                if (SUCCEEDED(pFileOpen->Show((HWND)sc.ChartWindowHandle))) {
                    IShellItem *pItem;
                    if (SUCCEEDED(pFileOpen->GetResult(&pItem))) {
                        PWSTR pszFilePath;
                        if (SUCCEEDED(pItem->GetDisplayName(SIGDN_FILESYSPATH, &pszFilePath))) {
                            char path[MAX_PATH];
                            WideCharToMultiByte(CP_ACP, 0, pszFilePath, -1, path, MAX_PATH, NULL, NULL);
                            SCString finalPath = path;
                            if (finalPath.GetChars()[finalPath.GetLength()-1] != '\\') finalPath += "\\";
                            
                            // Aktualizacja Globalnej Pamięci RAM
                            HANDLE hNewMap = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, MAX_PATH, SHARED_MEM_NAME);
                            if (hNewMap) {
                                char* pBuf = (char*)MapViewOfFile(hNewMap, FILE_MAP_ALL_ACCESS, 0, 0, MAX_PATH);
                                if (pBuf) {
                                    memcpy(pBuf, finalPath.GetChars(), MAX_PATH);
                                    UnmapViewOfFile(pBuf);
                                }
                                // NIE zamykamy hNewMap natychmiast - pozwalamy mu żyć w systemie
                                // System Windows sam go posprząta, gdy zamkniesz Sierrę.
                            }
                            DefaultSaveFolder.SetString(finalPath.GetChars());
							
                            CoTaskMemFree(pszFilePath);
                        }
                        pItem->Release();
                    }
                }
                pFileOpen->Release();
            }
            CoUninitialize();
        }
       sc.SetCustomStudyControlBarButtonEnable(ButtonSetFldID.GetInt(), 0);
        sc.MenuEventID = 0; 
    }

    // --- EVENT 30: NOTE (RESIDENT IPC SIGNALING) ---
    if (Event == ButtonNoteID.GetInt())
    {
        // Przekazanie precyzyjnej ścieżki do Rezydenta przez RAM
        HANDLE hMapNote = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, MAX_PATH, NOTE_PATH_MEM_NAME);
        if (hMapNote) {
            char* pBuf = (char*)MapViewOfFile(hMapNote, FILE_MAP_ALL_ACCESS, 0, 0, MAX_PATH);
            if (pBuf) {
                memcpy(pBuf, DynamicNotePath.GetChars(), MAX_PATH);
                UnmapViewOfFile(pBuf);
            }
            CloseHandle(hMapNote);
        }

        // Sygnał wybudzenia dla Pythona
        HANDLE hNoteEvent = OpenEventA(EVENT_MODIFY_STATE, FALSE, NOTE_EVENT_NAME);
        if (hNoteEvent) {
            SetEvent(hNoteEvent);
            CloseHandle(hNoteEvent);
        }
        else {
            // Fail-safe: Uruchomienie skryptu rezydentnego
            SCString Args;
            Args.Format("\"%s\" \"%s\"", ResidentScript.GetString(), DynamicNotePath.GetChars());
            ShellExecuteA(NULL, "open", PythonExe.GetString(), Args.GetChars(), NULL, SW_HIDE);
        }
        sc.SetCustomStudyControlBarButtonEnable(ButtonNoteID.GetInt(), 0);
        sc.MenuEventID = 0;
    }


// --- EVENT 29: SHOOT (V84 Gold - HWND Hunt & Crosshair Toggle) ---
if (Event == ButtonShootID.GetInt())
{
    int MenuIndex = sc.CurrentlySelectedDrawingTool; 
    static HWND hCachedRoot = NULL; // Cache dla głównego uchwytu okna
    if (hCachedRoot == NULL) {
        hCachedRoot = ::GetAncestor((HWND)sc.ChartWindowHandle, GA_ROOT);
    }
    HWND hRoot = hCachedRoot;

    HANDLE hSignalEvent = CreateEventA(NULL, TRUE, FALSE, SHARED_EVENT_NAME);
    if (hSignalEvent != NULL) ResetEvent(hSignalEvent);

    if (hRoot != NULL) 
    {
       // A. Natural Toggle Celownika (Zoptymalizowany Cache V54)
        if (MenuIndex == 2) 
        {
            // Statyczna zmienna przechowuje ID między wywołaniami funkcji
            static int CachedCrossID = -1; 

            // Szukamy ID w menu tylko przy pierwszym strzale w danej sesji
            if (CachedCrossID == -1) 
            {
                CachedCrossID = FindSierraMenuCommandID(hRoot, "Tools", "Crosshair");
            }
            
            if (CachedCrossID > 0) ::PostMessageA(hRoot, WM_COMMAND, CachedCrossID, 0); 
        }
        // B. V83 HWND Hunt (Zastępuje zawodne GetMenuState)
        CloseToolValuesIfOpen(hRoot);
    }

    // --- Reszta logiki (Generowanie ścieżek, zapis PNG/TXT, ShellExecute) pozostaje BEZ ZMIAN ---
    SCDateTime Now = sc.CurrentSystemDateTime;
    SCString FileName;
    FileName.Format("RAW_%s_%02d%02d%02d_%03d", 
        sc.Symbol.GetChars(), Now.GetHour(), Now.GetMinute(), Now.GetSecond(), Now.GetMillisecond());
    
    SCString FullPngPath;
    FullPngPath.Format("%s%s.png", CurrentPath.GetChars(), FileName.GetChars());
    SCString FullTxtPath;
    FullTxtPath.Format("%s%s.txt", CurrentPath.GetChars(), FileName.GetChars());

    sc.SaveChartImageToFileExtended(sc.ChartNumber, FullPngPath, 0, 0, 100);

    char windowTitle[512];
    GetWindowTextA((HWND)sc.ChartWindowHandle, windowTitle, 512);

    std::ofstream sidecar(FullTxtPath.GetChars());
    if (sidecar.is_open()) {
        sidecar << sc.Symbol.GetChars() << "\n";                       
        sidecar << sc.GetChartName(sc.ChartNumber).GetChars() << "\n"; 
        sidecar << windowTitle << "\n";                                
        sidecar.close(); 
    }

    if (hSignalEvent != NULL) {
        SetEvent(hSignalEvent);
        CloseHandle(hSignalEvent);
    }

    SCString Params;
    Params.Format("\"%s\" \"%s\"", EngineScript.GetString(), FullPngPath.GetChars());
    ShellExecuteA(NULL, "open", PythonExe.GetString(), Params.GetChars(), NULL, SW_HIDE);

    sc.SetCustomStudyControlBarButtonEnable(ButtonShootID.GetInt(), 0);
    sc.MenuEventID = 0;
}
}
