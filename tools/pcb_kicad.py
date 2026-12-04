"""Builds the two KiCad boards (pcb/c3-supermini and pcb/esp32u): footprints, nets, outline, a small grid router for the tracks, the
ground pours, the design-rule check and the Gerber files for PCBWay.

Run it with KiCad's own Python (it needs pcbnew):
    "D:/Program Files/KiCad/10.0/bin/python.exe" tools/pcb_kicad.py [c3|esp32u|all]

The placement follows the drawings in docs/pcb-*.svg (made by tools/pcb_layout_svg.py) and the ports in the README (ExternalBox).
The sizes of the modules are estimates: check them against the real modules before ordering.
"""
import heapq
import math
import os
import subprocess
import sys

import numpy as np
import pcbnew

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace(os.sep, '/') + '/'
KICAD = 'D:/Program Files/KiCad/10.0/'
FOOT = KICAD + 'share/kicad/footprints/'
CLI = KICAD + 'bin/kicad-cli.exe'

mm = pcbnew.FromMM


def V(x, y):
    return pcbnew.VECTOR2I(mm(x), mm(y))


GRID = 0.25
CLEAR = 0.25          # copper clearance, mm (PCBWay can do 0.1, this is easy to make)
W_SIG = 0.30          # signal track width
W_PWR = 0.80          # power track width
VIA_D, VIA_DRILL = 0.8, 0.4
EDGE_CLEAR = 0.6

# ------------------------------------------------------------------ the two variants
# pins of the ESP modules, USB on the left: (label, net) for the pins that are connected
SUPERMINI_TOP = ['5V', 'GND', '3V3', '4', '3', '2', '1', '0']
SUPERMINI_BOTTOM = ['5', '6', '7', '8', '9', '10', '20', '21']
SUPERMINI_NETS = {'GND': 'GND', '3V3': '3V3_ESP', '4': 'XKCH', '3': 'XKCL', '1': 'BATSENSE', '5': 'DHT', '6': 'TRIG', '7': 'ECHO'}

ESP32U_TOP = ['5V', 'CMD', 'D3', 'D2', '13', 'GND', '12', '14', '27', '26', '25', '33', '32', '35', '34', 'VN', 'VP', 'EN', '3V3']
ESP32U_BOTTOM = ['CLK', 'D0', 'D1', '15', '2', '0', '4', '16', '17', '5', '18', '19', 'GND', '21', 'RX', 'TX', '22', '23', 'GND']
ESP32U_TOP_NETS = {'GND': 'GND', '27': 'XKCH', '26': 'XKCL', '25': 'RELAY', '33': 'LEDG_GPIO', '32': 'LEDR_GPIO', '34': 'BATSENSE', '3V3': '3V3_ESP'}
ESP32U_BOTTOM_NETS = {'18': 'TRIG', '19': 'ECHO', 'GND': 'GND', '21': 'DHT', '22': 'LEDB_GPIO'}


