import os
import math
import colorsys
from collections import deque
from PIL import Image, ImageDraw, ImageFilter

ARTIFACT_DIR = r"C:\Users\adam\.gemini\antigravity\brain\1c635384-03d5-4087-b256-c838f707f215"
OUT_SRC_DIR = r"c:\Users\adam\code\Duffer\assets\sprites_src"

MASTERS = {
    "ready":     "danny_golfer_sprite_1797623245767.jpg",
    "backswing": "danny_golfer_backswing_sprite_1797623254265.jpg",
    "celebrate": "danny_golfer_celebrate_iso_1797623251207.jpg",
    "cart_std":  "golf_cart_sprite_3d_1797613361071.jpg",
    "cart_vip":  "vip_golf_cart_se_sprite_1797621635236.jpg",
}

WORK_SIZE = 512


def is_pure_magenta(r, g, b):
    return (min(r, b) - g) > 70 and r > 140 and b > 140


def chroma_key_magenta(img):
    img = img.convert("RGBA")
    w, h = img.size
    px = img.load()
    bg = [[False] * w for _ in range(h)]
    q = deque()

    for x in range(w):
        for y in (0, h - 1):
            r, g, b, _ = px[x, y]
            if min(r, b) - g > 30:
                bg[y][x] = True
                q.append((x, y))
    for y in range(h):
        for x in (0, w - 1):
            if not bg[y][x]:
                r, g, b, _ = px[x, y]
                if min(r, b) - g > 30:
                    bg[y][x] = True
                    q.append((x, y))

    for y in range(h):
        for x in range(w):
            r, g, b, _ = px[x, y]
            if is_pure_magenta(r, g, b) and not bg[y][x]:
                bg[y][x] = True
                q.append((x, y))

    while q:
        cx, cy = q.popleft()
        for nx, ny in ((cx - 1, cy), (cx + 1, cy), (cx, cy - 1), (cx, cy + 1)):
            if 0 <= nx < w and 0 <= ny < h and not bg[ny][nx]:
                r, g, b, _ = px[nx, ny]
                if (min(r, b) - g) > 52 and r > 130 and b > 130:
                    bg[ny][nx] = True
                    q.append((nx, ny))

    for y in range(h):
        for x in range(w):
            if bg[y][x]:
                px[x, y] = (0, 0, 0, 0)
                continue
            near_bg = False
            for dy in (-1, 0, 1):
                for dx in (-1, 0, 1):
                    nx, ny = x + dx, y + dy
                    if 0 <= nx < w and 0 <= ny < h and bg[ny][nx]:
                        near_bg = True
                        break
                if near_bg:
                    break
            r, g, b, a = px[x, y]
            mag_delta = min(r, b) - g
            if near_bg and mag_delta > 12:
                spill = min(1.0, mag_delta / 110.0)
                new_a = int(max(0, min(255, (1.0 - spill * 1.15) * 255)))
                if new_a < 24:
                    px[x, y] = (0, 0, 0, 0)
                else:
                    despill_cap = g + max(0, 12 - int(mag_delta * 0.25))
                    nr = min(r, max(g, despill_cap)) if r > g else r
                    nb = min(b, max(g, despill_cap)) if b > g else b
                    px[x, y] = (nr, g, nb, new_a)
            elif mag_delta > 38 and r > 150 and b > 150:
                despill_cap = g + 16
                px[x, y] = (min(r, despill_cap), g, min(b, despill_cap), a)
    return img


def load_master(key):
    path = os.path.join(ARTIFACT_DIR, MASTERS[key])
    raw = Image.open(path)
    keyed = chroma_key_magenta(raw)
    return keyed.resize((WORK_SIZE, WORK_SIZE), Image.Resampling.LANCZOS)


def clamp8(v):
    return 0 if v < 0 else (255 if v > 255 else int(v))


def lum(r, g, b):
    return 0.299 * r + 0.587 * g + 0.114 * b


def tint_preserve_lum(r, g, b, target, ref_lum=118.0, contrast=1.08):
    l = lum(r, g, b)
    ratio = (l / ref_lum) ** contrast if ref_lum > 1 else 1.0
    if ratio > 1.75:
        ratio = 1.75
    tr, tg, tb = target
    # Blend specular highlights cleanly toward white when bright
    nr = tr * ratio
    ng = tg * ratio
    nb = tb * ratio
    if l > ref_lum * 1.45:
        k = min(0.45, (l - ref_lum * 1.45) / 140.0)
        nr = nr * (1 - k) + 250 * k
        ng = ng * (1 - k) + 250 * k
        nb = nb * (1 - k) + 250 * k
    return clamp8(nr), clamp8(ng), clamp8(nb)


def is_club_pixel(pose, x, y, r, g, b):
    """Detect the golf club shaft/head in 512x512 space so non-golfers have zero club fragments."""
    sat = max(r, g, b) - min(r, g, b)
    if pose == "ready":
        # Club runs diagonally from right hand (~192,268) down to clubhead (~286,472)
        if x < 178 or x > 305 or y < 252 or y > 482:
            return False
        # Line approx: x_line = 188 + (y - 260) * 0.44
        xl = 188.0 + (y - 260.0) * 0.43
        dist = abs(x - xl)
        # Shaft & black grip outside torso/legs
        if dist < 11 and y > 260 and y < 458 and sat < 45:
            # Avoid erasing khaki pants (y 270..430, x > 205)
            if y < 440 and x > 208 and r > g + 10 and g > b + 12:
                return False
            # Only remove grip tip above hand (y<280, x<195) or shaft between/outside legs
            if y < 285 and x < 194:
                return True
            if y >= 285 and y <= 450 and (x < 214 or (x > 224 and x < 268)):
                if sat < 32 and r < 235:
                    return True
        # Clubhead at bottom right near shoes (y > 450, x 260..300)
        if y >= 450 and y <= 480 and x >= 256 and x <= 300 and sat < 45 and lum(r, g, b) > 55 and lum(r, g, b) < 225:
            return True
    elif pose == "backswing":
        # Club rises from hands (~178,148) up-right to driver head (~306,40)
        if y < 160 and x >= 158 and x <= 325:
            # Keep head/visor/hair zone around x 258..330, y 108..178
            if x >= 255 and y >= 106:
                return False
            return True
    elif pose == "celebrate":
        # Club extends up-left from raised hand (~336,118) to clubhead (~215,38)
        if y < 112 and x >= 210 and x <= 338:
            return True
        if y < 130 and x >= 328 and x <= 365 and sat < 35 and lum(r, g, b) < 90:
            return True
    return False


