import tkinter as tk
import ctypes
import time
import os
import threading
import sys
import msvcrt
import re
import win32event  # Wymaga pip install pywin32

# --- SINGLETON CHECK (Etap 1: Fortyfikacja) ---
# Tworzymy plik blokady w folderze TEMP użytkownika, aby uniknąć problemów z uprawnieniami.
lock_file_path = os.path.join(os.environ.get('TEMP', ''), "dzik_note_shot_resident.lock")
lock_file = open(lock_file_path, "w")

try:
    # LK_NBLCK próbuje zablokować plik natychmiast. Jeśli się nie uda (IOError),
    # oznacza to, że inna instancja już go trzyma.
    msvcrt.locking(lock_file.fileno(), msvcrt.LK_NBLCK, 1)
except IOError:
    # Druga instancja wykryta – kończymy proces cicho i błyskawicznie.
    sys.exit(0)

# --- KONFIGURACJA UI (Zgodna z V11) ---
BG_COLOR, ACCENT_COLOR, TEXT_COLOR = "#F0F0F0", "#808A9B", "#444444"
WIN_W, WIN_H = 280, 155
SCREEN_W, SCREEN_H = 1920, 1080  #
POS_X, POS_Y = (SCREEN_W - WIN_W) // 2, (SCREEN_H - WIN_H) // 2


# --- KONFIGURACJA IPC (Model KISS - Polling RAM) ---
NOTE_PATH_MEM_NAME = "Local\\TN_Transmitter_Active_Note_Path_2026"
active_note_path = ""  # Pamięć podręczna na ścieżkę (Złoty Standard V88)


def trigger_shoot():
    u32 = ctypes.windll.user32
    for k in [0x12, 0x53]: u32.keybd_event(k, 0, 0, 0)  # Alt + S
    for k in [0x53, 0x12]: u32.keybd_event(k, 0, 2, 0)


def save_and_hide(event=None):
    """Etap 3: Red Alert UI & Atomic Error Handling"""
    global active_note_path
    try:
        # Pobieramy surowy tekst
        txt_raw = entry.get().strip()[:15]
        # ETAP 5: Sanitizacja - zostawiamy tylko litery, cyfry i podkreślniki
        txt = re.sub(r'[^a-zA-Z0-9_]', '', txt_raw)

        if txt and active_note_path:
            with open(active_note_path, "w", encoding="utf-8") as f:
                f.write(txt)
                f.flush()
                os.fsync(f.fileno())

            # --- SCENARIUSZ SUKCESU ---
            active_note_path = ""
            entry.delete(0, tk.END)
            root.withdraw()
            time.sleep(0.1)
            trigger_shoot()
        else:
            # Pusta notatka - po prostu uciekamy bez strzału
            active_note_path = ""
            entry.delete(0, tk.END)
            root.withdraw()

    except Exception as e:
        # --- ETAP 3: SCENARIUSZ BŁĘDU (RED ALERT) ---
        print(f"!!! KRYTYCZNY BŁĄD ZAPISU NOTATKI: {e}")

        # Wizualna sygnalizacja błędu (Dark Red Implementation)
        main_frame.config(bg="#8B0000")
        entry_container.config(bg="#8B0000")
        entry.config(bg="#8B0000", fg="white")

        # Wyświetlenie komunikatu błędu bezpośrednio w polu wpisywania
        entry.delete(0, tk.END)
        entry.insert(0, "SAVE ERROR")

        # Wstrzymanie (1.5s) i reset UI (bez wywoływania trigger_shoot)
        root.after(1500, reset_ui_after_error)


def reset_ui_after_error():
    """Przywraca oryginalną kolorystykę i chowa okno (bez strzału)"""
    main_frame.config(bg=BG_COLOR)
    entry_container.config(bg=ACCENT_COLOR)
    entry.config(bg="white", fg=TEXT_COLOR)
    entry.delete(0, tk.END)
    root.withdraw()