class Design:
    def __init__(self, name, width, height):
        self.name = name
        self.W, self.H = width, height
        self.board = pcbnew.BOARD()
        self.nets = {}
        self.fps = []
        self.refs = {}
        self.keepouts = []

    # -------------------------------------------------------------- nets and footprints
    def net(self, name):
        if not name:
            return None
        if name not in self.nets:
            item = pcbnew.NETINFO_ITEM(self.board, name)
            self.board.Add(item)
            self.nets[name] = item
        return self.nets[name]

    def load(self, lib, name, ref, angle=0.0):
        fp = pcbnew.FootprintLoad(FOOT + lib + '.pretty', name)
        fp.SetReference(ref)
        fp.SetOrientationDegrees(angle)
        self.refs[ref] = fp
        return fp

    def put(self, fp, anchor_pad_xy, x, y):
        """Moves the footprint so that the pad at (anchor_pad_xy) offset lands on (x, y); the footprint is at the origin before this."""
        fp.SetPosition(V(x - anchor_pad_xy[0], y - anchor_pad_xy[1]))
        fp.Reference().SetVisible(False)   # the labels are drawn by this script
        fp.Value().SetVisible(False)
        self.board.Add(fp)
        self.fps.append(fp)

    @staticmethod
    def pad_offsets(fp):
        return [(p, p.GetPosition().x / 1e6, p.GetPosition().y / 1e6) for p in fp.Pads()]

    def terminal(self, ref, nets, face, x, y):
        """A pluggable 5.08 mm header (horizontal). `nets`: the nets of the pins in physical order (left to right for up and down, top
        to bottom for left and right). (x, y) is where the first pin goes. face: where the plug comes from: up, down, left, right."""
        n = len(nets)
        angle = {'down': 0, 'right': 90, 'up': 180, 'left': 270}[face]
        fp = self.load('Connector_Phoenix_MSTB', 'PhoenixContact_MSTBA_2,5_%d-G-5,08_1x0%d_P5.08mm_Horizontal' % (n, n), ref, angle)
        pads = self.pad_offsets(fp)
        key = (lambda t: t[1]) if face in ('up', 'down') else (lambda t: t[2])
        pads.sort(key=key)
        self.put(fp, (pads[0][1], pads[0][2]), x, y)
        for (pad, _, _), netname in zip(pads, nets):
            pad.SetNet(self.net(netname))
            if netname == 'GND':
                pad.SetLocalZoneConnection(pcbnew.ZONE_CONNECTION_FULL)
        return fp

    def socket1(self, ref, netname, x, y):
        fp = self.load('Connector_PinSocket_2.54mm', 'PinSocket_1x01_P2.54mm_Vertical', ref)
        self.put(fp, (0.0, 0.0), x, y)
        fp.Pads()[0].SetNet(self.net(netname))
        if netname == 'GND':
            fp.Pads()[0].SetLocalZoneConnection(pcbnew.ZONE_CONNECTION_FULL)   # no room for the spokes of a thermal relief between the pins
        return fp

    def esp_sockets(self, ref, labels, nets, x, y, rows_gap):
        """Two rows of pin sockets (the ESP module plugs in), USB on the left. labels: top row and bottom row."""
        top, bottom = labels
        for row, (lbls, ypos) in enumerate(((top, y), (bottom, y + rows_gap))):
            n = len(lbls)
            fp = self.load('Connector_PinSocket_2.54mm', 'PinSocket_1x%02d_P2.54mm_Vertical' % n, '%s%d' % (ref, row + 1), 90)
            pads = self.pad_offsets(fp)
            pads.sort(key=lambda t: t[1])
            self.put(fp, (pads[0][1], pads[0][2]), x, ypos)
            for (pad, _, _), lab in zip(pads, lbls):
                pad.SetNet(self.net(nets.get(lab)) if nets.get(lab) else None)

    def passive(self, ref, lib, name, a_net, b_net, x, y, angle=0.0):
        fp = self.load(lib, name, ref, angle)
        pads = self.pad_offsets(fp)
        pads.sort(key=lambda t: (t[1], t[2]))
        self.put(fp, (pads[0][1], pads[0][2]), x, y)
        pads[0][0].SetNet(self.net(a_net))
        pads[1][0].SetNet(self.net(b_net))
        return fp

    def resistor(self, ref, a, b, x, y, value='', angle=0.0):
        fp = self.passive(ref, 'Resistor_THT', 'R_Axial_DIN0207_L6.3mm_D2.5mm_P7.62mm_Horizontal', a, b, x, y, angle)
        fp.SetValue(value)
        return fp

    def resistor_v(self, ref, a, b, x, y, value=''):
        """A resistor standing on its end (2.54 mm between the holes): it takes little room."""
        fp = self.load('Resistor_THT', 'R_Axial_DIN0207_L6.3mm_D2.5mm_P2.54mm_Vertical', ref)
        self.put(fp, (0.0, 0.0), x, y)
        for p in fp.Pads():
            p.SetNet(self.net(a if str(p.GetNumber()) == '1' else b))
        fp.SetValue(value)
        return fp

    def disc_cap(self, ref, a, b, x, y, value='100 nF'):
        fp = self.passive(ref, 'Capacitor_THT', 'C_Disc_D5.0mm_W2.5mm_P5.00mm', a, b, x, y)
        fp.SetValue(value)
        return fp

    def place(self, ref, lib, name, nets, x, y, angle=0.0, value=''):
        """Any footprint, with the nets given by pad number; pad 1 lands on (x, y)."""
        fp = self.load(lib, name, ref, angle)
        p1 = [(p.GetPosition().x / 1e6, p.GetPosition().y / 1e6) for p in fp.Pads() if str(p.GetNumber()) == '1'][0]
        self.put(fp, p1, x, y)
        for p in fp.Pads():
            n = nets.get(str(p.GetNumber()))
            p.SetNet(self.net(n) if n else None)
        fp.SetValue(value)
        return fp

    def keepout(self, x1, y1, x2, y2):
        """No copper pour, tracks or vias in this rectangle (both layers)."""
        z = pcbnew.ZONE(self.board)
        ls = pcbnew.LSET()
        ls.AddLayer(pcbnew.F_Cu)
        ls.AddLayer(pcbnew.B_Cu)
        z.SetLayerSet(ls)
        z.SetIsRuleArea(True)
        z.SetDoNotAllowZoneFills(True)
        z.SetDoNotAllowTracks(True)
        z.SetDoNotAllowVias(True)
        z.SetDoNotAllowPads(False)
        z.SetDoNotAllowFootprints(False)
        o = z.Outline()
        o.NewOutline()
        for (x, y) in ((x1, y1), (x2, y1), (x2, y2), (x1, y2)):
            o.Append(mm(x), mm(y))
        self.board.Add(z)
        self.keepouts.append((x1, y1, x2, y2))

    def electrolytic(self, ref, plus, minus, x, y, value='100 uF 10 V'):
        fp = self.load('Capacitor_THT', 'CP_Radial_D6.3mm_P2.50mm', ref)
        fp.SetValue(value)
        self.put(fp, (0.0, 0.0), x, y)
        for p in fp.Pads():
            p.SetNet(self.net(plus if str(p.GetNumber()) == '1' else minus))
        return fp

    def jst(self, ref, plus, minus, x, y):
        fp = self.load('Connector_Molex', 'Molex_PicoBlade_53047-0210_1x02_P1.25mm_Vertical', ref)
        self.put(fp, (0.0, 0.0), x, y)
        for p in fp.Pads():
            p.SetNet(self.net(plus if str(p.GetNumber()) == '1' else minus))
        return fp

    def barrel_jack(self, ref, x, y):
        """A DC jack facing the bottom edge. Pin 1 is the centre (+), 2 and 3 the sleeve."""
        fp = self.load('Connector_BarrelJack', 'BarrelJack_Horizontal', ref, 90)
        self.put(fp, (0.0, 0.0), x, y)
        for p in fp.Pads():
            p.SetNet(self.net('VIN5RAW' if str(p.GetNumber()) == '1' else 'GND'))
        return fp

    def hole(self, ref, x, y):
        fp = self.load('MountingHole', 'MountingHole_3.2mm_M3', ref)
        self.put(fp, (0.0, 0.0), x, y)

    def text(self, s, x, y, size=1.0, layer=None, angle=0.0, anchor=None):
        t = pcbnew.PCB_TEXT(self.board)
        t.SetText(s)
        t.SetPosition(V(x, y))
        t.SetLayer(layer if layer is not None else pcbnew.F_SilkS)
        size = max(size, 0.8)                          # the shop's minimum for readable silkscreen
        t.SetTextSize(pcbnew.VECTOR2I(mm(size), mm(size)))
        t.SetTextThickness(mm(0.15))
        if angle:
            t.SetTextAngleDegrees(angle)
        if anchor == 'left':
            t.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_LEFT)
        elif anchor == 'right':
            t.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_RIGHT)
        self.board.Add(t)

    def outline(self):
        pts = [(0, 0), (self.W, 0), (self.W, self.H), (0, self.H), (0, 0)]
        for (x1, y1), (x2, y2) in zip(pts, pts[1:]):
            s = pcbnew.PCB_SHAPE(self.board)
            s.SetShape(pcbnew.SHAPE_T_SEGMENT)
            s.SetStart(V(x1, y1))
            s.SetEnd(V(x2, y2))
            s.SetLayer(pcbnew.Edge_Cuts)
            s.SetWidth(mm(0.1))
            self.board.Add(s)

    def outline_rect(self, x, y, w, h, layer=None):
        pts = [(x, y), (x + w, y), (x + w, y + h), (x, y + h), (x, y)]
        for (x1, y1), (x2, y2) in zip(pts, pts[1:]):
            s = pcbnew.PCB_SHAPE(self.board)
            s.SetShape(pcbnew.SHAPE_T_SEGMENT)
            s.SetStart(V(x1, y1))
            s.SetEnd(V(x2, y2))
            s.SetLayer(layer if layer is not None else pcbnew.F_SilkS)
            s.SetWidth(mm(0.15))
            self.board.Add(s)