def restyle_character(base_img, pose, opts):
    """
    opts keys:
      shirt: (r,g,b) or callable(x,y,r,g,b)->(r,g,b)
      pants: (r,g,b) or callable
      hat:   (r,g,b) or None
      hair:  (r,g,b) or None
      skin_shift: (dr,dg,db) or callable
      remove_club: bool
      shorts: bool (convert lower pants y>shorts_y to bare skin + white socks)
      skirt: bool (white pleated skirt + bare legs)
      shorts_y: int
      is_dress: bool (blend shirt/dress down over upper legs)
      jacket_open: (inner_rgb, outer_rgb)
    """
    im = base_img.copy()
    w, h = im.size
    px = im.load()

    # Anatomical y bounds in 512x512 coordinates
    if pose == "ready":
        head_ymax = 112
        shirt_ymin, shirt_ymax = 98, 240
        pants_ymin, pants_ymax = 212, 444
        shorts_y = opts.get("shorts_y", 328)
        shoe_ymin = 420
    elif pose == "backswing":
        head_ymax = 188
        shirt_ymin, shirt_ymax = 140, 272
        pants_ymin, pants_ymax = 248, 456
        shorts_y = opts.get("shorts_y", 342)
        shoe_ymin = 434
    else:  # celebrate
        head_ymax = 192
        shirt_ymin, shirt_ymax = 182, 306
        pants_ymin, pants_ymax = 280, 446
        shorts_y = opts.get("shorts_y", 342)
        shoe_ymin = 418

    shirt_fn = opts.get("shirt")
    pants_fn = opts.get("pants")
    hat_col = opts.get("hat")
    hair_col = opts.get("hair")
    skin_shift = opts.get("skin_shift")
    remove_club = opts.get("remove_club", False)
    is_shorts = opts.get("shorts", False)
    is_skirt = opts.get("skirt", False)
    is_dress = opts.get("is_dress", False)
    zombie_skin = opts.get("zombie_skin", False)
    shoe_col = opts.get("shoe")
    keep_club_gold = opts.get("gold_club", False)

    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            if a < 16:
                continue

            if remove_club and is_club_pixel(pose, x, y, r, g, b):
                px[x, y] = (0, 0, 0, 0)
                continue

            # Optional gold clubhead for Al Czervik
            if keep_club_gold and pose == "backswing" and y < 78 and x > 268 and r > 70 and r - b > 15:
                px[x, y] = tint_preserve_lum(r, g, b, (238, 194, 48), 115.0, 1.0)
                continue

            # Very dark outline pixels preserved (lightly warmed/cooled)
            l = lum(r, g, b)
            sat = max(r, g, b) - min(r, g, b)
            if l < 36 and sat < 40:
                continue

            # 1. Head region: visor/cap & hair
            if y <= head_ymax:
                if hat_col and sat < 34 and r > 145 and g > 145 and b > 145:
                    # Exclude teeth/eye whites (narrow zone in face)
                    is_face_white = (pose == "ready" and y > 78 and x > 248 and x < 278) or \
                                    (pose == "backswing" and y > 152 and x > 278 and x < 312) or \
                                    (pose == "celebrate" and y > 154 and x > 242 and x < 276)
                    if not is_face_white:
                        nr, ng, nb = tint_preserve_lum(r, g, b, hat_col, 218.0, 1.15)
                        px[x, y] = (nr, ng, nb, a)
                        continue
                if hair_col and y < head_ymax - 12 and r > g > b and r - b > 22 and l < 145:
                    nr, ng, nb = tint_preserve_lum(r, g, b, hair_col, 92.0, 1.05)
                    px[x, y] = (nr, ng, nb, a)
                    continue

            # 2. Shirt / Torso (high-sat red polo pixels)
            is_red_shirt = (y >= shirt_ymin and y <= shirt_ymax and
                            r > 105 and r - g > 38 and r - b > 42)
            # Also catch darker shaded fold reds in shirt
            is_dark_red = (y >= shirt_ymin and y <= shirt_ymax and
                           r > 72 and r > g * 1.45 and r > b * 1.45 and sat > 30)
            if shirt_fn and (is_red_shirt or is_dark_red):
                # Exclude sunlit cheek/ear skin in upper head overlap
                if not (pose == "ready" and y < 108 and x > 235 and x < 285 and g > 125 and r - g < 72):
                    target = shirt_fn(x, y, r, g, b) if callable(shirt_fn) else shirt_fn
                    nr, ng, nb = tint_preserve_lum(r, g, b, target, 112.0, 1.02)
                    px[x, y] = (nr, ng, nb, a)
                    continue

            # 3. Pants / Shorts / Skirt / Dress
            is_khaki = (y >= pants_ymin and y <= pants_ymax and
                        r > 88 and g > 76 and r >= g and g >= b and
                        (r - b) > 16 and (r - g) < 52 and sat < 95)
            # Also include darker khaki seam creases
            if is_khaki and y > pants_ymin + 14:
                if is_dress and y < shorts_y + 38:
                    target = shirt_fn(x, y, r, g, b) if callable(shirt_fn) else shirt_fn
                    nr, ng, nb = tint_preserve_lum(r, g, b, target, 155.0, 1.0)
                    px[x, y] = (nr, ng, nb, a)
                    continue
                if is_skirt and y < shorts_y:
                    nr, ng, nb = tint_preserve_lum(r, g, b, (242, 240, 232), 165.0, 1.05)
                    px[x, y] = (nr, ng, nb, a)
                    continue
                if (is_shorts or is_skirt or is_dress) and y >= shorts_y:
                    if y >= shoe_ymin - 24:
                        # Crisp white athletic socks
                        nr, ng, nb = tint_preserve_lum(r, g, b, (238, 238, 242), 168.0, 0.95)
                    else:
                        skin_base = (224, 178, 142)
                        if zombie_skin:
                            skin_base = (138, 168, 128)
                        elif skin_shift:
                            skin_base = (clamp8(skin_base[0] + skin_shift[0]),
                                         clamp8(skin_base[1] + skin_shift[1]),
                                         clamp8(skin_base[2] + skin_shift[2]))
                        nr, ng, nb = tint_preserve_lum(r, g, b, skin_base, 168.0, 0.95)
                    px[x, y] = (nr, ng, nb, a)
                    continue
                if pants_fn:
                    target = pants_fn(x, y, r, g, b) if callable(pants_fn) else pants_fn
                    nr, ng, nb = tint_preserve_lum(r, g, b, target, 158.0, 1.05)
                    px[x, y] = (nr, ng, nb, a)
                    continue

            # 4. Shoes tint
            if shoe_col and y >= shoe_ymin and sat < 55 and l > 80:
                nr, ng, nb = tint_preserve_lum(r, g, b, shoe_col, 175.0, 1.05)
                px[x, y] = (nr, ng, nb, a)
                continue

            # 5. Skin tone / Zombie tint
            is_skin = (r > 135 and g > 95 and b > 65 and r > g > b and
                       (r - g) >= 16 and (r - g) <= 78 and (g - b) >= 10)
            if is_skin and (y < pants_ymin + 20 or y >= shorts_y):
                if zombie_skin:
                    nr, ng, nb = tint_preserve_lum(r, g, b, (132, 166, 118), 165.0, 1.05)
                    px[x, y] = (nr, ng, nb, a)
                elif skin_shift:
                    px[x, y] = (clamp8(r + skin_shift[0]), clamp8(g + skin_shift[1]), clamp8(b + skin_shift[2]), a)

    return im


