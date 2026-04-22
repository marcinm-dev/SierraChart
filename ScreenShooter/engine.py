import sys
import os
import time
import re
import ctypes  #
from PIL import Image, ImageDraw, ImageFont, ImageChops

# --- KONFIGURACJA IPC (Most Sygnałowy) ---
# Nazwy muszą być identyczne z tymi w Screenshooter.cpp
FILE_READY_EVENT = "Local\\TN_Transmitter_File_Ready_2026"
RAW_PATH_MEM     = "Local\\TN_Transmitter_Last_Raw_Path_2026"

# Stałe Windows API dla ctypes
SYNCHRONIZE    = 0x00100000
INFINITE       = 0xFFFFFFFF
WAIT_OBJECT_0  = 0x00000000
FILE_MAP_READ  = 0x0004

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

# Kod kontynuacyjny sortowany malejąco (dla poprawnego dopasowania)
CONTINUOUS_CODES = sorted(
    ['C', 'CB', 'CV', 'CBV', 'C-FCCD', 'CS', 'C-FCSS', 'C-FCSS-D', 'C-D', 'CB-D', 'CV-D', 'CBV-D', 'C-FCCD-D', 'CS-D'],
    key=len, reverse=True)


# ==============================================================================

class MetadataParser:
    """Moduł odpowiedzialny za analizę danych tekstowych i obrazu RAW."""

    @staticmethod
    def parse_interval(header):
        if "Daily" in header: return "Daily"
        if "Weekly" in header: return "Weekly"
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
        """Nakłada szary tint na osie metodą Multiply."""
        axes_mask = Image.new('RGB', (width, height), COLOR_WHITE)
        mask_draw = ImageDraw.Draw(axes_mask)
        mask_draw.rectangle([frame_x + 1, paste_y, width, height], fill=COLOR_TN_GOLD)
        mask_draw.rectangle([0, actual_time_y + 1, width, height], fill=COLOR_TN_GOLD)
        return ImageChops.multiply(canvas, axes_mask)

    def draw_ui_elements(self, canvas, data, frame_x, actual_time_y):
        """Rysuje nagłówek (z notatką), logo i maskuje artefakty."""
        draw = ImageDraw.Draw(canvas)
        w, h = canvas.size

        # 1. Solid Corner i Header Bar
        draw.rectangle([frame_x + 1, actual_time_y + 1, w, h], fill=COLOR_TN_GOLD)
        draw.rectangle([0, 0, w, HEADER_H], fill=COLOR_TN_GOLD)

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
    sc_icon_path = os.path.join(os.path.dirname(__file__), LOGO_FILENAME)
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
        """ETAP 3: Zatrzask - Czeka, aż pliki będą istnieć i zostaną odblokowane przez C++."""
        start_time = time.time()
        while time.time() - start_time < timeout:
            if os.path.exists(raw_path) and os.path.exists(txt_path):
                try:
                    # Próba otwarcia w trybie binarnym - jeśli przejdzie, plik jest wolny
                    with open(raw_path, 'rb'), open(txt_path, 'rb'):
                        return True
                except OSError:
                    # Plik istnieje, ale jest zablokowany (np. PermissionError)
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

        # Odczyt danych metadanych
        try:
            with open(txt_path, 'r', encoding='utf-8') as f:
                lines = [line.strip() for line in f.readlines()]
        except:
            return

        if len(lines) < 3:
            return

        # Odczyt notatki (Etap 4)
        note_content = ""
        if os.path.exists(note_path):
            try:
                with open(note_path, 'r', encoding='utf-8') as f:
                    note_content = f.read().strip()
                os.remove(note_path)  # Ulotność danych - kasujemy po odczycie
            except:
                pass

        symbol_raw, chart_header, full_window_title = lines[0], lines[1], lines[2]

        # --- PRZYWRÓCONA LOGIKA PARSERA V52 ---
        active_marker = ""
        for marker in CONTINUOUS_MARKERS:
            if marker in symbol_raw or marker in full_window_title:
                active_marker = marker
                break
        is_continuous = active_marker != ""
        symbol_base = symbol_raw.split("-")[0]
        if is_continuous:
            ticker_root = re.sub(r'[A-Z]\d{2}$', '', symbol_base)
            tn_suffix = CONTINUOUS_MAP.get(active_marker, active_marker)
            display_symbol = f"{ticker_root}{tn_suffix}"
        else:
            display_symbol = symbol_base

        core_ticker = symbol_base[:-3] if re.search(r'[A-Z]\d{2}$', symbol_base) else symbol_base
        final_desc = ""
        if "|" in full_window_title:
            raw_desc = full_window_title.split("|")[-1].strip()
            date_pattern = r'\((\w{3})(\d{2})\)'
            date_match = re.search(date_pattern, raw_desc)
            formatted_date = f"{date_match.group(1)} 20{date_match.group(2)}" if date_match else ""
            clean_desc = re.sub(date_pattern, '', raw_desc).strip()
            for exch in US_EXCHANGES:
                clean_desc = re.sub(rf'\s*-\s*{exch}', f' @ {exch}', clean_desc, flags=re.IGNORECASE)
            if core_ticker:
                clean_desc = re.sub(rf'\b{core_ticker}\b', '', clean_desc, flags=re.IGNORECASE).strip()
            clean_desc = re.sub(r'\s+', ' ', clean_desc).strip('- ').strip()
            if not is_continuous and formatted_date:
                exch_pat = rf' @ ({"|".join(US_EXCHANGES)})'
                exch_match = re.search(exch_pat, clean_desc, flags=re.IGNORECASE)
                if exch_match:
                    at_pos = exch_match.start()
                    final_desc = f"{clean_desc[:at_pos].strip()} {formatted_date}{clean_desc[at_pos:]}"
                else:
                    final_desc = f"{clean_desc} {formatted_date}"
            else:
                final_desc = clean_desc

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
        actual_time_y = HEADER_H + frame_y
        canvas = self.renderer.apply_axes_tint(canvas, frame_x, actual_time_y, canvas_w, canvas_h, HEADER_H)
        self.renderer.draw_ui_elements(canvas, data, frame_x, actual_time_y)

        # Zapis i sprzątanie - Logika Screenshot ID (Note-as-Filename)
        if data['note']:
            # Jeśli notatka zawiera numer (np. "4"), plik nazywa się "4.png"
            final_fn = f"{data['note']}.png"
        else:
            # Fallback: standardowe nazewnictwo jeśli brak notatki (np. szybki strzał Alt+S)
            final_fn = f"FINAL_{symbol_raw}_{time.strftime('%H%M%S')}.png"

        canvas.save(os.path.join(os.path.dirname(raw_path), final_fn))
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
    print(f"TN Engine Resident: Active [Etap 2 - Signaling Mode]")

    # Tryb kompatybilności (dla starego wywołania przez ShellExecute)
    if len(sys.argv) > 1:
        engine.process_shot(sys.argv[1].strip('"'))
        sys.exit(0)

    # Otwarcie bramy sygnałowej (Event)
    hEvent = k32.OpenEventA(SYNCHRONIZE, False, FILE_READY_EVENT.encode())

    if not hEvent:
        print(f"Błąd: Nie znaleziono Eventu {FILE_READY_EVENT}. Tworzę nowy...")
        hEvent = k32.CreateEventA(None, False, False, FILE_READY_EVENT.encode())

    while True:
        # SERCE ETAPU 2: Czekanie na sygnał (zużycie CPU: 0%)
        # Timeout 2000ms pozwala pętli "oddychać" i sprawdzać stan systemu
        result = k32.WaitForSingleObject(hEvent, 2000)

        if result == WAIT_OBJECT_0:
            # Sygnał odebrany! C++ wysłał SetEvent()
            # Na tym etapie pobieramy ścieżkę z Shared Memory (przygotowanie pod Etap 4)
            try:
                hMap = k32.OpenFileMappingA(FILE_MAP_READ, False, RAW_PATH_MEM.encode())
                if hMap:
                    pBuf = k32.MapViewOfFile(hMap, FILE_MAP_READ, 0, 0, 260)
                    if pBuf:
                        raw_path = ctypes.string_at(pBuf).decode('ascii').strip('\x00')
                        if os.path.exists(raw_path):
                            print(f"Sygnał: Przetwarzam {os.path.basename(raw_path)}")
                            engine.process_shot(raw_path)
                        k32.UnmapViewOfFile(pBuf)
                    k32.CloseHandle(hMap)
            except Exception as e:
                print(f"Błąd IPC: {e}")
