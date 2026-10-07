import sys
import os
import time
import re
import ctypes  #
from PIL import Image, ImageDraw, ImageFont, ImageChops


# --- KONFIGURACJA IPC (Model KISS - Polling) ---
FILE_MAP_READ  = 0x0004
# Stałe sygnałowe (FILE_READY_EVENT) zostały usunięte.
# System opiera się na pollingu folderu i synchronizacji ścieżki przez RAM.

# ==============================================================================
# ZŁOTY STANDARD - KONFIGURACJA ZAMROŻONA (V52+)
# ==============================================================================

# --- KOLORY I ESTETYKA ---
COLOR_TN_GOLD = (224, 224, 224)
COLOR_WHITE = (255, 255, 255)
COLOR_BLACK = (0, 0, 0)
LOGO_FILENAME = "logotransparent3.png"
LOGO_OFFSET_X = -4  # Specyficzny offset dla logotransparent3

# --- GEOMETRIA PŁÓTNA ---
HEADER_H = 37
BOTTOM_PADDING = 15
LOGO_TARGET_H = 30

# --- TYPOGRAFIA (Arial 16/13) ---
FONT_MAIN_SIZE = 16
FONT_SMALL_SIZE = 13
TEXT_Y_MAIN = 6  # Pozycja Y dla tytułu (anchor "mt")
TEXT_Y_SUB = 35  # Pozycja Y dla sub-headera (anchor "mb")

# --- LOGIKA SYMBOLI I GIEŁD ---
CONTINUOUS_MARKERS = ['[C]', '[CB]', '[CV]', '[CBV]', '[CS]', '[C-FCCD]', '[C-FCSS]']
US_EXCHANGES = ['CME', 'CBOT', 'NYMEX', 'COMEX', 'ICE US', 'ICE EU', 'ICE', 'CFE', 'NASDAQ', 'CBOE', 'NYSE', 'AMEX']
CONTINUOUS_MAP = {
    "[C]": "-056",
    "[CB]": "-066",
    "[CV]": "-057",
    "[CBV]": "-067"
}

# --- SŁOWNIK NAZW INSTRUMENTÓW (odporna na zmiany SC) ---  # ← ZMIANA
INSTRUMENT_NAMES = {
    'ES': 'E-mini S&P 500',
    # Dodawaj kolejne instrumenty w tym miejscu w razie potrzeby
}

# Kod kontynuacyjny sortowany malejąco (dla poprawnego dopasowania)
CONTINUOUS_CODES = sorted(
    ['C', 'CB', 'CV', 'CBV', 'C-FCCD', 'CS', 'C-FCSS', 'C-FCSS-D', 'C-D', 'CB-D', 'CV-D', 'CBV-D', 'C-FCCD-D', 'CS-D'],
    key=len, reverse=True)

# --- SZTYWNA MAPA SEKWENCJI (Pancerny Skaner V17) ---
SEQUENCES = [
    ["12", "11", "10", "8", "6", "5", "7", "9", "4", "3", "2", "4A", "3A", "2A", "0", "01", "1"]
]
# Automatyczne generowanie sekwencji od 2 do 14 (np. 24, 23, 22, 21, 20) # ← ZMIANA
for i in range(2, 15):
    SEQUENCES.append([str(i * 10 + j) for j in range(4, -1, -1)])


# ==============================================================================

