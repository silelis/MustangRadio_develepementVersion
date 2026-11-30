"""Rysunki koncepcyjne toru antenowego Si4689 (pkt 5, 16, 17, 18)."""
import os
import sys
import matplotlib
matplotlib.use("Agg")
import schemdraw
import schemdraw.elements as elm
from pypdf import PdfWriter

OUT = sys.argv[1] if len(sys.argv) > 1 else "."
os.makedirs(OUT, exist_ok=True)
schemdraw.config(fontsize=11, unit=2.5, bgcolor="white")

RED = "#c0392b"
BLUE = "#1f5fa8"
GREEN = "#1e8449"
GRAY = "#555555"


def title(d, text, sub=None, xy=(0, 2.2)):
    d += elm.Label().at(xy).label(text, fontsize=14, halign="left")
    if sub:
        d += elm.Label().at((xy[0], xy[1] - 0.6)).label(sub, fontsize=10, halign="left", color=GRAY)


def note(d, xy, text, color=GRAY, size=9.5):
    d += elm.Label().at(xy).label(text, fontsize=size, halign="left", valign="top", color=color)


def tvs_down(d, at, label, color=RED):
    d += elm.DiodeTVS().at(at).down().length(1.6).label(label, loc="bottom", fontsize=9).color(color)
    d += elm.Ground().color(color)


def phantom_feed(d, node, length_l=2.0):
    """Dławik w dół z węzła RF + węzeł A + SSR + R3 + JP1. Zwraca nic."""
    d += elm.Dot().at(node)
    L = elm.Inductor2(loops=3).at(node).down().length(length_l).color(GREEN) \
        .label("L 390 nH\nLQW18ANR39G80D", loc="bottom", fontsize=9)
    d += L
    d += (nA := elm.Dot().color(GREEN).label("węzeł A", loc="left", fontsize=9))
    d += elm.Capacitor().at(nA.center).down().length(1.6).color(GREEN).label("100 pF\nC0G", loc="bottom", fontsize=9)
    d += elm.Ground().color(GREEN)
    d += elm.Line().at(nA.center).right().length(1.6).color(GREEN)
    d += (n2 := elm.Dot().color(GREEN))
    d += elm.Capacitor().at(n2.center).down().length(1.6).color(GREEN).label("100 nF\nX7R", loc="bottom", fontsize=9)
    d += elm.Ground().color(GREEN)
    d += elm.Line().at(n2.center).right().length(2.4).color(GREEN)
    d += elm.Switch().right().length(2.0).color(GREEN).label("U5 SSR\nAB30S", loc="top", fontsize=9)
    d += elm.Resistor().right().length(2.0).color(GREEN).label("R3", loc="top", fontsize=9)
    d += elm.Line().right().length(0.6).color(GREEN)
    d += elm.Dot(open=True).color(GREEN).label("JP1\n5 V / 12 V", loc="right", fontsize=9)


def am_branch(d, start, with_dc_cap=True):
    """Gałąź AM od węzła FAKRA w dół: L_AM, C_AM, 1 µF, T1+R10, LOOPP/N."""
    d += elm.Inductor2(loops=3).at(start).down().length(4.6).color(BLUE) \
        .label("L_AM 390 nH\nLQW18ANR39G80D", loc="bottom", fontsize=9)
    d += (n := elm.Dot().color(BLUE))
    d += elm.Capacitor().at(n.center).down().length(1.6).color(BLUE).label("C_AM\n100 pF C0G", loc="bottom", fontsize=9)
    d += elm.Ground().color(BLUE)
    d += elm.Line().at(n.center).right().length(0.8).color(BLUE)
    if with_dc_cap:
        d += elm.Capacitor().right().length(2.0).color(BLUE).label("1 µF X7R\nCL10B105KA8NNNC", loc="top", fontsize=9)
    d += (np_ := elm.Dot().color(BLUE))
    d += elm.Resistor().at(np_.center).down().length(1.6).color(BLUE).label("R10\n49,9 Ω", loc="bottom", fontsize=9)
    d += elm.Ground().color(BLUE)
    d += elm.Line().at(np_.center).right().length(1.2).color(BLUE)
    d += (T := elm.Transformer(t1=4, t2=4).anchor("p1").color(BLUE).label("T1 1:1", loc="top", fontsize=9))
    d += elm.Ground().at(T.p2).color(BLUE)
    d += elm.Line().at(T.s1).right().length(1.2).color(BLUE)
    d += elm.Dot(open=True).color(BLUE).label("LOOPP (7)", loc="right", fontsize=9)
    d += elm.Line().at(T.s2).right().length(1.2).color(BLUE)
    d += elm.Dot(open=True).color(BLUE).label("LOOPN (6)", loc="right", fontsize=9)
    return n