def power_chain(d, x0, y0, bottom_y):
    """TP4056, MT3608 and Mini560 sockets, the capacitors, the Power in protection, the DC jack and the test pads.
    (x0, y0): the top left of the TP4056."""
    # TP4056 26 x 17: IN+ and IN- on the left end, OUT+, B+, B-, OUT- on the right end
    pads = [('IN+', 'VIN5', x0 + 1.7, y0 + 1.7), ('IN-', 'GND', x0 + 1.7, y0 + 14.6),
            ('OUT+', 'VCHG', x0 + 24.3, y0 + 3.1), ('B+', 'VBATP', x0 + 24.3, y0 + 5.9),
            ('B-', 'BATTN', x0 + 24.3, y0 + 12.2), ('OUT-', 'GND', x0 + 24.3, y0 + 15.0)]
    x1 = x0 + 32.0
    pads += [('VIN-', 'GND', x1 + 1.7, y0 + 3.6), ('VIN+', 'VCHG', x1 + 1.7, y0 + 7.9),
             ('VOUT-', 'GND', x1 + 30.3, y0 + 3.8), ('VOUT+', '5V', x1 + 30.3, y0 + 8.4)]
    x2, y2 = x0 + 34.0, y0 + 16.0
    pads += [('MIN+', '5V', x2 + 1.7, y2 + 1.9), ('MIN-', 'GND', x2 + 1.7, y2 + 8.4),
             ('MOUT+', '3V3', x2 + 15.3, y2 + 1.9), ('MOUT-', 'GND', x2 + 15.3, y2 + 8.4)]
    prefixes = ['TP'] * 6 + ['MT'] * 4 + ['MINI'] * 4
    for i, (lab, net, px, py) in enumerate(pads):
        d.socket1('%s_%s' % (prefixes[i], lab.replace('MIN', 'IN').replace('MOUT', 'OUT')), net, px, py)
    # the three modules, drawn in the silkscreen
    d.outline_rect(x0, y0, 26.0, 17.0)
    d.outline_rect(x1, y0, 32.0, 12.0)
    d.outline_rect(x2, y2, 17.0, 10.0)
    d.text('TP4056', x0 + 13, y0 + 8.5, 1.0)
    d.text('MT3608', x1 + 16, y0 + 6.0, 1.0)
    d.text('Mini560', x2 + 8.5, y2 + 5.0, 1.0)
    for lab, net, px, py in pads:
        if px - (x0 if px < x0 + 30 else x1 if px < x1 + 31 else x2) < 5:
            d.text(lab, px + 2.4, py, 0.7, anchor='left')
        else:
            d.text(lab, px - 2.4, py, 0.7, anchor='right')
    # capacitors: the 3.3 V rail, and a bulk cap on the battery side of the step-up
    d.electrolytic('C1', '3V3', 'GND', x0 + 58.0, y0 + 24.0)
    d.disc_cap('C2', '3V3', 'GND', x0 + 66.0, y0 + 26.0)
    d.text('100uF', x0 + 59.3, y0 + 29.2, 0.8)
    d.text('100nF', x0 + 68.5, y0 + 29.2, 0.8)
    d.electrolytic('C4', 'VCHG', 'GND', x0 + 55.0, y0 + 16.5)
    d.text('100uF', x0 + 56.3, y0 + 13.0, 0.8)
    # Power in: a terminal below the charger and a DC jack, both on the bottom edge, then a fuse, a TVS and a Schottky diode
    d.terminal('J_PWR', ['VIN5RAW', 'GND'], 'down', x0 + 5.6, bottom_y - 0.5 - 10.05)
    d.text('POWER IN 5V ONLY', x0 + 3.6, bottom_y - 14.2, 0.8, anchor='left')
    d.barrel_jack('J_DC', x0 + 30.0, bottom_y - 0.5 - 13.8)
    yy = y0 + 22.0
    d.place('F1', 'Fuse', 'Fuse_1812_4532Metric', {'1': 'VIN5RAW', '2': 'VIN5F'}, x0 + 2.0, yy, 0.0, '1 A PTC')
    d.place('D2', 'Diode_THT', 'D_DO-15_P5.08mm_Vertical_CathodeUp', {'1': 'VIN5F', '2': 'GND'}, x0 + 10.5, yy, 0.0, 'SA5.0A TVS')
    d.place('D1', 'Diode_SMD', 'D_SMA', {'1': 'VIN5', '2': 'VIN5F'}, x0 + 20.0, yy, 0.0, 'SS14 Schottky')
    d.text('F1', x0 + 4.7, yy - 2.6, 0.8)
    d.text('K+5V', x0 + 10.5, yy - 3.0, 0.8)     # the TVS: the banded end (cathode, K) in this hole
    d.text('A-GND', x0 + 15.6, yy - 3.0, 0.8)
    d.text('D1', x0 + 22.0, yy - 2.6, 0.8)
    # test pads
    for k, (lab, net) in enumerate((('3V3', '3V3'), ('5V', '5V'), ('VBAT', 'VBATP'), ('GND', 'GND'))):
        tx = x0 + 44.0 + 6.0 * k
        d.place('TP_%s' % lab, 'TestPoint', 'TestPoint_THTPad_D2.0mm_Drill1.0mm', {'1': net}, tx, bottom_y - 4.0, 0.0, lab)
        d.text(lab, tx, bottom_y - 7.0, 0.8)