class MetadataParser:
    """Moduł odpowiedzialny za analizę danych tekstowych i obrazu RAW."""

    @staticmethod
    def parse_interval(header):
        # Dodanie brakujących interwałów wyższego rzędu
        if "Yearly" in header: return "Yearly"
        if "Quarterly" in header: return "Quarterly"
        if "Monthly" in header: return "Monthly"
        if "Daily" in header: return "Daily"
        if "Weekly" in header: return "Weekly"

        # Obsługa minut pozostaje bez zmian
        match = re.search(r'(\d+)\s*Min', header, re.IGNORECASE)
        return f"{match.group(1)} minute" if match else "Custom"

    @staticmethod
    def find_solid_frame(img):
        w, h = img.size
        # Detekcja osi ceny (pionowa)
        price_x = w - 1
        for x in range(w - 1, w - 500, -1):
            longest_run = 0
            current_run = 0
            for y in range(h):
                p = img.getpixel((x, y))
                if p[0] < 250 or p[1] < 250 or p[2] < 250:
                    current_run += 1
                    longest_run = max(longest_run, current_run)
                else:
                    current_run = 0
            if longest_run > 100:
                price_x = x
                break

        # Detekcja osi czasu (pozioma)
        time_y = h - 1
        for y in range(h - 1, h - 250, -1):
            longest_run = 0
            current_run = 0
            for x in range(w):
                p = img.getpixel((x, y))
                if p[0] < 250 or p[1] < 250 or p[2] < 250:
                    current_run += 1
                    longest_run = max(longest_run, current_run)
                else:
                    current_run = 0
            if longest_run > 100:
                time_y = y
                break
        return price_x, time_y


