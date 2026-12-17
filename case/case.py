"""
Корпус годинника "кубик", версія 2: окрема лицьова панель.

Деталі:
  shell.stl  — корпус-"стакан", відкритий спереду. Ззаду USB-C, згори віконце діода й решітка базера,
               на дні ложементи батареї. Друк: задньою стінкою донизу.
  front.stl  — лицьова панель з вікном під скло, стійками для притискачів і бортиком,
               що заходить у корпус. Друк: лицем донизу.
  clamp.stl  — планка-притискач екрана (потрібно 2 шт). Друк: пласкою стороною донизу.

Збирання: екран кладеться в панель, притискається двома планками (4 саморізи M2),
решта електроніки — в корпус, панель вставляється спереду і кріпиться 2 саморізами M2 знизу.

Запуск:  python case/case.py   (потрібно: pip install manifold3d trimesh)
Осі: X — ширина (зліва направо, якщо дивитись спереду), Y — глибина (0 = лице, + назад), Z — висота.
"""
import os
from manifold3d import Manifold, CrossSection, set_circular_segments
import trimesh

set_circular_segments(64)

# ---------- Параметри ----------
T = 2.0                      # товщина стінок
TOL = 0.3                    # зазор між деталями, що вставляються одна в одну
R = 3.0                      # радіус заокруглення ребер

# Екран (плата 62 x 37.2 x 5.6, скло 42.9 x 33.4)
SCR_W, SCR_H, SCR_T = 62.0, 37.2, 5.6
GL_W, GL_H = 42.9, 33.4
GL_LEFT, GL_BOTTOM = 6.7, 1.5        # відступ скла від лівого і нижнього краю плати (дивлячись спереду)

# Батарея 18650 з привареними пелюстками
BAT_D, BAT_L = 18.6, 68.0

POST = 4.5                   # висота стійок притискача над і під платою
W_IN = BAT_L + 0.5           # внутрішня ширина: задає батарея
H_IN = SCR_H + 2 * (POST + 0.4)
W = W_IN + 2 * T
H = H_IN + 2 * T

# Глибина
POCKET = SCR_T + 0.4         # від задньої сторони лицьової панелі до притискача
CL_T = 3.0                   # товщина притискача
LIP = 6.0                    # глибина бортика панелі, що заходить у корпус
BACK_IN = 33.0               # від лиця до внутрішньої поверхні задньої стінки
D = BACK_IN + T              # загальна глибина

# Плата екрана: скло — по центру лиця
board_x = W / 2 - (GL_LEFT + GL_W / 2)
board_z = T + 0.4 + POST
glass_x = board_x + GL_LEFT
glass_z = board_z + GL_BOTTOM

# Притискачі: дві вертикальні планки
CL_XS = (board_x + SCR_W * 0.3, board_x + SCR_W * 0.7)
CL_W = 8.0
CL_PAD = 0.6                 # наскільки подушка притискача виступає за стійки (мм); більше — сильніше тисне
SCREW_PILOT = 1.6            # отвір під саморіз M2 у пластику
SCREW_CLEAR = 2.3            # прохідний отвір під M2

# Кріплення панелі до корпусу знизу
FIX_XS = (T + 8.0, W - T - 8.0)
FIX_Y = T + LIP / 2

# Батарея — одразу за притискачами
STACK = T + POCKET + CL_T    # до цієї глибини — панель з екраном
BAT_Y = STACK + 0.8 + BAT_D / 2
BAT_Z = T + 0.3 + BAT_D / 2

# Світлодіод (платка Ø11 x 2.7, кристал 4.8 x 4.8) і базер (Ø12 x 6) — під верхньою стінкою
LED_X, BUZ_X = W * 0.30, W * 0.68
TOP_Y = STACK + 10.0
LED_WIN = 5.0                # сторона ромба (≈7 мм по діагоналі); кристал не заходить у віконце

# Зарядна плата TP4057 (12.3 x 17.9 x 4.2) — на окремій полиці вгорі праворуч ззаду,
# подалі від батареї: вона гріється під час зарядки. Роз'єм USB-C — у задній стінці.
CHG_W, CHG_L, CHG_H = 12.3, 17.9, 4.2
SHELF_Z = H - T - 12.0                      # верх полиці (на неї лягає плата)
SHELF_T = 1.6
CHG_X0 = W - T - 0.5 - CHG_W                # плата притиснута до правої стінки
USB_W, USB_H = 10.0, 4.6                    # з запасом під штекер
USB_X = CHG_X0 + CHG_W / 2
USB_Z = SHELF_Z + 1.0 + 1.6                 # плата ~1 мм + половина висоти роз'єму

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "stl")