def get_head_center(pose):
    if pose == "ready":
        return 260, 74
    elif pose == "backswing":
        return 292, 148
    return 258, 150


def draw_sunglasses(im, pose, color=(20, 26, 36), lens=(38, 62, 78)):
    d = ImageDraw.Draw(im)
    hx, hy = get_head_center(pose)
    if pose == "ready":
        d.polygon([(hx + 2, hy + 2), (hx + 26, hy + 0), (hx + 24, hy + 13), (hx + 4, hy + 12)], fill=lens, outline=color)
        d.line([(hx - 14, hy + 4), (hx + 4, hy + 6)], fill=color, width=3)
    elif pose == "backswing":
        d.polygon([(hx + 2, hy + 6), (hx + 24, hy + 8), (hx + 20, hy + 19), (hx + 2, hy + 16)], fill=lens, outline=color)
    else:
        d.polygon([(hx - 2, hy + 2), (hx + 22, hy + 1), (hx + 20, hy + 12), (hx + 0, hy + 12)], fill=lens, outline=color)
    return im


def draw_goggles(im, pose, frame_col=(188, 142, 48), lens_col=(72, 224, 240)):
    d = ImageDraw.Draw(im)
    hx, hy = get_head_center(pose)
    gy = hy - 14
    d.rectangle([hx - 22, gy + 4, hx + 28, gy + 12], fill=(64, 44, 24))
    for ox in (0, 18):
        d.ellipse([hx - 6 + ox, gy - 4, hx + 14 + ox, gy + 16], fill=frame_col, outline=(85, 58, 18), width=2)
        d.ellipse([hx - 2 + ox, gy, hx + 10 + ox, gy + 12], fill=lens_col)
        d.ellipse([hx + ox, gy + 2, hx + 4 + ox, gy + 6], fill=(220, 255, 255))
    return im


def draw_bucket_hat(im, pose, col=(108, 122, 74)):
    d = ImageDraw.Draw(im)
    hx, hy = get_head_center(pose)
    dk = (max(0, col[0] - 34), max(0, col[1] - 34), max(0, col[2] - 28))
    lt = (min(255, col[0] + 22), min(255, col[1] + 22), min(255, col[2] + 18))
    # Crown
    d.rounded_rectangle([hx - 26, hy - 34, hx + 24, hy - 6], radius=12, fill=col, outline=dk, width=3)
    d.line([(hx - 22, hy - 14), (hx + 22, hy - 14)], fill=dk, width=4)
    # Floppy brim
    d.polygon([
        (hx - 46, hy - 2), (hx - 24, hy - 14), (hx + 26, hy - 14),
        (hx + 46, hy - 4), (hx + 28, hy + 2), (hx - 28, hy + 2)
    ], fill=lt, outline=dk)
    return im