def vhfi_chain(d, start):
    """C27 -> D4 -> L2 -> VHFI (front-end z AN851)."""
    d += elm.Capacitor().at(start).right().length(2.2).label("C27\n33 pF", loc="top", fontsize=9)
    d += (n := elm.Dot())
    tvs_down(d, n.center, "D4\nPESD5V0X1BT")
    d += elm.Line().at(n.center).right().length(0.6)
    d += elm.Inductor2(loops=3).right().length(2.2).label("L2 18 nH\n(blokada ESD)", loc="top", fontsize=9)
    d += elm.Line().right().length(0.6)
    d += elm.Dot(open=True).label("VHFI (10)\nSi4689", loc="right", fontsize=9)


def save(d, name):
    png = os.path.join(OUT, name + ".png")
    pdf = os.path.join(OUT, name + ".pdf")
    d.save(png, dpi=150, transparent=False)
    d.save(pdf, transparent=False)
    return pdf


pdfs = []

# ---------------------------------------------------------------- pkt 5
with schemdraw.Drawing(show=False) as d:
    title(d, "Pkt 5 – Zasilanie anteny aktywnej DAB (phantom) z dławikiem RF",
          "DC tylko po stronie X3; do toru RF przez kondensator odcinający DC")
    d += elm.Coax(length=1.6).at((0, 0)).right().label("X3 SMB\n(DAB)", loc="top", fontsize=9)
    d += (nx := elm.Dot())
    tvs_down(d, nx.center, "PGB1010603MR\n0,06 pF, 24 VDC")
    d += elm.Line().at(nx.center).right().length(3.2)
    d += (nrf := elm.Dot())
    d += elm.Capacitor().at(nrf.center).right().length(2.4).label("C_DC 2,2 nF\n(C33 / HPF)", loc="top", fontsize=9)
    d += elm.Line().right().length(0.6)
    d += elm.Dot(open=True).label("→ tor RF\n(switch / diplekser)", loc="right", fontsize=9)
    phantom_feed(d, (nrf.center[0], nrf.center[1]))
    note(d, (0, -5.4),
         "BYŁO: U5 łączył DAB_SMB wprost z C1/C2/C28/C29 → przy włączonym zasilaniu DAB zwarty do masy.\n"
         "JEST: dławik 390 nH (≈430–590 Ω przy 174–240 MHz) oddziela RF od kondensatorów i SSR.\n"
         "C1/C2/C28/C29 przenieść do węzła A. Nie używać LQW18ANR39G00 (tylko 80 mA, 6,2 Ω).",
         color=GREEN)
    pdfs.append(save(d, "pkt05_phantom_DAB"))