def sensor_row(d, nets):
    """The four sensor terminals on the top edge. The plug comes from above: the mating face is at y = 0.5."""
    y = 0.5 + 10.05
    ports = [('XKC LOW', ['3V3', 'GND', 'XKCL_T'], 11.4), ('XKC HIGH', ['3V3', 'GND', 'XKCH_T'], 29.94),
             ('RADAR', ['3V3', 'GND', 'TRIG_T', 'ECHO_T'], 48.49), ('DHT', ['3V3', 'GND', 'DHT_T'], 72.11)]
    names = {'XKC LOW': ['3V3', 'GND', 'OUT'], 'XKC HIGH': ['3V3', 'GND', 'OUT'], 'RADAR': ['3V3', 'GND', 'TRIG/RX', 'ECHO/TX'],
             'DHT': ['3V3', 'GND', 'DATA']}
    for i, (title, pins, x) in enumerate(ports):
        d.terminal('J%d' % (i + 1), pins, 'up', x, y)
        for k, lab in enumerate(names[title]):
            d.text(lab, x + 5.08 * k, y + 3.4 + (1.1 if k % 2 else 0.0), 0.8)
        d.text(title, x + 2.54 * (len(pins) - 1), y + 6.9, 0.9)


def build_c3():
    d = Design('c3-supermini', 94.0, 88.0)
    d.outline()
    for i, (x, y) in enumerate(((3.0, 3.0), (91.0, 3.0), (3.0, 85.0), (91.0, 85.0))):
        d.hole('H%d' % (i + 1), x, y)
    sensor_row(d, {'xkcl': 'XKCL', 'xkch': 'XKCH'})

    # the SuperMini: two rows of 8 sockets, 15.24 mm apart, USB on the left
    d.esp_sockets('M', (SUPERMINI_TOP, SUPERMINI_BOTTOM), SUPERMINI_NETS, 10.0, 25.0, 15.24)
    d.outline_rect(7.5, 22.5, 22.5, 20.0)
    d.text('ESP32-C3 SuperMini (USB left)', 18.5, 32.5, 0.8)
    for i, lab in enumerate(SUPERMINI_TOP):
        if lab in SUPERMINI_NETS:
            d.text(lab, 10.0 + 2.54 * i, 23.3 - (0.9 if i % 2 else 0.0), 0.8)
    for i, lab in enumerate(SUPERMINI_BOTTOM):
        if lab in SUPERMINI_NETS:
            d.text(lab, 10.0 + 2.54 * i, 41.8 + (0.9 if i % 2 else 0.0), 0.8)

    # the jumper in the ESP's 3V3 feed, and the keepout under the antenna (the end of the SuperMini away from the USB-C)
    d.place('JP1', 'Connector_PinHeader_2.54mm', 'PinHeader_1x02_P2.54mm_Vertical', {'1': '3V3', '2': '3V3_ESP'}, 12.0, 19.9, 90.0, 'jumper')
    d.text('JP1 jumper: remove before USB', 15.5, 19.9, 0.8, anchor='left')
    d.keepout(28.2, 21.5, 34.5, 43.5)
    d.text('antenna: keep clear', 31.3, 32.5, 0.8, angle=90)

    # series resistors in the sensor signals, standing on their ends
    for i, (a, b) in enumerate((('XKCL_T', 'XKCL'), ('XKCH_T', 'XKCH'), ('DHT_T', 'DHT'), ('TRIG_T', 'TRIG'), ('ECHO_T', 'ECHO'))):
        d.resistor_v('R%d' % (7 + i), a, b, 48.0 + 5.0 * i, 41.5, '330')
    d.text('330 ohm in each sensor signal', 48.0, 39.0, 0.8, anchor='left')

    # battery divider on GPIO 1, and the DHT pull-up
    d.resistor('R1', 'VBATP', 'BATSENSE', 36.0, 24.0, '100k')
    d.resistor('R2', 'BATSENSE', 'GND', 36.0, 28.5, '100k')
    d.disc_cap('C3', 'BATSENSE', 'GND', 36.0, 33.0)
    d.resistor('R3', '3V3', 'DHT', 36.0, 37.5, '10k')
    d.text('R1 100k', 45.0, 24.0, 0.7, anchor='left')
    d.text('R2 100k', 45.0, 28.5, 0.7, anchor='left')
    d.text('100nF', 42.5, 33.0, 0.7, anchor='left')
    d.text('R3 10k DHT pull-up', 45.0, 37.5, 0.7, anchor='left')

    # battery: screw terminal on the right edge and the JST socket
    d.terminal('J_BAT', ['VBATP', 'BATTN'], 'right', d.W - 0.5 - 10.05, 22.0)
    d.text('BATTERY + (top) - (bottom)', d.W - 13.5, 20.0, 0.8, anchor='right')
    d.jst('J_JST', 'VBATP', 'BATTN', 62.0, 34.0)
    d.text('JST 1.25 battery +/-', 62.0, 31.6, 0.7, anchor='left')

    power_chain(d, 6.0, 48.0, d.H)
    return d


