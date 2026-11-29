# Baut den sauberen Hintergrund für Brainbugz Sequence aus Benetts freigegebenem Referenzbild:
# alle Stellen, die das Plugin live zeichnet (Werte, Texte, Wellenformen, Scope, Spektrum), werden herausgerechnet.
# python3 build_skin.py <Referenz.png> <Ausgabe.png>
import sys, json
import numpy as np, cv2

src = sys.argv[1]; dst = sys.argv[2]
img = cv2.imread(src)
H, W = img.shape[:2]

def text_mask(x0, y0, x1, y1, vmin=105, smin=75, grow=2):
    """Maske der hellen/farbigen Pixel (Text, Wellen) im Rechteck."""
    m = np.zeros((H, W), np.uint8)
    hsv = cv2.cvtColor(img[y0:y1, x0:x1], cv2.COLOR_BGR2HSV)
    sub = ((hsv[:, :, 2] > vmin) | ((hsv[:, :, 1] > smin) & (hsv[:, :, 2] > 60))).astype(np.uint8)
    if grow > 0:
        sub = cv2.dilate(sub, np.ones((2 * grow + 1, 2 * grow + 1), np.uint8))
    m[y0:y1, x0:x1] = sub
    return m

def inpaint(mask, r=4):
    global img
    if mask.any():
        img = cv2.inpaint(img, mask, r, cv2.INPAINT_TELEA)

def fill_rows(x0, y0, x1, y1, exclude_v=90, top_only=0):
    """Fläche mit dem Zeilen-Median (ohne helle Pixel) füllen + feines Rauschen wie die Oberfläche."""
    global img
    reg = img[y0:y1, x0:x1].astype(np.float32)
    hsv = cv2.cvtColor(img[y0:y1, x0:x1], cv2.COLOR_BGR2HSV)
    ok = (hsv[:, :, 2] < exclude_v) & (hsv[:, :, 1] < 120)
    out = np.zeros_like(reg)
    for j in range(reg.shape[0]):
        row = reg[j][ok[j]] if ok[j].sum() > 10 else reg[j]
        out[j] = np.median(row, axis=0)
    if top_only > 0:
        out[:] = np.median(out[:top_only], axis=0)
    out = cv2.GaussianBlur(out, (1, 9), 0)
    rng = np.random.default_rng (7)
    out += rng.normal (0, 1.6, out.shape[:2])[:, :, None]
    img[y0:y1, x0:x1] = np.clip(out, 0, 255).astype(np.uint8)

mask = np.zeros((H, W), np.uint8)
def add(m):
    global mask
    mask = np.maximum(mask, m)

# --- Sample-Zeilen (Abstand 66 px) ---
for k in range(6):
    dy = 66 * k
    add(text_mask(124, 188 + dy, 337, 212 + dy, vmin=95, smin=60, grow=2))     # Name, BPM-Schild (Ordner bleibt)
    add(text_mask(98, 212 + dy, 337, 237 + dy, vmin=80, smin=50, grow=2))      # Wellenform
    add(text_mask(423, 208 + dy, 491, 233 + dy, vmin=95, smin=60, grow=2))     # LVL-Wert + Balken
    add(text_mask(512, 208 + dy, 561, 233 + dy, vmin=95, smin=60, grow=2))     # TUNE-Wert (Pfeile bleiben)
    add(text_mask(600, 208 + dy, 657, 233 + dy, vmin=95, smin=60, grow=2))     # STRT-Wert
    # BPM-Schild komplett (gefüllte Fläche)
    m = np.zeros((H, W), np.uint8); m[190 + dy:211 + dy, 274:335] = 1; add(m)

# --- Kopf: Preset, Pattern, Lock-Länge ---
add(text_mask(716, 46, 900, 72))
add(text_mask(1076, 46, 1120, 72))
add(text_mask(1322, 46, 1400, 72))

# --- Sequence: Rate, Länge, Warp ---
add(text_mask(733, 212, 860, 236))
add(text_mask(808, 258, 834, 282))
add(text_mask(877, 258, 903, 282))
add(text_mask(810, 303, 899, 327))

# --- Repeat: Zone, Every, Rate ---
add(text_mask(730, 539, 808, 564))
add(text_mask(858, 539, 933, 564))
add(text_mask(982, 539, 1042, 564))

# --- Werte unter den Reglern ---
knobs = json.load(open(sys.argv[3])) if len(sys.argv) > 3 else {}
for kid, k in knobs.items():
    off = k['valueOff']
    cx, cy = int(k['cx']), int(k['cy'] + off)
    add(text_mask(cx - 38, cy - 12, cx + 38, cy + 12, vmin=120, smin=200, grow=2))

# --- Scope-Leiste (Text) ---
add(text_mask(445, 676, 982, 702, vmin=120, smin=200, grow=2))
# --- Master: Output-Wert ---
add(text_mask(1062, 920, 1124, 944, vmin=120, smin=200, grow=2))

inpaint(mask, 5)

# --- große Live-Flächen neu füllen ---
fill_rows(441, 719, 987, 957)       # Scope-Innenfläche
fill_rows(1080, 681, 1410, 807, top_only=12)     # Spektrum-Fläche (Farbe der sauberen oberen Zeilen)

cv2.imwrite(dst, img)
print("ok", dst)