# ---------------------------------------------------------------- pkt 16
with schemdraw.Drawing(show=False) as d:
    title(d, "Pkt 16 – AM/FM z FAKRA bez przełącznika (rozgałęzienie z filtrem w gałęzi AM)",
          "C27 nie przeszkadza AM (33 pF ≈ 4,8 kΩ @ 1 MHz); L_AM odcina R10 od FM")
    d += elm.Coax(length=1.6).at((0, 0)).right().label("XW1 FAKRA\n(AM + FM)", loc="top", fontsize=9)
    d += (nx := elm.Dot())
    tvs_down(d, nx.center, "PESD5V0X1BT")
    d += elm.Line().at(nx.center).right().length(3.2)
    d += (nb := elm.Dot())
    vhfi_chain(d, nb.center)
    am_branch(d, nb.center)
    note(d, (0, -9.6),
         "Bez L_AM: R10 49,9 Ω leży na linii FM → strata ~6 dB i spadek dobroci obwodu VHFI.\n"
         "Z L_AM (+ C_AM): strata FM ~0,2–0,5 dB, AM bez strat. Rezonans L_AM–C_AM ≈ 25 MHz (poza pasmami).\n"
         "1 µF chroni AM, gdyby antena AM/FM była zasilana po kablu FAKRA.\n"
         "DAB (X3) nadal trzeba doprowadzić do C27 – pkt 17 (HMC544A) albo pkt 18 (diplekser).")
    pdfs.append(save(d, "pkt16_AM_FM_rozgalezienie"))

# ---------------------------------------------------------------- pkt 17
with schemdraw.Drawing(show=False) as d:
    title(d, "Pkt 17 – FM/DAB przez jeden HMC544A + phantom DAB (zalecane z pkt 16)",
          "C33/C36 = 2,2 nF odcinają DC (HMC544A tego wymaga); C27 zostaje jako dopasowanie")
    ic = elm.Ic(pins=[elm.IcPin(name="RF1", side="left", slot="2/2"),
                      elm.IcPin(name="RF2", side="left", slot="1/2"),
                      elm.IcPin(name="RFC", side="right"),
                      elm.IcPin(name="A", side="bottom", slot="1/2"),
                      elm.IcPin(name="B", side="bottom", slot="2/2")],
                size=(2.4, 3.0), pinspacing=1.4, edgepadW=0.6, leadlen=0.6) \
        .at((9.0, -3.4)).label("HMC544A", loc="top", fontsize=10)
    d += ic
    # XW1 -> RF1
    d += elm.Coax(length=1.6).at((0, ic.RF1[1])).right().label("XW1 FAKRA\n(AM + FM)", loc="top", fontsize=9)
    d += (nx := elm.Dot())
    tvs_down(d, nx.center, "PESD5V0X1BT")
    d += elm.Line().at(nx.center).right().length(3.2)
    d += (nam := elm.Dot().color(BLUE).label("↓ gałąź AM\n(pkt 16)", loc="bottom", fontsize=9, color=BLUE))
    d += elm.Capacitor().at(nam.center).right().tox(ic.RF1[0] - 0.1).label("C36 2,2 nF", loc="top", fontsize=9)
    d += elm.Line().to(ic.RF1)
    # X3 -> RF2
    y2 = ic.RF2[1] - 5.0
    d += elm.Coax(length=1.6).at((0, y2)).right().label("X3 SMB (DAB)", loc="top", fontsize=9)
    d += (ny := elm.Dot())
    tvs_down(d, ny.center, "PGB1010603MR")
    d += elm.Line().at(ny.center).right().length(3.2)
    d += (nrf := elm.Dot())
    d += elm.Capacitor().at(nrf.center).right().length(2.0).label("C33 2,2 nF\n(blokada DC)", loc="top", fontsize=9)
    d += elm.Line().toy(ic.RF2[1])
    d += elm.Line().to(ic.RF2)
    phantom_feed(d, nrf.center, length_l=1.8)
    # RFC -> C27 -> VHFI
    d += elm.Line().at(ic.RFC).right().length(0.6)
    d += (nc := elm.Dot())
    vhfi_chain(d, nc.center)
    # control
    d += elm.Line().at(ic.A).down().length(0.8)
    d += elm.Dot(open=True).label("A = si468x_switchDAB/AM", loc="bottom", fontsize=8)
    d += elm.Line().at(ic.B).down().length(1.8)
    d += elm.Dot(open=True).label("B = negacja (U1 74AHC1G04)", loc="bottom", fontsize=8)
    note(d, (0, y2 - 6.2),
         "DC phantom tylko między X3 a C33. Bez blokady: DC → L_AM → T1/R10 → GND (12 V / 50 Ω ≈ 240 mA, spalony R10).\n"
         "UE1 (drugi HMC544A) niepotrzebny – AM idzie z rozgałęzienia z pkt 16.\n"
         "W 05b (przekaźnik) rolę blokady DC pełni C27 33 pF.")
    pdfs.append(save(d, "pkt17_HMC544A_FM_DAB"))