def build_esp32u():
    d = Design('esp32u', 102.0, 100.0)
    d.outline()
    for i, (x, y) in enumerate(((3.0, 3.0), (96.0, 3.0), (3.0, 97.0), (97.0, 97.0))):
        d.hole('H%d' % (i + 1), x, y)
    sensor_row(d, {'xkcl': 'XKCL', 'xkch': 'XKCH'})

    nets = {}
    d.esp_sockets('M', (ESP32U_TOP, ESP32U_BOTTOM), None or {}, 8.0, 28.0, 25.4)
    # connect the pins by label (top and bottom rows have different nets)
    for ref, lbls, netmap in (('M1', ESP32U_TOP, ESP32U_TOP_NETS), ('M2', ESP32U_BOTTOM, ESP32U_BOTTOM_NETS)):
        fp = d.refs[ref]
        pads = sorted(d.pad_offsets(fp), key=lambda t: t[1])
        for (pad, _, _), lab in zip(pads, lbls):
            if lab in netmap:
                pad.SetNet(d.net(netmap[lab]))
    d.outline_rect(5.5, 25.5, 49.0, 30.0)
    d.text('ESP-32U DevKit (USB left)', 30.0, 40.7, 0.8)
    for i, lab in enumerate(ESP32U_TOP):
        if lab in ESP32U_TOP_NETS:
            d.text(lab, 8.0 + 2.54 * i, 26.3 - (0.9 if i % 2 else 0.0), 0.8)
    for i, lab in enumerate(ESP32U_BOTTOM):
        if lab in ESP32U_BOTTOM_NETS:
            d.text(lab, 8.0 + 2.54 * i, 55.0 + (0.9 if i % 2 else 0.0), 0.8)

    # LED resistors, battery divider, DHT pull-up
    d.resistor('R4', 'LEDR_GPIO', 'LEDR', 62.0, 26.0, '150')
    d.resistor('R5', 'LEDG_GPIO', 'LEDG', 62.0, 30.0, '100')
    d.resistor('R6', 'LEDB_GPIO', 'LEDB', 62.0, 34.0, '100')
    d.text('R 150', 72.0, 26.0, 0.7, anchor='left')
    d.text('G 100', 72.0, 30.0, 0.7, anchor='left')
    d.text('B 100', 72.0, 34.0, 0.7, anchor='left')
    d.resistor('R1', 'VBATP', 'BATSENSE', 62.0, 39.0, '100k')
    d.resistor('R2', 'BATSENSE', 'GND', 62.0, 43.0, '100k')
    d.disc_cap('C3', 'BATSENSE', 'GND', 62.0, 47.0)
    d.resistor('R3', '3V3', 'DHT', 62.0, 51.0, '10k')
    d.place('JP1', 'Connector_PinHeader_2.54mm', 'PinHeader_1x02_P2.54mm_Vertical', {'1': '3V3', '2': '3V3_ESP'}, 57.5, 24.0, 0.0, 'jumper')
    d.text('JP1: remove before USB', 59.5, 22.0, 0.8, anchor='left')
    for i, (a, b) in enumerate((('XKCL_T', 'XKCL'), ('XKCH_T', 'XKCH'), ('DHT_T', 'DHT'), ('TRIG_T', 'TRIG'), ('ECHO_T', 'ECHO'))):
        d.resistor_v('R%d' % (7 + i), a, b, 62.0 + 5.0 * i, 56.5, '330')
    d.text('330 ohm in each sensor signal', 62.0, 54.2, 0.8, anchor='left')
    d.text('R1 100k', 72.0, 39.0, 0.7, anchor='left')
    d.text('R2 100k', 72.0, 43.0, 0.7, anchor='left')
    d.text('100nF', 69.0, 47.0, 0.7, anchor='left')
    d.text('R3 10k DHT pull-up', 72.0, 51.0, 0.7, anchor='left')

    # right edge: relay, LED, battery
    x = d.W - 0.5 - 10.05
    d.terminal('J_RLY', ['3V3', 'GND', 'RELAY'], 'right', x, 22.0)
    d.text('RELAY 3V3 GND SIG', x - 3.5, 19.5, 0.8, anchor='right')
    d.terminal('J_LED', ['LEDR', 'LEDG', 'LEDB', 'GND'], 'right', x, 40.0)
    d.text('RGB LED R G B GND', x - 3.5, 37.5, 0.8, anchor='right')
    d.terminal('J_BAT', ['VBATP', 'BATTN'], 'right', x, 62.0)
    d.text('BATTERY + -', x - 3.5, 59.5, 0.8, anchor='right')
    d.jst('J_JST', 'VBATP', 'BATTN', 80.0, 67.0)
    d.text('JST 1.25', 80.0, 64.6, 0.7, anchor='left')

    power_chain(d, 6.0, 62.0, d.H)
    return d