def draw_straw_sunhat(im, pose, brim=(236, 206, 134), ribbon=(205, 58, 48)):
    d = ImageDraw.Draw(im)
    hx, hy = get_head_center(pose)
    dk = (162, 128, 66)
    d.ellipse([hx - 54, hy - 20, hx + 56, hy + 4], fill=brim, outline=dk, width=3)
    d.rounded_rectangle([hx - 26, hy - 38, hx + 24, hy - 8], radius=12, fill=brim, outline=dk, width=3)
    d.rectangle([hx - 25, hy - 16, hx + 23, hy - 8], fill=ribbon)
    return im


def draw_yacht_cap(im, pose):
    d = ImageDraw.Draw(im)
    hx, hy = get_head_center(pose)
    d.ellipse([hx - 28, hy - 32, hx + 28, hy - 4], fill=(208, 38, 36), outline=(120, 18, 18), width=3)
    d.rectangle([hx - 26, hy - 14, hx + 26, hy - 7], fill=(240, 206, 70))
    d.polygon([(hx - 6, hy - 8), (hx + 34, hy - 10), (hx + 40, hy - 2), (hx + 4, hy + 2)], fill=(28, 32, 42))
    return im


def draw_backwards_cap(im, pose, col=(208, 42, 42)):
    d = ImageDraw.Draw(im)
    hx, hy = get_head_center(pose)
    dk = (max(0, col[0] - 50), max(0, col[1] - 50), max(0, col[2] - 50))
    d.ellipse([hx - 28, hy - 30, hx + 26, hy - 2], fill=col, outline=dk, width=3)
    d.polygon([(hx - 50, hy - 8), (hx - 20, hy - 14), (hx - 14, hy - 2), (hx - 46, hy + 2)], fill=dk)
    return im