class TNRenderer:
    """Silnik graficzny - implementacja Złotego Standardu V52."""

    def __init__(self, logo, fonts):
        self.logo = logo
        self.font_main = fonts[0]
        self.font_small = fonts[1]

    def apply_axes_tint(self, canvas, frame_x, actual_time_y, width, height, paste_y):
        """Nakłada szary tint na osie metodą Multiply z kompensacją jasności (V20)."""
        # Definiujemy obszary osi (prawa i dół)
        price_box = (frame_x + 1, paste_y, width, height)
        time_box = (0, actual_time_y + 1, width, height)

        # 1. Kompensacja jasności (Pre-Multiply Boost)
        # Rozjaśniamy osie o ok. 13.8% (255/224), aby po mnożeniu przez szary (224)
        # napisy wróciły do 100% swojej oryginalnej intensywności.
        for box in [price_box, time_box]:
            crop = canvas.crop(box)
            # point() operuje na każdym kanale RGB, zachowując relacje kolorów sub-pixel renderingu
            brightened = crop.point(lambda p: min(255, int(p * 1.1384)))
            canvas.paste(brightened, (box[0], box[1]))

        # 2. Standardowy Multiply na rozjaśnionych obszarach (Złoty Standard 224)
        axes_mask = Image.new('RGB', (width, height), COLOR_WHITE)
        mask_draw = ImageDraw.Draw(axes_mask)
        mask_draw.rectangle(price_box, fill=COLOR_TN_GOLD)
        mask_draw.rectangle(time_box, fill=COLOR_TN_GOLD)

        return ImageChops.multiply(canvas, axes_mask)

    def draw_ui_elements(self, canvas, data, frame_x, actual_time_y):
        """Rysuje nagłówek (z notatką), logo i maskuje artefakty."""
        draw = ImageDraw.Draw(canvas)
        w, h = canvas.size

        # 1. Solid Corner i Header Bar - ZŁOTY STANDARD V56
        draw.rectangle([frame_x + 1, actual_time_y + 1, w, h], fill=COLOR_TN_GOLD)
        draw.rectangle([0, 0, w, HEADER_H], fill=COLOR_TN_GOLD)

        # Linia domykająca ramkę wykresu (Zgodnie z Twoim poprawionym snippetem)
        # RGB(128, 128, 128), grubość 1px, zasięg ograniczony do pola wykresu (0 do frame_x)
        draw.line([(0, HEADER_H), (frame_x, HEADER_H)], fill=(128, 128, 128), width=1)

        # 2. Logo

        if self.logo:
            canvas.paste(self.logo, (LOGO_OFFSET_X, (HEADER_H - LOGO_TARGET_H) // 2), self.logo)

# 3. Typografia - Czysty Nagłówek (TN-Style)
        # Notatka (data['note']) jest teraz używana wyłącznie do nazwy pliku
        header_text = f"{data['display_symbol']}: {data['final_desc']} ({data['interval']} bars)"

        draw.text((w // 2, TEXT_Y_MAIN), header_text, fill=COLOR_BLACK, font=self.font_main, anchor="mt")

        sub_text = f"www.SierraChart.com © 1996-{time.strftime('%Y')}"
        draw.text((w // 2, TEXT_Y_SUB), sub_text, fill=COLOR_BLACK, font=self.font_small, anchor="mb")



# --- ZASOBY REZYDENTNE (Ładowane raz) ---
SC_LOGO = None
try:
    # Zmiana ścieżki: celowanie w podfolder Logo_storage
    sc_icon_path = os.path.join(os.path.dirname(__file__), "Logo_storage", LOGO_FILENAME)
    temp_icon = Image.open(sc_icon_path).convert("RGBA")
    target_w = int(LOGO_TARGET_H * (temp_icon.size[0] / temp_icon.size[1]))
    SC_LOGO = temp_icon.resize((target_w, LOGO_TARGET_H), Image.Resampling.LANCZOS)
    temp_icon.close()
except:
    pass

try:
    FONT_MAIN = ImageFont.truetype("arialbd.ttf", FONT_MAIN_SIZE)
    FONT_SMALL = ImageFont.truetype("arial.ttf", FONT_SMALL_SIZE)
except:
    FONT_MAIN = FONT_SMALL = ImageFont.load_default()



class TNEngine:
    """Zarządca procesu i koordynator renderowania."""

    def __init__(self):
        self.renderer = TNRenderer(SC_LOGO, (FONT_MAIN, FONT_SMALL))

    def _wait_for_files(self, raw_path, txt_path, timeout=1.5):
        """ETAP 3: Zatrzask V14 - Dodano 100ms 'oddechu' dla stabilności zapisu PNG."""
        start_time = time.time()
        while time.time() - start_time < timeout:
            if os.path.exists(raw_path) and os.path.exists(txt_path):
                try:
                    # Test otwarcia binarnego (Gwarancja braku blokady przez C++)
                    with open(raw_path, 'rb'), open(txt_path, 'rb'):
                        # Kluczowa zmiana: krótka pauza na 'ostygnięcie' pliku na dysku
                        time.sleep(0.1)
                        return True
                except OSError:
                    # Plik jest wciąż trzymany przez Sierrę (zapis trwa)
                    pass
            time.sleep(0.05)
        return False

    def process_shot(self, raw_path):
        """Pobiera dane, odczytuje notatkę i wyzwala renderer."""
        txt_path = raw_path.replace(".png", ".txt")
        # Ścieżka do notatki w tym samym folderze co zrzut
        note_path = os.path.join(os.path.dirname(raw_path), "current_note.txt")

        # Weryfikacja dostępności (Zatrzask z Etapu 3)
        if not self._wait_for_files(raw_path, txt_path):
            print(f"Timeout: Pliki zablokowane: {os.path.basename(raw_path)}")
            return

        # 1. Odczyt Metadanych TXT (Głośny Kelner - V13)
        try:
            with open(txt_path, 'r', encoding='cp1250') as f:
                lines = [line.strip() for line in f.readlines()]
                # --- DIAGNOSTYKA (Głośny Kelner V18) ---
                if len(lines) >= 3:
                    print(f"--> [SC DATA] Sym: {lines[0]} | Int: {lines[1]}")
                    print(f"--> [SC TITLE] {lines[2]}")
        except Exception as e:
            print(f"!!! KRYTYCZNY BŁĄD ODCZYTU METADANYCH TXT: {e}")
            return

        if not lines or len(lines) < 3:
            print(f"!!! BŁĄD: Plik Sidecar TXT jest niekompletny: {txt_path}")
            return

        # 2. Odczyt Notatki (Atomic Cleanup & Loud Error)
        note_content = ""
        if os.path.exists(note_path):
            try:
                with open(note_path, 'r', encoding='utf-8') as f:
                    note_content = f.read().strip()
                    print(f"--> [NOTE CONTENT] Received: '{note_content}'")
                try:
                    os.remove(note_path)
                except Exception as e:
                    print(f"Ostrzeżenie: Nie udało się usunąć current_note.txt: {e}")
            except Exception as e:
                print(f"!!! BŁĄD SYSTEMU NOTATEK: {e}")
                note_content = ""

        symbol_raw, chart_header, full_window_title = lines[0], lines[1], lines[2]

        # --- PARSER LOGIC V16 (Greedy Matching & Indent Integrity) ---
        active_marker = ""
        # Naprawa Greedy Matching: Szukamy najdłuższych kodów (CONTINUOUS_CODES)
        for code in CONTINUOUS_CODES:
            marker = f"[{code}]"
            if marker in symbol_raw or marker in full_window_title:
                active_marker = marker
                break

        is_continuous = (active_marker != "")
        symbol_base = symbol_raw.split("-")[0]

        if is_continuous:
            ticker_root = re.sub(r'[A-Z]\d{2}$', '', symbol_base)
            tn_suffix = CONTINUOUS_MAP.get(active_marker, active_marker)
            display_symbol = f"{ticker_root}{tn_suffix}"
        else:
            display_symbol = symbol_base

        core_ticker = symbol_base[:-3] if re.search(r'[A-Z]\d{2}$', symbol_base) else symbol_base

        # ← ZMIANA: Giełda zawsze z symbolu (ESM26-CME → CME), odporna na zmiany SC
        exchange_raw = symbol_raw.split("-")[1] if "-" in symbol_raw else "CME"
        exchange = re.sub(r'\[.*?\]', '', exchange_raw).strip()

        # ← ZMIANA: Data zawsze z nawiasów w tytule — jedyna stabilna forma
        date_pattern = r'\((\w{3})(\d{2})\)'
        date_match = re.search(date_pattern, full_window_title)
        formatted_date = f"{date_match.group(1)} 20{date_match.group(2)}" if date_match else ""

        # ← ZMIANA: Lookup → Fallback SC dla nieznanych instrumentów
        if core_ticker in INSTRUMENT_NAMES:
            product_name = INSTRUMENT_NAMES[core_ticker]
        else:
            product_name = core_ticker
            if "|" in full_window_title:
                raw_desc = full_window_title.split("|")[-1].strip()
                raw_desc = re.sub(date_pattern, '', raw_desc).strip()
                for exch in US_EXCHANGES:
                    raw_desc = re.sub(rf'\s*-\s*{exch}.*', '', raw_desc, flags=re.IGNORECASE)
                raw_desc = re.sub(r'\b(FUTURES|Index|Delayed|Real-time|Streaming)\b', '', raw_desc, flags=re.IGNORECASE)
                raw_desc = re.sub(rf'\b{core_ticker}\b', '', raw_desc, flags=re.IGNORECASE)
                raw_desc = re.sub(r'\b20\d{2}\b', '', raw_desc)
                raw_desc = re.sub(r'\b(?:Jan|Feb|Mar|Apr|May|Jun|Jul|Aug|Sep|Oct|Nov|Dec)\w*\b', '', raw_desc, flags=re.IGNORECASE)
                product_name = re.sub(r'\s+', ' ', raw_desc).strip('- ').strip()

        # ← ZMIANA: Konstrukcja final_desc
        if not is_continuous and formatted_date:
            final_desc = f"{product_name} {formatted_date} @ {exchange}"
        else:
            final_desc = f"{product_name} @ {exchange}"
        final_desc = re.sub(r'\s+', ' ', final_desc).strip()


        # Paczka danych dla renderera
        data = {
            'display_symbol': display_symbol,
            'final_desc': final_desc,
            'interval': MetadataParser.parse_interval(chart_header),
            'note': note_content
        }

        # Renderowanie
        raw_img = Image.open(raw_path).convert("RGB")
        frame_x, frame_y = MetadataParser.find_solid_frame(raw_img)
        canvas_w, raw_h = raw_img.size

        canvas_h = HEADER_H + raw_h + BOTTOM_PADDING
        canvas = Image.new('RGB', (canvas_w, canvas_h), COLOR_WHITE)
        canvas.paste(raw_img, (0, HEADER_H))

        # Kalkulacja fizycznej osi czasu (Anchor Point dla retuszu dołu)
        actual_time_y = HEADER_H + frame_y

        # ======================================================================
        # ZINTEGROWANY SYSTEM RETUSZU ADAPTACYJNEGO (V65 - Axis Anchor Standard)
        # ======================================================================
        draw_retouch = ImageDraw.Draw(canvas)

        # Wspólne parametry detekcji i offsetu (V59 Global Standard)
        def is_ink(p):
            return p != (255, 255, 255) and p != (128, 128, 128)

        SAFETY_OFFSET_X = frame_x + 3

        # ======================================================================
        # ZINTEGROWANY SYSTEM RETUSZU ADAPTACYJNEGO (V68 - Surgical Independence)
        # ======================================================================
        draw_retouch = ImageDraw.Draw(canvas)

        # --- MODUŁ 1: RETUSZ GÓRNEJ KRAWĘDZI (ZAMROŻONY - V59) ---
        roi_y_top = HEADER_H
        top_lines_to_erase = 0
        top_first_ink_x = canvas_w

        for y in range(roi_y_top, roi_y_top + 16):  # ZMIANA: Zwiększono zakres z 11 na 16 dla symetrii V69
            row_has_ink = False
            for x in range(SAFETY_OFFSET_X, canvas_w):
                if is_ink(canvas.getpixel((x, y))):
                    row_has_ink = True
                    if x < top_first_ink_x: top_first_ink_x = x
            if y == roi_y_top and not row_has_ink: break
            if row_has_ink:
                top_lines_to_erase = (y - roi_y_top) + 1
            elif top_lines_to_erase > 0:
                break

        if top_lines_to_erase > 0:
            draw_retouch.rectangle(
                [max(frame_x + 1, top_first_ink_x), roi_y_top, canvas_w, roi_y_top + top_lines_to_erase],
                fill=COLOR_WHITE)

        # --- MODUŁ 2: RETUSZ DOLNEJ KRAWĘDZI (V67 - 2px Offset & Independence) ---
        roi_y_trigger = actual_time_y - 2
        bottom_lines_to_erase = 0
        bottom_first_ink_x = canvas_w
        has_bottom_collision = False

        # KROK 1: Detekcja Pozioma (Wyzwalacz) 3px powyżej osi (Pomiary PixPsy)
        for x in range(SAFETY_OFFSET_X, canvas_w):
            if is_ink(canvas.getpixel((x, roi_y_trigger))):
                has_bottom_collision = True
                if x < bottom_first_ink_x: bottom_first_ink_x = x

        # KROK 2: Wyznaczanie wysokości uciętej czcionki
        if has_bottom_collision:
            for y in range(roi_y_trigger, roi_y_trigger - 16, -1):
                row_has_ink = False
                for x in range(SAFETY_OFFSET_X, canvas_w):
                    if is_ink(canvas.getpixel((x, y))):
                        row_has_ink = True
                        if x < bottom_first_ink_x: bottom_first_ink_x = x
                if row_has_ink:
                    bottom_lines_to_erase = (actual_time_y - y) + 1
                elif bottom_lines_to_erase > 0:
                    break

        # EGZEKUCJA RETUSZU DOŁU (Niezależna od góry)
        if bottom_lines_to_erase > 0:
            draw_retouch.rectangle(
                [max(frame_x + 1, bottom_first_ink_x), actual_time_y - bottom_lines_to_erase + 1, canvas_w,
                 actual_time_y], fill=COLOR_WHITE)
        # ======================================================================

        canvas = self.renderer.apply_axes_tint(canvas, frame_x, actual_time_y, canvas_w, canvas_h, HEADER_H)
        self.renderer.draw_ui_elements(canvas, data, frame_x, actual_time_y)

        # (Usunięto nadmiarową linię - logika przeniesiona do draw_ui_elements dla czystości obrazu)

        # Zapis i sprzątanie - Logika Screenshot ID (V17 - Sequential Automation)
        final_fn = ""
        if data['note']:
            # Priorytet 1: Ręczna notatka (zawsze nadpisuje automat)
            final_fn = f"{data['note']}.png"
        else:
            # Priorytet 2: Pancerny Skaner Sekwencji
            watch_dir = os.path.dirname(raw_path)
            # Pobieramy zbiór nazw plików .png bez rozszerzeń
            existing_files = {f.replace(".png", "") for f in os.listdir(watch_dir) if f.endswith(".png")}

            found_num = None
            for seq in SEQUENCES:
                for num in seq:
                    if num not in existing_files:
                        found_num = num
                        break
                if found_num: break

            if found_num:
                final_fn = f"{found_num}.png"
            else:
                # Priorytet 3: Fallback (Milisekundy), jeśli wszystkie sekwencje do 14 są pełne
                ms_stamp = time.strftime('%H%M%S') + f"_{int(time.time() * 1000) % 1000:03d}"
                final_fn = f"FINAL_{symbol_raw}_{ms_stamp}.png"

        final_out_path = os.path.join(os.path.dirname(raw_path), final_fn)
        canvas.save(final_out_path)

        # --- ATOMIC FLUSH (Gwarancja zapisu na dysk - V15) ---
        try:
            with open(final_out_path, 'ab') as f:
                os.fsync(f.fileno())
        except Exception as e:
            print(f"Ostrzeżenie: Atomic Flush nie powiódł się dla {final_fn}: {e}")
        # -----------------------------------------------------

        raw_img.close()

        try:
            os.remove(raw_path)
            os.remove(txt_path)
            # Notatka current_note.txt została już usunięta wcześniej po odczycie (linia 163)
        except:
            pass


if __name__ == "__main__":
    engine = TNEngine()
    k32 = ctypes.windll.kernel32

    # --- DEFINICJA TYPÓW ARGUMENTÓW (Naprawa OverflowError - Złoty Standard V88) ---
    k32.OpenFileMappingA.restype = ctypes.c_void_p
    k32.OpenFileMappingA.argtypes = [ctypes.c_uint, ctypes.c_bool, ctypes.c_char_p]

    k32.MapViewOfFile.restype = ctypes.c_void_p
    k32.MapViewOfFile.argtypes = [ctypes.c_void_p, ctypes.c_uint, ctypes.c_uint, ctypes.c_uint, ctypes.c_size_t]

    k32.UnmapViewOfFile.argtypes = [ctypes.c_void_p]
    k32.CloseHandle.argtypes = [ctypes.c_void_p]
    # ------------------------------------------------------------------------------

    SHARED_MEM_NAME = "Local\\TN_Transmitter_Shared_Path_2026"

    print(f"TN Engine Resident: Active [Model KISS - Dynamic Polling]")
    current_watch_folder = "C:\\SierraChart\\Screenshots\\"

    while True:
        # 1. SYNCHRONIZACJA ŚCIEŻKI Z RAM (Głośny Kelner)
        try:
            hMap = k32.OpenFileMappingA(0x0004, False, SHARED_MEM_NAME.encode())
            if hMap:
                pBuf = k32.MapViewOfFile(hMap, 0x0004, 0, 0, 260)
                if pBuf:
                    raw_bytes = ctypes.string_at(pBuf, 260)
                    new_path = raw_bytes.split(b'\x00')[0].decode('cp1250').strip()

                    if new_path and os.path.exists(new_path) and new_path != current_watch_folder:
                        current_watch_folder = new_path
                        print(f"--> [BRIDGE] Relokacja: Nowa ścieżka: {current_watch_folder}")
                    k32.UnmapViewOfFile(pBuf)
                k32.CloseHandle(hMap)
        except Exception as e:
            # Nie printujemy w każdym cyklu, by nie spamować, ale informujemy o problemie z dostępem do RAM
            print(f"!!! ALARM RAM BRIDGE: Brak synchronizacji ze ścieżką Sierry: {e}")
            time.sleep(1)  # Krótka pauza przy błędzie RAM, by nie zapętlić logów

        # 2. POLLING FOLDERU (Z aktywnym raportowaniem błędów)
        try:
            if os.path.exists(current_watch_folder):
                files = [f for f in os.listdir(current_watch_folder) if f.startswith("RAW_") and f.endswith(".txt")]
                for txt_file in files:
                    raw_png_path = os.path.join(current_watch_folder, txt_file.replace(".txt", ".png"))
                    print(f"Wykryto zlecenie: {txt_file}")
                    try:
                        engine.process_shot(raw_png_path)
                        print(f"Zakończono sukcesem: {txt_file}")
                    except Exception as e:
                        print(f"BŁĄD OBRÓBKI {txt_file}: {e}")
        except Exception as e:
            print(f"Błąd skanowania folderu: {e}")

        time.sleep(0.2)
