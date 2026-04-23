import tkinter as tk
import ctypes
import time
import os
import threading
import win32event  # Wymaga pip install pywin32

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
    """Etap 3 FIX: Użycie przechwyconej ścieżki ze zmiennej globalnej"""
    global active_note_path
    try:
        txt = entry.get().strip()[:15]
        if txt and active_note_path:
            with open(active_note_path, "w", encoding="utf-8") as f:
                f.write(txt)
                # ZATRZASK BINARNY (Atomic Flush)
                f.flush()
                os.fsync(f.fileno())
            print(f"--> Notatka zapisana pomyślnie w: {active_note_path}")
        else:
            print("--> Pominięto zapis (pusta notatka lub brak ścieżki)")

    except Exception as e:
        print(f"!!! KRYTYCZNY BŁĄD ZAPISU NOTATKI: {e}")

    # Po zapisie (lub błędzie) czyścimy ścieżkę, by być gotowym na nowy sygnał
    active_note_path = ""
    entry.delete(0, tk.END)
    root.withdraw()
    time.sleep(0.1)
    trigger_shoot()

def listen_for_sierra():
    """Etap 2: Aktywny monitoring RAM (Analogicznie do engine.py)"""
    k32 = ctypes.windll.kernel32
    # 64-bit hardening (Złoty Standard V88)
    k32.OpenFileMappingA.restype = ctypes.c_void_p
    k32.MapViewOfFile.restype = ctypes.c_void_p

    print(f"--> Resident Listener: Polling RAM ({NOTE_PATH_MEM_NAME})")

    while True:
        try:
            # ETAP 2/3 FIX: Otwieramy z flagą 0x0006 (0x0002 | 0x0004), aby zezwolić na zapis flagi resetującej
            hMap = k32.OpenFileMappingA(0x0002 | 0x0004, False, NOTE_PATH_MEM_NAME.encode())
            if hMap:
                # Mapujemy widok (0x0002 | 0x0004), co teraz jest spójne z uprawnieniami uchwytu hMap
                pBuf = k32.MapViewOfFile(hMap, 0x0002 | 0x0004, 0, 0, 260)
                if pBuf:
                    # Kaganiec 260 bajtów - bezpieczeństwo przed Access Violation
                    raw_data = ctypes.string_at(pBuf, 260).strip(b'\x00')

                    if raw_data:
                        # ETAP 3 FIX: Przechwytujemy ścieżkę do zmiennej globalnej zanim ją wymażemy
                        global active_note_path
                        active_note_path = raw_data.decode('cp1250').strip('\x00')

                        # 1. Resetujemy flagę w RAM, aby nie zapętlić okna
                        ctypes.memset(pBuf, 0, 260)
                        # 2. Wywołujemy pokazanie okna
                        root.after(0, show_window)

                    k32.UnmapViewOfFile(pBuf)
                k32.CloseHandle(hMap)
        except Exception as e:
            # Ciche ignorowanie błędów RAM, aby nie blokować pętli
            pass

        # Interwał pollingu - 100ms (Optymalny balans między szybkością a CPU)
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