def listen_for_sierra():
    """Etap 2: Persistent Mapping & Re-connection Logic (Złoty Standard V89)"""
    k32 = ctypes.windll.kernel32
    k32.OpenFileMappingA.restype = ctypes.c_void_p
    k32.MapViewOfFile.restype = ctypes.c_void_p

    pBuf = None
    hMap = None

    print(f"--> Resident Listener: Persistent Polling RAM ({NOTE_PATH_MEM_NAME})")

    while True:
        # 1. LOGIKA SAMOLECZENIA: Jeśli nie mamy aktywnego bufora, próbujemy go otworzyć
        if not pBuf:
            # Otwieramy z flagą 0x0006 (Read/Write)
            hMap = k32.OpenFileMappingA(0x0002 | 0x0004, False, NOTE_PATH_MEM_NAME.encode())
            if hMap:
                pBuf = k32.MapViewOfFile(hMap, 0x0002 | 0x0004, 0, 0, 260)
                if pBuf:
                    print("--> [RAM BRIDGE] Połączono pomyślnie z buforem Sierry.")
                else:
                    k32.CloseHandle(hMap)
                    hMap = None

        # 2. ULTRA-SZYBKI ODCZYT (Zero System Overhead)
        if pBuf:
            try:
                # Czytamy surowe dane bezpośrednio spod stałego adresu
                raw_data = ctypes.string_at(pBuf, 260).strip(b'\x00')
                if raw_data:
                    global active_note_path
                    # Dekodujemy polskie znaki i przechwytujemy ścieżkę do lokalnego schowka
                    active_note_path = raw_data.decode('cp1250').strip('\x00')

                    # Zerujemy flagę w RAM, aby okno nie otwierało się w pętli
                    ctypes.memset(pBuf, 0, 260)
                    # Wywołujemy okno
                    root.after(0, show_window)

            except Exception:
                # Jeśli Sierra zostanie zamknięta, pBuf przestanie być ważny
                k32.UnmapViewOfFile(pBuf)
                k32.CloseHandle(hMap)
                pBuf = hMap = None
                print("--> [RAM BRIDGE] Utracono połączenie z buforem. Szukanie mostu...")

        time.sleep(0.1)


def show_window():
    root.deiconify()
    root.focus_force()
    entry.focus_set()
    root.after(10, lambda: entry.focus_force())


# --- BUDOWA GUI ---
root = tk.Tk()
root.withdraw()  # Startujemy w ukryciu
root.overrideredirect(True)
root.attributes("-topmost", True)
root.configure(bg=BG_COLOR)
root.geometry(f"{WIN_W}x{WIN_H}+{POS_X}+{POS_Y}")

main_frame = tk.Frame(root, bg=BG_COLOR, highlightbackground=ACCENT_COLOR, highlightthickness=1)
main_frame.pack(fill="both", expand=True)
tk.Frame(main_frame, bg=ACCENT_COLOR, height=3).pack(fill="x")
tk.Label(main_frame, text="S C R E E N S H O T   I D", font=("Arial", 9), bg=BG_COLOR, fg=TEXT_COLOR).pack(pady=(25, 0))
entry_container = tk.Frame(main_frame, bg=ACCENT_COLOR, padx=1, pady=2)
entry_container.pack(pady=10)
entry = tk.Entry(entry_container, font=("Arial", 14, "bold"), justify="center", width=16, relief="flat", bg="white",
                 insertbackground=ACCENT_COLOR)
entry.pack()
tk.Label(main_frame, text="ENTER TO SHOOT    •    ESC TO CANCEL", font=("Arial", 7), bg=BG_COLOR, fg=ACCENT_COLOR).pack(
    side="bottom", pady=15)

entry.bind("<Return>", save_and_hide)
root.bind("<Escape>", lambda e: root.withdraw())

# Start wątku nasłuchującego
threading.Thread(target=listen_for_sierra, daemon=True).start()

root.mainloop()