# ------------------------------------------------------------------ the router
class Router:
    def __init__(self, d):
        self.d = d
        self.nx = int(d.W / GRID) + 1
        self.ny = int(d.H / GRID) + 1
        self.novia = np.zeros((self.nx, self.ny), dtype=bool)     # a via never goes on or next to a pad (its hole would touch the pad's)
        for fp in d.fps:
            for pad in fp.Pads():
                bb = pad.GetBoundingBox()
                m = VIA_D / 2.0 + 0.35
                self.mark(self.novia, bb.GetX() / 1e6 - m, bb.GetY() / 1e6 - m, bb.GetRight() / 1e6 + m, bb.GetBottom() / 1e6 + m)
        self.tracks = []         # (net, layer, [(x, y), ...], width)
        self.vias = []           # (net, x, y)

    def cell(self, x, y):
        return int(round(x / GRID)), int(round(y / GRID))

    def pos(self, ix, iy):
        return ix * GRID, iy * GRID

    def mark(self, arr, x1, y1, x2, y2):
        ix1, iy1 = max(0, int(math.floor(x1 / GRID))), max(0, int(math.floor(y1 / GRID)))
        ix2, iy2 = min(self.nx - 1, int(math.ceil(x2 / GRID))), min(self.ny - 1, int(math.ceil(y2 / GRID)))
        arr[ix1:ix2 + 1, iy1:iy2 + 1] = True

    def blocked_for(self, net, width):
        """Boolean arrays [layer] of the cells the centre of a track of `net` and `width` cannot use."""
        d = self.d
        blocked = [np.zeros((self.nx, self.ny), dtype=bool) for _ in range(2)]
        r = CLEAR + width / 2.0
        # the board edge
        e = EDGE_CLEAR + width / 2.0
        for arr in blocked:
            self.mark(arr, -1, -1, e, d.H + 1)
            self.mark(arr, d.W - e, -1, d.W + 1, d.H + 1)
            self.mark(arr, -1, -1, d.W + 1, e)
            self.mark(arr, -1, d.H - e, d.W + 1, d.H + 1)
        for (kx1, ky1, kx2, ky2) in d.keepouts:
            for arr in blocked:
                self.mark(arr, kx1 - r, ky1 - r, kx2 + r, ky2 + r)
        for fp in d.fps:
            for pad in fp.Pads():
                pnet = pad.GetNetname()
                bb = pad.GetBoundingBox()
                x1, y1, x2, y2 = bb.GetX() / 1e6, bb.GetY() / 1e6, bb.GetRight() / 1e6, bb.GetBottom() / 1e6
                if pad.GetAttribute() == pcbnew.PAD_ATTRIB_NPTH:
                    for arr in blocked:
                        self.mark(arr, x1 - r, y1 - r, x2 + r, y2 + r)
                    continue
                if pnet == net:
                    continue
                for arr in (blocked[:1] if pad.GetAttribute() == pcbnew.PAD_ATTRIB_SMD else blocked):
                    self.mark(arr, x1 - r, y1 - r, x2 + r, y2 + r)
        for (tnet, layer, pts, w) in self.tracks:
            if tnet == net:
                continue
            rr = r + w / 2.0
            for (xa, ya), (xb, yb) in zip(pts, pts[1:]):
                self.mark(blocked[layer], min(xa, xb) - rr, min(ya, yb) - rr, max(xa, xb) + rr, max(ya, yb) + rr)
        for (vnet, vx, vy) in self.vias:
            if vnet == net:
                continue
            rr = r + VIA_D / 2.0
            for arr in blocked:
                self.mark(arr, vx - rr, vy - rr, vx + rr, vy + rr)
        return blocked

    @staticmethod
    def pad_layers(pad):
        return (0,) if pad.GetAttribute() == pcbnew.PAD_ATTRIB_SMD else (0, 1)

    def net_pads(self, name):
        out = []
        for fp in self.d.fps:
            for pad in fp.Pads():
                if pad.GetNetname() == name:
                    out.append((pad.GetPosition().x / 1e6, pad.GetPosition().y / 1e6, self.pad_layers(pad)))
        return out

    def connect(self, name, width, start_pads, goal_pads, blocked):
        """Grows a tree from start_pads to every pad of goal_pads (a pad is reached on a layer it exists on)."""
        for (px, py, layers) in start_pads + goal_pads:
            ix, iy = self.cell(px, py)
            for l in layers:
                blocked[l][max(0, ix - 3):ix + 4, max(0, iy - 3):iy + 4] &= False
        tree = {(l, *self.cell(x, y)) for (x, y, layers) in start_pads for l in layers}
        remaining = {}
        for (x, y, layers) in goal_pads:
            remaining[self.cell(x, y)] = layers
        ok = True
        while remaining:
            path = self.search(tree, remaining, blocked)
            if path is None:
                ok = False
                break
            goal = path[-1]
            del remaining[(goal[1], goal[2])]
            self.emit(name, width, path)
            tree.update(path)
        return ok

    def route_net(self, name, width):
        pads = self.net_pads(name)
        if len(pads) < 2:
            return True
        return self.connect(name, width, pads[:1], pads[1:], self.blocked_for(name, width))

    def route_ground_stubs(self):
        """A surface-mount ground pad has no hole to reach the pour on the other layer: it is tied to the nearest ground pad with a hole."""
        ok = True
        pads = self.net_pads('GND')
        through = [p for p in pads if len(p[2]) == 2]
        for pad in [p for p in pads if len(p[2]) == 1]:
            blocked = self.blocked_for('GND', W_SIG)
            ok &= self.connect('GND', W_SIG, [pad], through, blocked) if False else self.connect_one('GND', W_SIG, pad, through, blocked)
        return ok

    def connect_one(self, name, width, start_pad, goal_pads, blocked):
        for (px, py, layers) in [start_pad] + goal_pads:
            ix, iy = self.cell(px, py)
            for l in layers:
                blocked[l][max(0, ix - 3):ix + 4, max(0, iy - 3):iy + 4] &= False
        tree = {(l, *self.cell(start_pad[0], start_pad[1])) for l in start_pad[2]}
        goals = {self.cell(x, y): layers for (x, y, layers) in goal_pads}
        path = self.search(tree, goals, blocked)
        if path is None:
            return False
        self.emit(name, width, path)
        return True

    def search(self, tree, goals, blocked):
        nx, ny = self.nx, self.ny
        INF = 1e18
        dist = np.full((2, nx, ny), INF)
        prev = {}
        heap = []
        for (l, ix, iy) in tree:
            dist[l, ix, iy] = 0
            heapq.heappush(heap, (0.0, l, ix, iy))
        while heap:
            cost, l, ix, iy = heapq.heappop(heap)
            if cost > dist[l, ix, iy]:
                continue
            if (ix, iy) in goals and l in goals[(ix, iy)]:
                path = [(l, ix, iy)]
                cur = (l, ix, iy)
                while cur in prev:
                    cur = prev[cur]
                    path.append(cur)
                path.reverse()
                return path
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                jx, jy = ix + dx, iy + dy
                if jx < 0 or jy < 0 or jx >= nx or jy >= ny or blocked[l][jx, jy]:
                    continue
                c = cost + 1.0 + (0.6 if l == 1 else 0.0)
                if c < dist[l, jx, jy]:
                    dist[l, jx, jy] = c
                    prev[(l, jx, jy)] = (l, ix, iy)
                    heapq.heappush(heap, (c, l, jx, jy))
            o = 1 - l
            if not blocked[o][ix, iy] and not blocked[l][ix, iy] and not self.novia[ix, iy]:
                c = cost + 14.0
                if c < dist[o, ix, iy]:
                    dist[o, ix, iy] = c
                    prev[(o, ix, iy)] = (l, ix, iy)
                    heapq.heappush(heap, (c, o, ix, iy))
        return None

    def emit(self, name, width, path):
        """Turns a path of cells into tracks (merging straight runs) and vias."""
        run = [path[0]]
        for a, b in zip(path, path[1:]):
            if a[0] != b[0]:
                self.flush(name, width, run)
                self.vias.append((name, *self.pos(a[1], a[2])))
                run = [b]
            else:
                run.append(b)
        self.flush(name, width, run)

    def flush(self, name, width, run):
        if len(run) < 2:
            return
        layer = run[0][0]
        pts = [self.pos(run[0][1], run[0][2])]
        for i in range(1, len(run) - 1):
            a, b, c = run[i - 1], run[i], run[i + 1]
            if (b[1] - a[1], b[2] - a[2]) != (c[1] - b[1], c[2] - b[2]):
                pts.append(self.pos(b[1], b[2]))
        pts.append(self.pos(run[-1][1], run[-1][2]))
        self.tracks.append((name, layer, pts, width))

    def apply(self):
        d = self.d
        for (name, layer, pts, w) in self.tracks:
            for (xa, ya), (xb, yb) in zip(pts, pts[1:]):
                t = pcbnew.PCB_TRACK(d.board)
                t.SetStart(V(xa, ya))
                t.SetEnd(V(xb, yb))
                t.SetWidth(mm(w))
                t.SetLayer(pcbnew.F_Cu if layer == 0 else pcbnew.B_Cu)
                t.SetNet(d.net(name))
                d.board.Add(t)
        for (name, x, y) in self.vias:
            v = pcbnew.PCB_VIA(d.board)
            v.SetPosition(V(x, y))
            v.SetWidth(mm(VIA_D))
            v.SetDrill(mm(VIA_DRILL))
            v.SetNet(d.net(name))
            d.board.Add(v)