# ---------------------------------------------------------------- pkt 18
with schemdraw.Drawing(show=False) as d:
    title(d, "Pkt 18 – Wariant BEZ RF switcha: pasywny diplekser (wartości startowe – DO SYMULACJI)",
          "LPF FM fc ≈ 130 MHz, HPF DAB fc ≈ 150 MHz, Butterworth 3. rzędu, 50 Ω")
    # FAKRA
    d += elm.Coax(length=1.6).at((0, 0)).right().label("XW1 FAKRA\n(AM + FM)", loc="top", fontsize=9)
    d += (nx := elm.Dot())
    tvs_down(d, nx.center, "PESD5V0X1BT")
    d += elm.Line().at(nx.center).right().length(3.2)
    d += (nb := elm.Dot())
    # LPF FM
    d += elm.Inductor2(loops=3).at(nb.center).right().length(2.0).label("56 nH", loc="top", fontsize=9)
    d += (nl := elm.Dot())
    d += elm.Capacitor().at(nl.center).down().length(1.4).label("47 pF", loc="bottom", fontsize=9)
    d += elm.Ground()
    d += elm.Inductor2(loops=3).at(nl.center).right().length(2.0).label("56 nH", loc="top", fontsize=9)
    d += elm.Line().right().length(0.8)
    d += (nj := elm.Dot().label("węzeł", loc="top", fontsize=9))
    vhfi_chain(d, nj.center)
    # AM branch (down from nb) - drawn to the left area
    am_branch(d, (nb.center[0], nb.center[1] - 0.0)) if False else None
    # DAB arm from below into nj
    yd = -6.5
    d += elm.Coax(length=1.6).at((0, yd)).right().label("X3 SMB (DAB)", loc="top", fontsize=9)
    d += (ny := elm.Dot())
    tvs_down(d, ny.center, "PGB1010603MR")
    d += elm.Line().at(ny.center).right().length(3.2)
    d += (nrf := elm.Dot())
    d += elm.Capacitor().at(nrf.center).right().length(3.4).label("22 pF\n(blokuje DC)", loc="top", fontsize=9).color(RED)
    d += (nh := elm.Dot())
    d += elm.Inductor2(loops=3).at(nh.center).down().length(1.4).label("27 nH\nZA 1. kondensatorem!", loc="bottom", fontsize=9).color(RED)
    d += elm.Ground().color(RED)
    d += elm.Capacitor().at(nh.center).right().tox(nj.center[0]).label("22 pF", loc="top", fontsize=9)
    d += elm.Line().toy(nj.center[1])
    phantom_feed(d, nrf.center, length_l=3.0)
    note(d, (0, yd - 7.4),
         "Gałąź AM od węzła FAKRA (przed LPF) – jak w pkt 16: L_AM 390 nH → C_AM 100 pF → 1 µF → T1/R10.\n"
         "Phantom wpinać TYLKO między X3 a pierwszym 22 pF. Cewka 27 nH do masy MUSI być ZA nim (inaczej zwiera phantom).\n"
         "Izolacja FM↔DAB ~11 dB (3. rząd). Front-end Si4689 nie ma 50 Ω → przesymulować (QUCS/LTspice)\n"
         "razem z C27/L1/L2/L3; możliwa korekta C27. Sygnały J4 si468x_switchFM / switchDAB/AM niepotrzebne.")
    d += elm.Label().at((nb.center[0] + 0.2, nb.center[1] - 0.9)).label("↓ gałąź AM\n(pkt 16)", fontsize=9, color=BLUE, halign="left")
    pdfs.append(save(d, "pkt18_diplekser"))

w = PdfWriter()
for p in pdfs:
    w.append(p)
outpdf = os.path.join(OUT, "Si4689_tor_antenowy_koncepcje_v2.pdf")
with open(outpdf, "wb") as f:
    w.write(f)
print("OK", outpdf)