def box(x0, y0, z0, x1, y1, z1):
    return Manifold.cube([x1 - x0, y1 - y0, z1 - z0]).translate([x0, y0, z0])


def cyl_y(x, z, y0, y1, r):
    return Manifold.cylinder(y1 - y0, r).rotate([-90, 0, 0]).translate([x, y0, z])


def cyl_z(x, y, z0, z1, r, r2=None):
    return Manifold.cylinder(z1 - z0, r, r if r2 is None else r2).translate([x, y, z0])


def cyl_x(y, z, x0, x1, r):
    return Manifold.cylinder(x1 - x0, r).rotate([0, 90, 0]).translate([x0, y, z])


def rounded_rect(w, h, r):
    return CrossSection.square([w - 2 * r, h - 2 * r]).offset(r).translate([r, r])


def rbox(x0, y0, z0, w, d, h, r):
    """Брусок, у якого заокруглені ребра вздовж Y (дивлячись спереду — круглі кути)."""
    return Manifold.extrude(rounded_rect(w, h, r), d).rotate([90, 0, 0]).translate([x0, y0 + d, z0])


# ---------- Корпус ----------
def shell():
    s = rbox(0, T, 0, W, D - T, H, R)                     # передній край упирається в лицьову панель
    s -= box(T, T - 1, T, W - T, D - T, H - T)

    # Ложементи батареї (до задньої стінки — щоб друкувалось без підтримок)
    for xc in (T + 12, W - T - 12):
        cr = box(xc - 3, BAT_Y - BAT_D / 2, T, xc + 3, D - T, T + 8)
        cr -= cyl_x(BAT_Y, BAT_Z, xc - 4, xc + 4, BAT_D / 2 + 0.2)
        s += cr

    # Отвори знизу для кріплення лицьової панелі (з потаєм)
    for x in FIX_XS:
        s -= cyl_z(x, FIX_Y, -1, T + 1, SCREW_CLEAR / 2)
        s -= cyl_z(x, FIX_Y, -0.01, 1.2, 2.2, SCREW_CLEAR / 2)

    # Світлодіод: віконце + кільце-тримач
    # Віконце — ромб: у стінці, що під час друку стоїть вертикально, у нього немає країв "у повітрі"
    s -= Manifold.cube([LED_WIN, LED_WIN, T + 2], center=True).rotate([0, 0, 45]) \
        .translate([LED_X, TOP_Y, H - T / 2])
    s += cyl_z(LED_X, TOP_Y, H - T - 2.5, H - T, 6.7) - cyl_z(LED_X, TOP_Y, H - T - 3, H - T + 0.1, 5.75)
    # Заглиблення 1 мм у стінці над усією платкою — під резистор/конденсатор поруч із кристалом
    s -= cyl_z(LED_X, TOP_Y, H - T - 0.01, H - T + 1.0, 5.8)

    # Базер: отвори для звуку + кільце-тримач
    for dx, dy in [(0, 0), (3, 0), (-3, 0), (0, 3), (0, -3), (2.2, 2.2), (-2.2, 2.2), (2.2, -2.2), (-2.2, -2.2)]:
        s -= cyl_z(BUZ_X + dx, TOP_Y + dy, H - T - 1, H + 1, 0.75)
    s += cyl_z(BUZ_X, TOP_Y, H - T - 4, H - T, 7.3) - cyl_z(BUZ_X, TOP_Y, H - T - 4.5, H - T + 0.1, 6.25)

    # Полиця для зарядної плати: прикріплена до правої і задньої стінок
    sx0, sx1 = CHG_X0 - 1.6, W - T
    sy0 = D - T - CHG_L - 1.0
    s += box(sx0, sy0, SHELF_Z - SHELF_T, sx1, D - T, SHELF_Z)
    s += box(sx0, sy0, SHELF_Z, sx0 + 1.2, D - T, SHELF_Z + 1.5)          # бортик ліворуч від плати
    s += box(sx0, sy0, SHELF_Z, sx1, sy0 + 1.0, SHELF_Z + 1.5)             # упор спереду
    # Вентиляція над зарядною платою (верх) і поруч з нею (задня стінка)
    for i in range(3):
        for j in range(2):
            s -= cyl_z(CHG_X0 + 3 + i * 3.2, D - T - 5 - j * 6, H - T - 1, H + 1, 1.0)
    for i in range(3):
        s -= box(sx0 - 9 + i * 3, D - T - 1, SHELF_Z - 1, sx0 - 7.6 + i * 3, D + 1, SHELF_Z + 7)

    # USB-C ззаду
    usb = Manifold.extrude(rounded_rect(USB_W, USB_H, 1.4), T + 2).rotate([90, 0, 0]) \
        .translate([USB_X - USB_W / 2, D + 1, USB_Z - USB_H / 2])
    s -= usb
    return s