def draw_golf_bag(im, bag_col=(36, 98, 54), trim_col=(228, 212, 168), pose="ready"):
    """Composite a detailed shaded leather tour golf bag slung behind the caddy's shoulder."""
    bag = Image.new("RGBA", im.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(bag)
    dk = (max(0, bag_col[0] - 32), max(0, bag_col[1] - 32), max(0, bag_col[2] - 32))
    lt = (min(255, bag_col[0] + 30), min(255, bag_col[1] + 30), min(255, bag_col[2] + 24))

    # Club heads poking out of top right/left
    if pose == "celebrate":
        bx, by = 186, 200
        ang = -24
    else:
        bx, by = 196, 178
        ang = -28

    tmp = Image.new("RGBA", (220, 320), (0, 0, 0, 0))
    td = ImageDraw.Draw(tmp)
    # Clubs
    clubs = [(66, 18, 92, 92, True), (90, 12, 98, 92, False), (114, 24, 108, 92, True), (132, 36, 118, 92, False)]
    for cx0, cy0, cx1, cy1, is_wood in clubs:
        td.line([(cx0, cy0), (cx1, cy1)], fill=(195, 202, 212), width=5)
        if is_wood:
            td.ellipse([cx0 - 14, cy0 - 10, cx0 + 14, cy0 + 10], fill=(112, 66, 36), outline=(42, 24, 14), width=2)
        else:
            td.polygon([(cx0 - 12, cy0 - 4), (cx0 + 10, cy0 - 8), (cx0 + 12, cy0 + 6), (cx0 - 8, cy0 + 8)],
                       fill=(218, 224, 232), outline=(55, 60, 68))

    # Bag body
    td.rounded_rectangle([62, 86, 146, 286], radius=24, fill=bag_col, outline=dk, width=4)
    # Highlight stripe
    td.rounded_rectangle([74, 98, 96, 272], radius=10, fill=lt)
    # Leather collar & pockets
    td.rounded_rectangle([58, 82, 150, 106], radius=10, fill=trim_col, outline=dk, width=3)
    td.rounded_rectangle([70, 168, 138, 244], radius=14, fill=dk, outline=trim_col, width=3)
    td.line([(74, 198), (134, 198)], fill=trim_col, width=3)
    # Bottom base rim
    td.rounded_rectangle([62, 266, 146, 290], radius=10, fill=(46, 48, 52), outline=(22, 24, 26), width=2)
    rot = tmp.rotate(ang, resample=Image.Resampling.BICUBIC, expand=True)
    bag.alpha_composite(rot, (bx - rot.width // 2, by - rot.height // 2))

    # Place bag behind character, then draw strap across torso
    out = bag.copy()
    out.alpha_composite(im)
    sd = ImageDraw.Draw(out)
    sd.line([(212, 128), (272, 222)], fill=trim_col, width=9)
    sd.line([(212, 128), (272, 222)], fill=dk, width=3)
    return out


def make_walking_danny(ready_img, celeb_img):
    """Distinct walking stride: upper body of ready tilted subtly + dynamic striding legs from celebrate."""
    out = Image.new("RGBA", (WORK_SIZE, WORK_SIZE), (0, 0, 0, 0))
    # Legs from celebrate (y >= 286) shifted up to match ready waist (~228)
    legs = celeb_img.crop((0, 286, WORK_SIZE, WORK_SIZE))
    legs_shifted = Image.new("RGBA", (WORK_SIZE, WORK_SIZE), (0, 0, 0, 0))
    legs_shifted.alpha_composite(legs, (0, 226))
    # Upper body from ready (y < 238) tilted 4 deg forward
    torso = ready_img.crop((0, 0, WORK_SIZE, 238))
    torso_canvas = Image.new("RGBA", (WORK_SIZE, WORK_SIZE), (0, 0, 0, 0))
    torso_canvas.alpha_composite(torso, (0, 0))
    torso_rot = torso_canvas.rotate(-3.5, center=(256, 220), resample=Image.Resampling.BICUBIC)
    out.alpha_composite(legs_shifted)
    out.alpha_composite(torso_rot)
    # Keep trailing hand & club slightly tilted
    return out


def draw_bib_patch(im, pose, num_txt="12", trim=(34, 122, 62)):
    d = ImageDraw.Draw(im)
    cx, cy = (256, 158) if pose == "ready" else ((254, 212) if pose == "backswing" else (256, 238))
    d.rounded_rectangle([cx - 24, cy - 18, cx + 24, cy + 20], radius=6, fill=(246, 246, 242), outline=trim, width=4)
    d.text((cx - 12, cy - 8), num_txt, fill=(32, 36, 42))
    return im


def draw_prop_glow_staff(im, x0, y0, x1, y1, shaft_col, glow_col):
    glow = Image.new("RGBA", im.size, (0, 0, 0, 0))
    gd = ImageDraw.Draw(glow)
    gd.line([(x0, y0), (x1, y1)], fill=(*glow_col, 190), width=16)
    glow = glow.filter(ImageFilter.GaussianBlur(5))
    im.alpha_composite(glow)
    d = ImageDraw.Draw(im)
    d.line([(x0, y0), (x1, y1)], fill=(*shaft_col, 255), width=8)
    d.ellipse([x1 - 12, y1 - 12, x1 + 12, y1 + 12], fill=(255, 255, 255, 255), outline=(*glow_col, 255), width=4)
    return im


def draw_prop_dynamite(im, cx, cy):
    d = ImageDraw.Draw(im)
    for ox in (-12, 0, 12):
        d.rounded_rectangle([cx + ox - 6, cy - 28, cx + ox + 6, cy + 22], radius=4, fill=(208, 36, 32), outline=(92, 14, 14), width=2)
    d.rectangle([cx - 20, cy - 10, cx + 20, cy - 2], fill=(42, 42, 46))
    d.rectangle([cx - 20, cy + 6, cx + 20, cy + 14], fill=(42, 42, 46))
    # Yellow fuses & sparks
    d.line([(cx, cy - 28), (cx + 18, cy - 48)], fill=(238, 206, 82), width=4)
    d.ellipse([cx + 12, cy - 56, cx + 28, cy - 40], fill=(255, 224, 64))
    d.ellipse([cx + 16, cy - 52, cx + 24, cy - 44], fill=(255, 255, 230))
    return im


def draw_prop_hose(im, x0, y0, x1, y1):
    d = ImageDraw.Draw(im)
    d.line([(x0 - 44, y0 + 82), (x0 - 10, y0 + 38), (x0 + 10, y0), (x1, y1)], fill=(38, 124, 58), width=12)
    d.line([(x0 - 44, y0 + 82), (x0 - 10, y0 + 38), (x0 + 10, y0), (x1, y1)], fill=(78, 178, 96), width=4)
    # Brass nozzle
    d.polygon([(x1 - 6, y1 - 10), (x1 + 26, y1 - 6), (x1 + 26, y1 + 8), (x1 - 6, y1 + 10)],
              fill=(232, 188, 54), outline=(112, 82, 22))
    return im


def draw_prop_iced_drink(im, cx, cy):
    d = ImageDraw.Draw(im)
    d.polygon([(cx - 12, cy - 26), (cx + 12, cy - 26), (cx + 8, cy + 8), (cx - 8, cy + 8)],
              fill=(235, 198, 72), outline=(64, 48, 28))
    d.rectangle([cx - 12, cy - 28, cx + 12, cy - 22], fill=(248, 248, 252))
    d.line([(cx + 3, cy - 24), (cx + 12, cy - 44)], fill=(224, 46, 46), width=4)
    return im


def draw_prop_chainsaw_and_shotgun(im):
    d = ImageDraw.Draw(im)
    # Red chainsaw on left arm/hand (~184, 260)
    d.rounded_rectangle([136, 232, 204, 276], radius=8, fill=(214, 34, 28), outline=(72, 14, 14), width=3)
    d.rectangle([152, 222, 188, 234], fill=(42, 46, 52))
    d.polygon([(140, 246), (68, 266), (72, 284), (144, 270)], fill=(198, 206, 214), outline=(42, 46, 52))
    for i in range(6):
        tx = 76 + i * 11
        d.ellipse([tx, 252 - i * 2, tx + 5, 258 - i * 2], fill=(240, 244, 248))
    # Double-barrel shotgun on right hand (~326, 268)
    d.line([(298, 232), (376, 178)], fill=(68, 72, 78), width=12)
    d.line([(298, 232), (376, 178)], fill=(138, 146, 158), width=4)
    d.line([(278, 246), (308, 226)], fill=(122, 72, 36), width=12)
    # Brown leather shoulder harness
    d.line([(212, 128), (274, 226)], fill=(112, 62, 30), width=10)
    d.line([(296, 130), (232, 226)], fill=(112, 62, 30), width=10)
    return im


def make_bev_cart(cart_std, blonde_bust):
    im = cart_std.copy()
    w, h = im.size
    px = im.load()
    # Replace beige canopy top with classic red & white striped beverage awning
    for y in range(110, 216):
        for x in range(136, 372):
            r, g, b, a = px[x, y]
            if a < 64:
                continue
            # Canopy beige pixels
            if r > 170 and g > 155 and b > 105 and r - b > 18 and r - b < 95:
                stripe = ((x - y // 2) // 22) % 2
                col = (214, 38, 42) if stripe == 0 else (248, 246, 242)
                px[x, y] = (*tint_preserve_lum(r, g, b, col, 205.0, 1.0), a)

    # Composite chrome ice cooler on back seat / bag rack
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([120, 210, 186, 272], radius=8, fill=(214, 222, 232), outline=(62, 70, 82), width=4)
    d.rectangle([120, 210, 186, 226], fill=(212, 38, 42), outline=(92, 16, 16), width=3)
    d.text((130, 238), "ICE", fill=(32, 68, 122))

    # Seat smiling blonde attendant INSIDE driver bay under awning
    att = blonde_bust.resize((96, 96), Image.Resampling.LANCZOS)
    im.alpha_composite(att, (194, 174))
    # Redraw front awning valance edge over top of attendant so she sits underneath it
    d.line([(162, 198), (272, 212)], fill=(214, 38, 42), width=6)
    d.line([(272, 212), (356, 178)], fill=(248, 246, 242), width=5)
    return im


def make_ranger_cart(cart_vip, officer_bust):
    im = cart_vip.copy()
    w, h = im.size
    px = im.load()
    # Recolor maroon VIP body to crisp navy patrol livery + white roof
    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            if a < 64:
                continue
            if r > 90 and r - g > 38 and r - b > 30:
                px[x, y] = (*tint_preserve_lum(r, g, b, (28, 56, 124), 108.0, 1.08), a)
            elif y < 228 and r > 175 and g > 165 and b > 120 and r - b > 16:
                px[x, y] = (*tint_preserve_lum(r, g, b, (242, 245, 250), 210.0, 1.0), a)

    # Seat khaki-uniformed ranger driver INSIDE cab under roof
    drv = officer_bust.resize((92, 92), Image.Resampling.LANCZOS)
    im.alpha_composite(drv, (218, 176))
    d = ImageDraw.Draw(im)
    # Redraw white roof front edge over driver's head so he sits inside cab
    d.line([(148, 170), (278, 218)], fill=(242, 245, 250), width=8)
    d.line([(278, 218), (352, 188)], fill=(224, 228, 236), width=6)

    # Red & blue police strobe lightbar mounted cleanly on roof
    d.rounded_rectangle([226, 152, 294, 172], radius=5, fill=(38, 42, 50), outline=(18, 20, 26), width=2)
    d.rounded_rectangle([230, 155, 258, 169], radius=4, fill=(248, 38, 38))
    d.rounded_rectangle([262, 155, 290, 169], radius=4, fill=(38, 128, 252))
    return im


def stripe_fn(c1, c2, period=16):
    def fn(x, y, r, g, b):
        return c1 if ((y // period) % 2 == 0) else c2
    return fn


def plaid_fn(c1, c2, c3, period=18):
    def fn(x, y, r, g, b):
        sx = (x // period) % 2
        sy = (y // period) % 2
        if sx and sy:
            return c3
        return c1 if sx else c2
    return fn


def checker_fn(c1, c2, period=16):
    def fn(x, y, r, g, b):
        return c1 if (((x // period) + (y // period)) % 2 == 0) else c2
    return fn


def vest_fn(vest_col, inner_col, pose="ready"):
    cx = 256 if pose == "ready" else (254 if pose == "backswing" else 258)
    def fn(x, y, r, g, b):
        if abs(x - cx) < 20:
            return inner_col
        return vest_col
    return fn


def make_bust(char_img):
    # Crop upper torso + head (cleanly without legs)
    crop = char_img.crop((145, 22, 365, 228))
    return crop


def save(im, name):
    path = os.path.join(OUT_SRC_DIR, name)
    im.save(path)


def main():
    os.makedirs(OUT_SRC_DIR, exist_ok=True)
    print("Loading & chroma-keying 5 Nano Banana master renders...")
    m_ready = load_master("ready")
    m_back = load_master("backswing")
    m_celeb = load_master("celebrate")
    m_cart = load_master("cart_std")
    m_vip = load_master("cart_vip")

    # 1. Golfer Danny (4 poses)
    print("Building Danny 0..3...")
    save(m_ready, "danny_0.png")
    save(m_back, "danny_1.png")
    save(m_celeb, "danny_2.png")
    danny_walk = make_walking_danny(m_ready, m_celeb)
    save(danny_walk, "danny_3.png")

    # 2. Player Caddies (4 distinct caddies with tour golf bags)
    print("Building Caddy 0..3...")
    c0 = restyle_character(m_ready, "ready", dict(
        shirt=(240, 242, 240), pants=(198, 178, 134), hat=(34, 112, 58),
        shorts=True, remove_club=True
    ))
    c0 = draw_bib_patch(c0, "ready", "12", (34, 112, 58))
    c0 = draw_golf_bag(c0, (32, 98, 54), (234, 218, 172), "ready")
    save(c0, "caddy_0.png")

    c1 = restyle_character(danny_walk, "ready", dict(
        shirt=(238, 240, 245), pants=(42, 62, 104), hat=(198, 172, 128),
        shorts=True, remove_club=True, skin_shift=(10, 4, -4), hair=(52, 38, 26)
    ))
    c1 = draw_golf_bag(c1, (164, 116, 66), (36, 56, 98), "ready")
    save(c1, "caddy_1.png")

    c2 = restyle_character(m_ready, "ready", dict(
        shirt=stripe_fn((116, 174, 224), (236, 242, 248), 14),
        pants=(176, 162, 126), hair=(188, 190, 194), remove_club=True, skin_shift=(-4, -4, -4)
    ))
    c2 = draw_bucket_hat(c2, "ready", (184, 176, 148))
    c2 = draw_golf_bag(c2, (112, 72, 42), (222, 198, 148), "ready")
    save(c2, "caddy_2.png")

    c3 = restyle_character(m_celeb, "celebrate", dict(
        shirt=(240, 242, 240), pants=(192, 174, 134), hat=(204, 42, 38),
        remove_club=True, hair=(78, 52, 32)
    ))
    c3 = draw_bib_patch(c3, "celebrate", "7", (204, 42, 38))
    c3 = draw_golf_bag(c3, (34, 102, 58), (234, 222, 180), "celebrate")
    save(c3, "caddy_3.png")

    # 3. AI Rival Golfers (4 distinct Bushwood country-club icons keeping clubs!)
    print("Building Rival 0..3...")
    r0 = restyle_character(m_ready, "ready", dict(
        shirt=(242, 245, 248), pants=(222, 214, 186), hat=(32, 118, 62), hair=(72, 50, 34)
    ))
    r0 = draw_sunglasses(r0, "ready")
    save(r0, "rival_0.png")  # Ty Webb

    r1 = restyle_character(m_ready, "ready", dict(
        shirt=(28, 48, 92), pants=plaid_fn((188, 42, 38), (38, 104, 58), (24, 34, 48), 18),
        hair=(198, 200, 204), shoe=(48, 44, 42)
    ))
    r1 = draw_yacht_cap(r1, "ready")
    # Gold blazer buttons
    d_r1 = ImageDraw.Draw(r1)
    for by in (152, 174, 196):
        d_r1.ellipse([252, by - 4, 260, by + 4], fill=(238, 198, 54))
    save(r1, "rival_1.png")  # Judge Smails

    r2 = restyle_character(m_back, "backswing", dict(
        shirt=checker_fn((244, 208, 42), (222, 78, 32), 18),
        pants=plaid_fn((44, 146, 68), (232, 216, 86), (32, 86, 48), 18),
        hat=(244, 208, 42), hair=(92, 68, 46), gold_club=True
    ))
    save(r2, "rival_2.png")  # Al Czervik

    r3 = restyle_character(m_ready, "ready", dict(
        shirt=(238, 118, 86), skirt=True, hair=(226, 186, 98),
        skin_shift=(6, 4, 4)
    ))
    r3 = draw_straw_sunhat(r3, "ready", (242, 232, 198), (238, 118, 86))
    save(r3, "rival_3.png")  # Lacey Underall

    # 4. Gallery Spectators (4 distinct fans, no clubs)
    print("Building Spectator 0..3...")
    s0 = restyle_character(m_ready, "ready", dict(
        shirt=(86, 168, 232), pants=(198, 182, 144), hat=(242, 244, 246),
        shorts=True, remove_club=True
    ))
    s0 = draw_sunglasses(s0, "ready")
    save(s0, "spec_0.png")

    s1 = restyle_character(m_ready, "ready", dict(
        shirt=(244, 206, 64), is_dress=True, shorts_y=338,
        hair=(228, 188, 94), remove_club=True, skin_shift=(4, 4, 4)
    ))
    s1 = draw_straw_sunhat(s1, "ready", (234, 198, 118), (64, 148, 212))
    s1 = draw_prop_iced_drink(s1, 314, 244)
    save(s1, "spec_1.png")

    s2 = restyle_character(m_ready, "ready", dict(
        shirt=stripe_fn((188, 46, 52), (242, 240, 234), 14),
        pants=(212, 198, 164), hat=(36, 52, 88), remove_club=True
    ))
    # Navy sweater tied over shoulders
    d_s2 = ImageDraw.Draw(s2)
    d_s2.rounded_rectangle([198, 102, 312, 134], radius=14, fill=(32, 52, 92), outline=(18, 28, 52), width=3)
    save(s2, "spec_2.png")

    s3 = restyle_character(m_celeb, "celebrate", dict(
        shirt=vest_fn((38, 108, 62), (240, 238, 228), "celebrate"),
        pants=(236, 236, 232), hair=(194, 196, 202), remove_club=True
    ))
    s3 = draw_straw_sunhat(s3, "celebrate", (222, 206, 166), (48, 62, 46))
    save(s3, "spec_3.png")

    # 5. Caddy Shack Teenagers (4 realistic 1980s kids, fighting poses!)
    print("Building Shack Kids 0..3...")
    k0 = restyle_character(m_ready, "ready", dict(
        shirt=(214, 48, 46), pants=(66, 98, 152), remove_club=True, shoe=(228, 228, 232)
    ))
    k0 = draw_backwards_cap(k0, "ready", (206, 42, 42))
    save(k0, "shack_kid_0.png")

    k1 = restyle_character(m_back, "backswing", dict(
        shirt=vest_fn((46, 68, 112), (236, 236, 238), "backswing"),
        pants=(82, 116, 164), remove_club=True, hat=(42, 46, 54), shoe=(234, 234, 238)
    ))
    # Raised clenched scuffle fists
    dk1 = ImageDraw.Draw(k1)
    dk1.ellipse([162, 134, 192, 164], fill=(236, 188, 152), outline=(82, 46, 28), width=3)
    dk1.ellipse([192, 146, 220, 174], fill=(236, 188, 152), outline=(82, 46, 28), width=3)
    save(k1, "shack_kid_1.png")

    k2 = restyle_character(m_ready, "ready", dict(
        shirt=(242, 242, 238), pants=(188, 172, 132), hat=(42, 128, 64),
        shorts=True, remove_club=True
    ))
    save(k2, "shack_kid_2.png")

    k3 = restyle_character(m_celeb, "celebrate", dict(
        shirt=(38, 88, 188), pants=(62, 92, 146), hat=(224, 192, 46),
        remove_club=True, shoe=(234, 234, 238)
    ))
    save(k3, "shack_kid_3.png")

    # 6. Burning Man Festival-Goers (4 realistic desert burners — NO magenta/pink!)
    print("Building Festival Goers 0..3...")
    f0 = restyle_character(m_ready, "ready", dict(
        shirt=vest_fn((32, 198, 206), (222, 198, 158), "ready"),
        pants=(176, 154, 118), shorts=True, hat=(88, 68, 48), remove_club=True, shoe=(112, 78, 48)
    ))
    f0 = draw_goggles(f0, "ready", (196, 148, 48), (64, 244, 255))
    f0 = draw_prop_glow_staff(f0, 192, 290, 166, 92, (112, 82, 48), (48, 250, 255))
    save(f0, "festival_0.png")

    f1 = restyle_character(m_celeb, "celebrate", dict(
        shirt=stripe_fn((238, 122, 34), (242, 192, 48), 16),
        pants=(54, 98, 112), hat=(36, 196, 196), remove_club=True,
        hair=(212, 162, 76), shoe=(106, 68, 38)
    ))
    f1 = draw_sunglasses(f1, "celebrate", (196, 148, 48), (248, 168, 42))
    f1 = draw_prop_glow_staff(f1, 316, 134, 348, 62, (242, 168, 42), (255, 210, 48))
    save(f1, "festival_1.png")

    f2 = restyle_character(m_back, "backswing", dict(
        shirt=vest_fn((52, 56, 62), (144, 242, 54), "backswing"),
        pants=(48, 52, 58), hat=(144, 242, 54), remove_club=True, shoe=(42, 44, 48)
    ))
    f2 = draw_sunglasses(f2, "backswing", (28, 32, 36), (138, 248, 72))
    f2 = draw_prop_glow_staff(f2, 164, 152, 118, 76, (90, 232, 54), (144, 255, 64))
    save(f2, "festival_2.png")

    f3 = restyle_character(m_ready, "ready", dict(
        shirt=(236, 224, 194), pants=(156, 134, 102), hat=(214, 52, 42),
        remove_club=True, shoe=(118, 86, 54)
    ))
    f3 = draw_goggles(f3, "ready", (176, 132, 46), (252, 186, 58))
    # Wooden playa walking staff
    df3 = ImageDraw.Draw(f3)
    df3.line([(182, 456), (168, 88)], fill=(124, 84, 44), width=10)
    df3.ellipse([156, 76, 180, 100], fill=(48, 224, 212), outline=(92, 62, 32), width=3)
    save(f3, "festival_3.png")

    # 7. Carl Spackler Greenskeeper (4 poses)
    print("Building Carl Spackler 0..3...")
    carl_opts = dict(
        pants=(108, 92, 66), hair=(92, 72, 52), remove_club=True,
        skin_shift=(-6, -8, -10), shoe=(56, 44, 34)
    )
    cl0 = restyle_character(m_ready, "ready", dict(
        shirt=vest_fn((88, 104, 64), (218, 214, 200), "ready"), **carl_opts
    ))
    cl0 = draw_bucket_hat(cl0, "ready", (102, 118, 72))
    save(cl0, "carl_0.png")

    cl1 = restyle_character(m_back, "backswing", dict(
        shirt=vest_fn((88, 104, 64), (218, 214, 200), "backswing"), **carl_opts
    ))
    cl1 = draw_bucket_hat(cl1, "backswing", (102, 118, 72))
    cl1 = draw_prop_dynamite(cl1, 204, 208)
    save(cl1, "carl_1.png")

    cl2 = restyle_character(m_ready, "ready", dict(
        shirt=vest_fn((88, 104, 64), (218, 214, 200), "ready"), **carl_opts
    ))
    cl2 = draw_bucket_hat(cl2, "ready", (102, 118, 72))
    cl2 = draw_prop_hose(cl2, 294, 222, 356, 206)
    save(cl2, "carl_2.png")

    cl3 = restyle_character(m_celeb, "celebrate", dict(
        shirt=vest_fn((88, 104, 64), (218, 214, 200), "celebrate"), **carl_opts
    ))
    cl3 = draw_bucket_hat(cl3, "celebrate", (102, 118, 72))
    save(cl3, "carl_3.png")

    # 8. Special Characters: Bev Cart, Ranger Cart, Ash Williams, Zombie
    print("Building Bev Cart, Ranger, Ash, Zombie...")
    blonde_bust = make_bust(s1)
    save(make_bev_cart(m_cart, blonde_bust), "bev_cart.png")

    officer = restyle_character(m_ready, "ready", dict(
        shirt=(166, 152, 112), hat=(96, 82, 56), remove_club=True
    ))
    officer = draw_sunglasses(officer, "ready")
    save(make_ranger_cart(m_vip, make_bust(officer)), "ranger.png")

    ash = restyle_character(m_ready, "ready", dict(
        shirt=(84, 146, 212), pants=(128, 114, 88), hair=(64, 44, 28),
        hat=(64, 44, 28), remove_club=True, shoe=(44, 34, 26)
    ))
    ash = draw_prop_chainsaw_and_shotgun(ash)
    save(ash, "ash.png")

    zombie = restyle_character(m_celeb, "celebrate", dict(
        shirt=(58, 62, 68), pants=(46, 48, 56), zombie_skin=True,
        hair=(48, 52, 46), hat=(52, 58, 48), remove_club=True, shoe=(38, 36, 36)
    ))
    dz = ImageDraw.Draw(zombie)
    dz.ellipse([256, 154, 264, 162], fill=(248, 244, 62))
    dz.ellipse([268, 154, 276, 162], fill=(248, 244, 62))
    save(zombie, "zombie.png")

    print(f"Done! Saved 32 realistic master PNGs to {OUT_SRC_DIR}")


if __name__ == "__main__":
    main()