def snap_pad_stubs(d, router):
    """Connects the centre of each pad to the track that ends at its grid cell (the cell may be up to half a grid step away)."""
    for fp in d.fps:
        for pad in fp.Pads():
            net = pad.GetNetname()
            if not net or net == 'GND':
                continue
            px, py = pad.GetPosition().x / 1e6, pad.GetPosition().y / 1e6
            gx, gy = [round(v / GRID) * GRID for v in (px, py)]
            if abs(gx - px) < 1e-6 and abs(gy - py) < 1e-6:
                continue
            for layer in router.pad_layers(pad):
                router.tracks.append((net, layer, [(px, py), (gx, gy)], W_SIG))


POWER_NETS = ['VIN5', 'VIN5F', 'VIN5RAW', 'VCHG', 'VBATP', 'BATTN', '5V', '3V3', '3V3_ESP']


def route_all(d):
    r = Router(d)
    failed = []
    order = [n for n in POWER_NETS if n in d.nets]
    signals = sorted([n for n in d.nets if n not in POWER_NETS and n != 'GND'])
    for name in order:
        if not r.route_net(name, W_PWR):
            failed.append(name)
    for name in signals:
        if not r.route_net(name, W_SIG):
            failed.append(name)
    if not r.route_ground_stubs():
        failed.append('GND (surface-mount pads)')
    snap_pad_stubs(d, r)
    r.apply()
    return failed


def add_ground_zone(d):
    for layer in (pcbnew.F_Cu, pcbnew.B_Cu):
        z = pcbnew.ZONE(d.board)
        z.SetLayer(layer)
        z.SetNet(d.net('GND'))
        z.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL)
        z.SetMinThickness(mm(0.25))
        z.SetThermalReliefGap(mm(0.4))
        z.SetThermalReliefSpokeWidth(mm(0.5))
        z.SetLocalClearance(mm(CLEAR))
        o = z.Outline()
        o.NewOutline()
        for (x, y) in ((0.3, 0.3), (d.W - 0.3, 0.3), (d.W - 0.3, d.H - 0.3), (0.3, d.H - 0.3)):
            o.Append(mm(x), mm(y))
        d.board.Add(z)
    pcbnew.ZONE_FILLER(d.board).Fill(d.board.Zones())


def finish(d, out_dir):
    ds = d.board.GetDesignSettings()
    nc = ds.m_NetSettings.GetDefaultNetclass()
    nc.SetClearance(mm(CLEAR))
    nc.SetTrackWidth(mm(W_SIG))
    nc.SetViaDiameter(mm(VIA_D))
    nc.SetViaDrill(mm(VIA_DRILL))
    ds.m_TrackMinWidth = mm(0.2)
    path = out_dir + d.name + '.kicad_pcb'
    pcbnew.SaveBoard(path, d.board)
    import json
    pro = {'meta': {'filename': d.name + '.kicad_pro', 'version': 3},
           'board': {'design_settings': {'rule_severities': {
               # the pins of two sockets 2.8 mm apart (the pads of the real modules) overlap in courtyard by a fraction of a mm
               'courtyards_overlap': 'ignore', 'pth_inside_courtyard': 'ignore', 'silk_overlap': 'ignore', 'silk_over_copper': 'ignore', 'text_height': 'warning',
               'lib_footprint_issues': 'ignore', 'lib_footprint_mismatch': 'ignore'}}}}
    open(out_dir + d.name + '.kicad_pro', 'w').write(json.dumps(pro, indent=2))
    return path


def netlist(d, out_dir):
    """net -> the pads on it, written for a person to review."""
    nets = {}
    for fp in d.fps:
        for pad in fp.Pads():
            if pad.GetNetname():
                nets.setdefault(pad.GetNetname(), []).append('%s.%s' % (fp.GetReference(), pad.GetNumber()))
    lines = ['Netlist of %s (net: pads, reference.pad)' % d.name, '']
    for name in sorted(nets):
        lines.append('%-10s %s' % (name, '  '.join(sorted(nets[name]))))
    with open(out_dir + 'netlist.txt', 'w', encoding='utf-8', newline='\n') as f:
        f.write(chr(10).join(lines) + chr(10))


