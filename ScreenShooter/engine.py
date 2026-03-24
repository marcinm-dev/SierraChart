import sys
import os
import time
import re
from PIL import Image, ImageDraw, ImageFont, ImageChops

# --- LOGIKA ZAMROŻONA (Parser Symboli, Kody Kontynuacyjne) ---
CONTINUOUS_CODES = sorted(
    ['C', 'CB', 'CV', 'CBV', 'C-FCCD', 'CS', 'C-FCSS', 'C-FCSS-D', 'C-D', 'CB-D', 'CV-D', 'CBV-D', 'C-FCCD-D', 'CS-D'],
    key=len, reverse=True)

# BIBLIOTEKA MARKERÓW KONTYNUACYJNYCH (Poprawiono nawiasy w V50)
CONTINUOUS_MARKERS = ['[C]', '[CB]', '[CV]', '[CBV]', '[CS]', '[C-FCCD]', '[C-FCSS]']

# MAPOWANIE NA KODY TRADE NAVIGATOR
CONTINUOUS_MAP = {
    "[C]": "-056",
    "[CB]": "-066",
    "[CV]": "-057",
    "[CBV]": "-067"
}

US_EXCHANGES = ['CME', 'CBOT', 'NYMEX', 'COMEX', 'ICE US', 'ICE EU', 'ICE', 'CFE', 'NASDAQ', 'CBOE', 'NYSE', 'AMEX']


def parse_interval(header):
    if "Daily" in header: return "Daily"
    if "Weekly" in header: return "Weekly"
    match = re.search(r'(\d+)\s*Min', header, re.IGNORECASE)
    if match: return f"{match.group(1)} minute"
    return "Custom"


def find_solid_frame(img):
    w, h = img.size
    price_x = w - 1
    # Inteligentna detekcja pionowej linii (nie-białej)
    for x in range(w - 1, w - 500, -1):
        longest_run = 0
        current_run = 0
        for y in range(h):
            p = img.getpixel((x, y))
            # Szukamy wszystkiego co nie jest białym tłem (255,255,255)
            if p[0] < 250 or p[1] < 250 or p[2] < 250:
                current_run += 1
                longest_run = max(longest_run, current_run)
            else:
                current_run = 0
        if longest_run > 100:
            price_x = x
            break

    time_y = h - 1
    # Inteligentna detekcja poziomej linii (nie-białej)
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


