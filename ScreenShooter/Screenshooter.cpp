#include "sierrachart.h"
#include <windows.h>
#include <shellapi.h> // Niezbędne dla ShellExecuteA
#include <cstdio>
#include <shobjidl.h> // Niezbędne dla nowoczesnego IFileOpenDialog

// Linkowanie bibliotek systemowych dla Visual Studio 2022 i Sierra Chart Build 2891
#pragma comment(lib, "Shell32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "Ole32.lib")

SCDLLName("Screenshooter")

// --- STAŁE KOMUNIKACJI MIĘDZYPROCESOWEJ (IPC) ---
const char* SHARED_MEM_NAME = "Local\\TN_Transmitter_Shared_Path_2026";
const char* NOTE_PATH_MEM_NAME = "Local\\TN_Transmitter_Active_Note_Path_2026";
// Eventy (SHARED_EVENT_NAME i NOTE_EVENT_NAME) zostały usunięte zgodnie z modelem KISS.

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

void CloseToolValuesIfOpen(DWORD threadID) {
    if (threadID != 0) {
        // Skanujemy okna tylko w obrębie konkretnego wątku tej instancji Sierry
        EnumThreadWindows(threadID, EnumSierraWindowsProc, 0);
    }
}


SCSFExport scsf_TN_Transmitter(SCStudyInterfaceRef sc)
{
// Definicja wejść (Inputs) - zachowane dla kompatybilności z menu SetDefaults
    SCInputRef PythonExe = sc.Input[0];
    SCInputRef EngineScript = sc.Input[1];
    SCInputRef DefaultSaveFolder = sc.Input[2];
    SCInputRef ResidentScript = sc.Input[3];
    SCInputRef ButtonSetFldID = sc.Input[4];
    SCInputRef ButtonShootID = sc.Input[5];
    SCInputRef ButtonNoteID = sc.Input[6];

  
  
  if (sc.SetDefaults)
    {
        sc.GraphName = "Screenshooter";
        sc.StudyDescription = "Professional TN-Style Screenshoter with Resident IPC Engine (Edit-Friendly)";
        sc.StudyVersion = 52;
        sc.AutoLoop = 0;
sc.UpdateAlways = 1; // PRZYWRÓCONO: Puls niezbędny do finalizacji zapisu PNG (V89 Fix)
        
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
    

// --- PERSISTENT RAM SYNC (V86 - Multi-Chart Safe) ---
    // Pobieramy prywatną kopię ścieżki dla tego konkretnego wykresu
    SCString& LastSeenPath = sc.GetPersistentSCString(1);
    if (LastSeenPath.GetLength() == 0) LastSeenPath = DefaultSaveFolder.GetString();

// --- PERSISTENT HANDLES (Złoty Standard V86) ---
    static HANDLE hGlobalMapPersistent = NULL; // Uchwyt dla Shared Path
    static HANDLE hNoteMapPersistent = NULL;   // Uchwyt dla Note Request (Etap 1)
    int& LastSync = sc.GetPersistentInt(99);

// --- STAGE 5 FIX: Heartbeat Gate (V89 Optimization) ---
    // Synchronizacja RAM raz na 1s LUB przy dowolnym zdarzeniu (SHOOT/NOTE/SET FLD)
    // UpdateAlways = 1 zapewnia puls dla PNG, a ta bramka chroni CPU przed narzutem.
    if (Event != 0 || sc.IsFullRecalculation || (GetTickCount() - LastSync) > 1000) {
        if (hGlobalMapPersistent == NULL) hGlobalMapPersistent = OpenFileMappingA(FILE_MAP_READ, FALSE, SHARED_MEM_NAME);

        if (hGlobalMapPersistent != NULL) {
            char* pBuf = (char*)MapViewOfFile(hGlobalMapPersistent, FILE_MAP_READ, 0, 0, MAX_PATH);
            if (pBuf) {
                SCString GlobalPathFromRAM = pBuf;
                // Aktualizujemy tylko jeśli ścieżka w RAM jest inna i poprawna
                if (GlobalPathFromRAM.GetLength() > 3 && GlobalPathFromRAM != LastSeenPath) {
                    LastSeenPath = GlobalPathFromRAM;
                    DefaultSaveFolder.SetString(LastSeenPath.GetChars());
                }
                UnmapViewOfFile(pBuf);
            }
        }
        LastSync = GetTickCount(); // Resetujemy licznik po synchronizacji
    }
   

	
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
                            
  
  // Aktualizacja Globalnej Pamięci RAM (Zatrzask V88 - Gold Standard)
                            // Najpierw bezpiecznie zamykamy stary uchwyt, jeśli istniał
                            if (hGlobalMapPersistent != NULL) {
                                CloseHandle(hGlobalMapPersistent);
                                hGlobalMapPersistent = NULL;
                            }

                            // Tworzymy nową mapę i przypisujemy do statycznego uchwytu hGlobalMapPersistent
hGlobalMapPersistent = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, MAX_PATH, SHARED_MEM_NAME);
                            if (hGlobalMapPersistent) {
                                char* pBuf = (char*)MapViewOfFile(hGlobalMapPersistent, FILE_MAP_ALL_ACCESS, 0, 0, MAX_PATH);
                                if (pBuf) {
                                    memset(pBuf, 0, MAX_PATH); 
                                    // STAGE 3: Weryfikacja poprawności przed kopiowaniem do RAM
                                    if (finalPath.GetLength() > 3 && finalPath.GetLength() < MAX_PATH) {
                                        memcpy(pBuf, finalPath.GetChars(), finalPath.GetLength()); 
                                    }
                                    UnmapViewOfFile(pBuf);
                                }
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

// --- EVENT 30: NOTE (RESIDENT RAM TRIGGER - Etap 1) ---
    if (Event == ButtonNoteID.GetInt())
    {
        // Generujemy ścieżkę tylko w momencie kliknięcia (Etap 2 Optimization)
        SCString DynamicNotePath;
        DynamicNotePath.Format("%scurrent_note.txt", DefaultSaveFolder.GetString());

        // 1. Inicjalizacja trwałego uchwytu (jeśli nie istnieje)
        if (hNoteMapPersistent == NULL) {
            hNoteMapPersistent = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, MAX_PATH, NOTE_PATH_MEM_NAME);
        }

if (hNoteMapPersistent) {
            char* pBuf = (char*)MapViewOfFile(hNoteMapPersistent, FILE_MAP_ALL_ACCESS, 0, 0, MAX_PATH);
            if (pBuf) {
                // ETAP 3: Atomic Memory Clean - Gwarancja czystej ścieżki CP1250
                memset(pBuf, 0, MAX_PATH); 
                // Zapisujemy dokładnie tyle bajtów, ile ma ścieżka (bezpieczeństwo 64-bit)
                memcpy(pBuf, DynamicNotePath.GetChars(), DynamicNotePath.GetLength());
                
                UnmapViewOfFile(pBuf);
            }
        }


        sc.SetCustomStudyControlBarButtonEnable(ButtonNoteID.GetInt(), 0);
        sc.MenuEventID = 0;
    }

if (Event == ButtonShootID.GetInt())
{
    int MenuIndex = sc.CurrentlySelectedDrawingTool; 
    
    // Pobieramy uchwyt okna głównego dynamicznie (jest to operacja bardzo szybka)
    HWND hRoot = ::GetAncestor((HWND)sc.ChartWindowHandle, GA_ROOT);

    if (hRoot != NULL) 
    {
        // A. Natural Toggle Celownika (Izolowany Cache per Wykres)
        if (MenuIndex == 2) 
        {
            // Używamy slotu 13 dla CachedCrossID, aby każdy wykres pamiętał własne ID menu
            int& CachedCrossID = sc.GetPersistentInt(13);

            if (CachedCrossID <= 0) // Jeśli cache jest pusty (pierwszy strzał na tym wykresie)
            {
                CachedCrossID = FindSierraMenuCommandID(hRoot, "Tools", "Crosshair");
            }
            
            if (CachedCrossID > 0) ::PostMessageA(hRoot, WM_COMMAND, CachedCrossID, 0); 
        }

        // B. V84 HWND Hunt (Zoptymalizowany pod ID wątku instancji)
        int& CachedThreadID = sc.GetPersistentInt(14);
        if (CachedThreadID == 0) {
            CachedThreadID = (int)GetWindowThreadProcessId(hRoot, NULL);
        }
        CloseToolValuesIfOpen((DWORD)CachedThreadID);
    }


    // --- Reszta logiki (Generowanie ścieżek, zapis PNG/TXT, ShellExecute) pozostaje BEZ ZMIAN ---
    SCDateTime Now = sc.CurrentSystemDateTime;
    SCString FileName;
    FileName.Format("RAW_%s_%02d%02d%02d_%03d", 
        sc.Symbol.GetChars(), Now.GetHour(), Now.GetMinute(), Now.GetSecond(), Now.GetMillisecond());
    
// Pobieramy ścieżkę bezpośrednio z Inputu, aby mieć 100% pewności co do folderu
    SCString ActivePath = DefaultSaveFolder.GetString();
    
    // PRZYWRÓCENIE DEKLARACJI:
    SCString FullPngPath;
    SCString FullTxtPath;

    FullPngPath.Format("%s%s.png", ActivePath.GetChars(), FileName.GetChars());
    FullTxtPath.Format("%s%s.txt", ActivePath.GetChars(), FileName.GetChars());

    sc.SaveChartImageToFileExtended(sc.ChartNumber, FullPngPath, 0, 0, 100);

    char windowTitle[512];
    GetWindowTextA((HWND)sc.ChartWindowHandle, windowTitle, 512);

// STAGE 4: Low-Level I/O (Lekki Sidecar TXT)
    // Zastąpienie ciężkiego std::ofstream szybką i pewną funkcją systemową
    FILE* pFile = nullptr;
    if (fopen_s(&pFile, FullTxtPath.GetChars(), "w") == 0 && pFile != nullptr) 
    {
        fprintf(pFile, "%s\n", sc.Symbol.GetChars());
        fprintf(pFile, "%s\n", sc.GetChartName(sc.ChartNumber).GetChars());
        fprintf(pFile, "%s\n", windowTitle);
        
        fclose(pFile); // Gwarancja natychmiastowego zwolnienia pliku dla engine.py
    }

// [KISS]: Rezygnacja z hSignalEvent oraz ShellExecuteA. 
    // Python jako Resident Polling sam wykryje plik .txt na dysku.

    sc.SetCustomStudyControlBarButtonEnable(ButtonShootID.GetInt(), 0);
    sc.MenuEventID = 0;
}
}