# ---------- Лицьова панель ----------
def front():
    f = rbox(0, 0, 0, W, T, H, R)

    # Вікно під скло + фаска спереду
    f -= box(glass_x - 0.2, -1, glass_z - 0.2, glass_x + GL_W + 0.2, T + 1, glass_z + GL_H + 0.2)
    big = CrossSection.square([GL_W + 2.0, GL_H + 2.0]).translate([-(GL_W + 2.0) / 2, -(GL_H + 2.0) / 2])
    cham = Manifold.extrude(big, 0.8, scale_top=[(GL_W + 0.4) / (GL_W + 2.0), (GL_H + 0.4) / (GL_H + 2.0)])
    f -= cham.rotate([-90, 0, 0]).translate([glass_x + GL_W / 2, -0.001, glass_z + GL_H / 2])

    # Бортик, що заходить у корпус: зверху, знизу і зліва (праворуч плата підходить майже до стінки)
    x0, x1 = T + TOL, W - T - TOL
    z0, z1 = T + TOL, H - T - TOL
    lip = box(x0, T, z0, x1, T + LIP, z0 + 1.2)                       # низ
    lip += box(x0, T, z1 - 1.2, x1, T + LIP, z1)                      # верх
    lip += box(x0, T, z0, x0 + 1.2, T + LIP, z1)                      # ліворуч
    f += lip

    # Стійки притискачів над і під платою
    for xc in CL_XS:
        for za, zb in ((z0, board_z - 0.2), (board_z + SCR_H + 0.2, z1)):
            post = box(xc - CL_W / 2, T, za, xc + CL_W / 2, T + POCKET, zb)
            f += post
            f -= cyl_y(xc, (za + zb) / 2, T + 1.5, T + POCKET + 0.1, SCREW_PILOT / 2)

    # Бобишки для кріплення до корпусу знизу
    for x in FIX_XS:
        f += box(x - 3.5, T, z0, x + 3.5, T + LIP, board_z - 0.3)     # не вище за низ плати екрана
        f -= cyl_z(x, FIX_Y, z0 - 0.1, board_z - 0.8, SCREW_PILOT / 2)
    return f


# ---------- Притискач ----------
def clamp(pad=None):
    pad = CL_PAD if pad is None else pad
    z0 = T + TOL
    z1 = H - T - TOL
    bar = box(-CL_W / 2, 0, z0, CL_W / 2, CL_T, z1)
    # подушка, що тисне на плату (плата трохи тонша за глибину стійок)
    bar += box(-CL_W / 2 + 1, -pad, board_z + 6, CL_W / 2 - 1, 0, board_z + SCR_H - 6)
    for za, zb in ((z0, board_z - 0.2), (board_z + SCR_H + 0.2, z1)):
        bar -= cyl_y(0, (za + zb) / 2, -1, CL_T + 1, SCREW_CLEAR / 2)
    return bar


def save(m, name):
    mesh = m.to_mesh()
    tm = trimesh.Trimesh(vertices=mesh.vert_properties[:, :3], faces=mesh.tri_verts, process=True)
    b = tm.bounds
    tm.apply_translation([-b[0][0], -b[0][1], -b[0][2]])
    os.makedirs(OUT, exist_ok=True)
    tm.export(os.path.join(OUT, name))
    e = tm.extents
    print(f"{name}: {e[0]:.1f} x {e[1]:.1f} x {e[2]:.1f} мм, герметичний: {tm.is_watertight}")


if __name__ == "__main__":
    print(f"Корпус зовні: {W:.1f} (ш) x {H:.1f} (в) x {D:.1f} (г) мм")
    save(shell().rotate([-90, 0, 0]), "shell.stl")   # задньою стінкою донизу
    save(front().rotate([90, 0, 0]), "front.stl")    # лицем донизу
    save(clamp().rotate([-90, 0, 0]), "clamp.stl")   # спинкою донизу
    # Набір для підбору: подушка на 1, 2 і 3 мм товща. На спинці стільки ж рисок, щоб не переплутати
    for extra in (1, 2, 3):
        c = clamp(CL_PAD + extra)
        for i in range(extra):
            c -= box(-3 + i * 2.2, CL_T - 0.4, board_z + 4, -2 + i * 2.2, CL_T + 1, board_z + 9)
        save(c.rotate([-90, 0, 0]), f"clamp_plus{extra}mm.stl")