def process():
    if len(sys.argv) < 2: return
    raw_path = sys.argv[1].strip('"')
    txt_path = raw_path.replace(".png", ".txt")

    time.sleep(0.5)
    if not os.path.exists(txt_path): return

    with open(txt_path, 'r', encoding='utf-8') as f:
        lines = [line.strip() for line in f.readlines()]

    symbol_raw, chart_header, full_window_title = lines[0], lines[1], lines[2]

    # --- IDENTYFIKACJA MARKERA KONTYNUACJI ---
    active_marker = ""
    for marker in CONTINUOUS_MARKERS:
        if marker in symbol_raw or marker in full_window_title:
            active_marker = marker
            break

    is_continuous = active_marker != ""

    # --- TRANSFORMACJA SYMBOLU ---
    symbol_base = symbol_raw.split("-")[0]
    if is_continuous:
        ticker_root = re.sub(r'[A-Z]\d{2}$', '', symbol_base)
        tn_suffix = CONTINUOUS_MAP.get(active_marker, active_marker)
        display_symbol = f"{ticker_root}{tn_suffix}"
    else:
        display_symbol = symbol_base

    core_ticker = symbol_base[:-3] if re.search(r'[A-Z]\d{2}$', symbol_base) else symbol_base

    # --- NOWA REARANŻACJA TEKSTU OPISU (Current Only) ---
    final_desc = ""
    if "|" in full_window_title:
        raw_desc = full_window_title.split("|")[-1].strip()
        date_pattern = r'\((\w{3})(\d{2})\)'
        date_match = re.search(date_pattern, raw_desc)

        formatted_date = ""
        # 1. Ekstrakcja daty kontraktu bez natychmiastowego wklejania
        if date_match:
            formatted_date = f"{date_match.group(1)} 20{date_match.group(2)}"

        # 2. Przetwarzanie opisu głównego (m.in. usunięcie pierwotnej daty)
        clean_desc = re.sub(date_pattern, '', raw_desc).strip()
        for exch in US_EXCHANGES:
            clean_desc = re.sub(rf'\s*-\s*{exch}', f' @ {exch}', clean_desc, flags=re.IGNORECASE)

        if core_ticker:
            clean_desc = re.sub(rf'\b{core_ticker}\b', '', clean_desc, flags=re.IGNORECASE).strip()
        clean_desc = re.sub(r'\s+', ' ', clean_desc).strip('- ').strip()

        # 3. Inteligentna rearanżacja dany: Month 20YY @ Exchange
        if not is_continuous and formatted_date:
            # Tworzymy regex, który łapie dowolną z giełd po transformacji
            exchange_part_pattern = rf' @ ({"|".join(US_EXCHANGES)})'
            exchange_match = re.search(exchange_part_pattern, clean_desc, flags=re.IGNORECASE)

            if exchange_match:
                # Rozbijamy opis na część tekstową i część giełdową
                at_pos = exchange_match.start()  # Współrzędna " @ Exchange"
                text_desc = clean_desc[:at_pos].strip()  # Część tekstowa
                exchange_desc = clean_desc[at_pos:]  # Część " @ Exchange"

                # Budujemy finalny opis z datą pośrodku
                final_desc = f"{text_desc} {formatted_date}{exchange_desc}"
            else:
                # Jeśli giełdy nie ma, po prostu dopisujemy datę na końcu
                final_desc = f"{clean_desc} {formatted_date}"
        else:
            # Dla kontynuacyjnych lub braku daty, zostawiamy opis bez zmian (czyli z usuniętą datą)
            final_desc = clean_desc

    interval = parse_interval(chart_header)

    raw_img = Image.open(raw_path).convert("RGB")
    raw_w, raw_h = raw_img.size
    frame_x, frame_y = find_solid_frame(raw_img)

    header_h = 37
    bottom_padding = 15
    tn_gold_color = (224, 224, 224)
    canvas_h, canvas_w = header_h + raw_h + bottom_padding, raw_w

    canvas = Image.new('RGB', (canvas_w, canvas_h), (255, 255, 255))
    paste_y = header_h
    canvas.paste(raw_img, (0, paste_y))

    # Axe-Tinting (Multiply)
    axes_mask = Image.new('RGB', (canvas_w, canvas_h), (255, 255, 255))
    mask_draw = ImageDraw.Draw(axes_mask)
    mask_draw.rectangle([frame_x + 1, paste_y, canvas_w, canvas_h], fill=tn_gold_color)
    actual_time_y = paste_y + frame_y
    mask_draw.rectangle([0, actual_time_y + 1, canvas_w, canvas_h], fill=tn_gold_color)
    canvas = ImageChops.multiply(canvas, axes_mask)

    # Solid Corner (Green Box Patch)
    draw = ImageDraw.Draw(canvas)
    draw.rectangle([frame_x + 1, actual_time_y + 1, canvas_w, canvas_h], fill=tn_gold_color)

    # Header
    draw.rectangle([0, 0, canvas_w, header_h], fill=tn_gold_color)

    # Logo (Frozen: -4px)
    icon_fn = "logotransparent3.png"
    try:
        sc_icon_path = os.path.join(os.path.dirname(__file__), icon_fn)
        sc_icon_src = Image.open(sc_icon_path).convert("RGBA")
        target_icon_h = 30
        w_ico, h_ico = sc_icon_src.size
        target_icon_w = int(target_icon_h * (w_ico / h_ico))
        scaled_icon = sc_icon_src.resize((target_icon_w, target_icon_h), Image.Resampling.LANCZOS)
        canvas.paste(scaled_icon, (-4, (header_h - target_icon_h) // 2), scaled_icon)
        sc_icon_src.close()
    except:
        pass

    # Typography (Frozen: Arial 16/13, Y=6/35)
    try:
        font_main = ImageFont.truetype("arialbd.ttf", 16)
        font_small = ImageFont.truetype("arial.ttf", 13)
    except:
        font_main = font_small = ImageFont.load_default()

    header_text = f"{display_symbol}: {final_desc} ({interval} bars)"
    draw.text((canvas_w // 2, 6), header_text, fill=(0, 0, 0), font=font_main, anchor="mt")

    sub_header_text = f"www.SierraChart.com © 1996-{time.strftime('%Y')}"
    draw.text((canvas_w // 2, 35), sub_header_text, fill=(0, 0, 0), font=font_small, anchor="mb")

    canvas.save(os.path.join(os.path.dirname(raw_path), f"FINAL_{symbol_raw}_{time.strftime('%H%M%S')}.png"))
    raw_img.close()
    os.remove(raw_path)
    os.remove(txt_path)


if __name__ == "__main__":
    process()