def bom(d, out_dir):
    """The parts to buy for the board: the footprints grouped by kind, with their values."""
    rows = {}
    for fp in d.fps:
        name = str(fp.GetFPID().GetLibItemName())
        value = fp.GetValue()
        ref = fp.GetReference()
        if name.startswith('PhoenixContact_MSTBA'):
            n = int(name.split('_')[3].split('-')[0])
            key = ('Pluggable terminal header, 5.08 mm, horizontal, %d positions (Phoenix MSTBA 2,5/%d-G-5,08 or compatible)' % (n, n),
                   'The matching plug with screws, %d positions (MSTB 2,5/%d-ST-5,08 or compatible)' % (n, n))
        elif name == 'PinSocket_1x01_P2.54mm_Vertical':
            key = ('Female pin socket, 1 pin, 2.54 mm (one per module pad)', 'Pin headers soldered on the module pads')
        elif name.startswith('PinSocket_1x'):
            key = ('Female pin socket strip, %d pins, 2.54 mm (the ESP module plugs in)' % int(name.split('_')[1].replace('1x', '')), '')
        elif name.startswith('R_Axial'):
            key = ('Resistor %s, 1/4 W, through-hole' % value, '')
        elif name.startswith('C_Disc'):
            key = ('Ceramic capacitor %s, disc, 5 mm pitch' % value, '')
        elif name.startswith('CP_Radial'):
            key = ('Electrolytic capacitor %s, radial 6.3 mm, 105 C, low ESR' % value, '')
        elif name == 'D_SMA':
            key = ('%s, SMA (DO-214AC) package' % value, '')
        elif name.startswith('D_DO-15'):
            key = ('TVS diode %s, 5 V standoff, DO-15 (stands on its end)' % value.split()[0], '')
        elif name.startswith('Fuse_1812'):
            key = ('Resettable fuse (PTC) %s, 1812' % value, '')
        elif name.startswith('Molex_PicoBlade'):
            key = ('Micro JST 1.25 mm 2-pin header, vertical (PicoBlade / MX1.25 type)', 'The matching plug with the battery pigtail')
        elif name.startswith('BarrelJack'):
            key = ('DC barrel jack 5.5/2.1 mm, horizontal (optional, instead of the Power in terminal)', '')
        elif name.startswith('TestPoint'):
            key = ('Test pad (nothing to buy)', '')
        elif name.startswith('MountingHole'):
            key = ('M3 mounting hole (nothing to buy; M3 screws and spacers)', '')
        elif name.startswith('PinHeader_1x02'):
            key = ('Pin header 1x02, 2.54 mm, and a jumper', '')
        else:
            key = (name, '')
        rows.setdefault(key, []).append(ref)
    lines = ['# Parts for %s' % d.name, '', 'Counts come from the board; the modules and the sensors are not in this list.', '',
             '| Qty | Part | Also needed | References |', '|---|---|---|---|']
    for (what, extra), refs in sorted(rows.items(), key=lambda kv: kv[0][0]):
        lines.append('| %d | %s | %s | %s |' % (len(refs), what, extra, ', '.join(sorted(refs))))
    lines += ['', 'Modules to buy: TP4056 (USB-C, with protection, OUT+/OUT- pads), MT3608 step-up, Mini560 step-down (3.3 V version), the ESP module.']
    with open(out_dir + 'bom.md', 'w', encoding='utf-8', newline=chr(10)) as f:
        f.write(chr(10).join(lines) + chr(10))


def export(d, out_dir):
    """Gerbers, drill files and a zip for the shop, and two pictures (the 3D view from the top and the bottom)."""
    import zipfile
    gdir = out_dir + 'gerber/'
    os.makedirs(gdir, exist_ok=True)
    for f in os.listdir(gdir):
        os.remove(gdir + f)
    pcb = out_dir + d.name + '.kicad_pcb'
    subprocess.run([CLI, 'pcb', 'export', 'gerbers', '--layers', 'F.Cu,B.Cu,F.Mask,B.Mask,F.Silkscreen,B.Silkscreen,Edge.Cuts',
                    '--subtract-soldermask', '-o', gdir, pcb], check=True, capture_output=True)
    subprocess.run([CLI, 'pcb', 'export', 'drill', '--format', 'excellon', '--drill-origin', 'absolute', '--excellon-units', 'mm',
                    '--excellon-separate-th', '-o', gdir, pcb], check=True, capture_output=True)
    zpath = out_dir + d.name + '-gerber.zip'
    with zipfile.ZipFile(zpath, 'w', zipfile.ZIP_DEFLATED) as z:
        for f in sorted(os.listdir(gdir)):
            if f.endswith('.gbrjob'):
                continue
            z.write(gdir + f, f)
    for side in ('top', 'bottom'):
        subprocess.run([CLI, 'pcb', 'render', '--side', side, '--quality', 'basic', '--width', '1600', '--height', '1500', '-o',
                        ROOT + 'docs/pcb-%s-%s.png' % (d.name, side), pcb], check=True, capture_output=True)
    return zpath


def drc(d, out_dir):
    rpt = out_dir + d.name + '.drc.txt'
    subprocess.run([CLI, 'pcb', 'drc', '--severity-all', '--format', 'report', '-o', rpt, out_dir + d.name + '.kicad_pcb'], check=True, capture_output=True)
    text = open(rpt, encoding='utf-8').read()
    found = [line for line in text.splitlines() if line.startswith('** Found')]
    violations = sum(1 for line in text.splitlines() if line.startswith('['))
    print(d.name, 'DRC:', found, 'violations listed:', violations)
    return rpt


def main():
    which = sys.argv[1] if len(sys.argv) > 1 else 'all'
    builders = {'c3': build_c3, 'esp32u': build_esp32u}
    todo = list(builders) if which == 'all' else [which]
    for key in todo:
        d = builders[key]()
        out = ROOT + 'pcb/' + d.name + '/'
        os.makedirs(out, exist_ok=True)
        if '--no-route' not in sys.argv:
            failed = route_all(d)
            print(d.name, 'routing failed for:', failed or 'nothing')
            add_ground_zone(d)
        path = finish(d, out)
        print('wrote', path)
        if '--no-export' not in sys.argv and '--no-route' not in sys.argv:
            drc(d, out)
            netlist(d, out)
            bom(d, out)
            print('gerbers:', export(d, out))


if __name__ == '__main__':
    main()
