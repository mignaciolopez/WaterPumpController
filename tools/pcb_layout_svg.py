"""Draws the placement images docs/pcb-c3-supermini.svg and docs/pcb-esp32u.svg: the board outline, the module, the pluggable
5.08 mm screw terminals, the sockets for ready-made modules and the parts, in millimetres. Run: python tools/pcb_layout_svg.py
These are placement drawings, not a PCB: no copper, no footprints checked against a datasheet. The sizes are approximate; check
them against the real modules before drawing the board."""
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace(os.sep, '/') + '/'
S = 11.0            # pixels per millimetre
M = 40              # margin in pixels
PITCH = 5.08

STYLE = """<style>
  text { font-family: -apple-system, "Segoe UI", Roboto, Helvetica, Arial, sans-serif; font-size: 13px; fill: #d8dee4; }
  .t { font-size: 20px; font-weight: 600; fill: #ffffff; }
  .s { font-size: 11px; fill: #9aa5b1; }
  .g { font-size: 10px; fill: #e8d9a8; }
  .gp { font-size: 10px; fill: #e8d9a8; }
  .board { fill: #0a5240; stroke: #2f8f6f; stroke-width: 1.5; }
  .hole { fill: #0a5240; stroke: #2f8f6f; stroke-width: 1.5; }
  .term { fill: #0b4580; stroke: #4a8ad8; stroke-width: 1.5; }
  .screw { fill: none; stroke: #7fb3f0; stroke-width: 1.5; }
  .pad { fill: #7a4410; stroke: #f0a830; stroke-width: 1.5; }
  .padoff { fill: none; stroke: #2f6f5c; stroke-width: 1; }
  .res { fill: #7a4410; stroke: #f0a830; stroke-width: 1.5; }
  .cap { fill: #3a3f47; stroke: #aab3bd; stroke-width: 1.5; }
  .mod { fill: #1f4f46; stroke: #8fb8ac; stroke-width: 1.5; stroke-dasharray: 6 4; }
  .sock { fill: #2b2f36; stroke: #aab3bd; stroke-width: 1.5; }
  .jst { fill: #d9d2b8; stroke: #8a8468; stroke-width: 1.5; }
  .dc { fill: none; stroke: #f0a830; stroke-width: 1.5; stroke-dasharray: 4 3; }
  .flow { fill: none; stroke: #f0c040; stroke-width: 1.6; stroke-dasharray: 5 4; marker-end: url(#arrow); }
</style>
<defs><marker id="arrow" viewBox="0 0 10 10" refX="8" refY="5" markerWidth="7" markerHeight="7" orient="auto-start-reverse"><path d="M0,0 L10,5 L0,10 z" fill="#f0c040"/></marker></defs>"""


class Img:
    def __init__(self, w_mm, h_mm, title, subtitle):
        self.w, self.h = w_mm, h_mm
        self.items = []
        self.title, self.subtitle = title, subtitle

    def px(self, v):
        return round(v * S + M, 1)

    def pw(self, v):
        return round(v * S, 1)

    def add(self, s):
        self.items.append(s)

    def text(self, x, y, s, cls='', anchor='middle'):
        s = s.replace('&', '&amp;').replace('<', '&lt;')
        self.add('<text%s x="%s" y="%s" text-anchor="%s">%s</text>' % (' class="%s"' % cls if cls else '', self.px(x), round(y * S + M + 4, 1), anchor, s))

    def rect(self, x, y, w, h, cls, rx=0.6):
        self.add('<rect class="%s" x="%s" y="%s" width="%s" height="%s" rx="%s"/>' % (cls, self.px(x), self.px(y), self.pw(w), self.pw(h), round(rx * S, 1)))

    def circle(self, x, y, d, cls):
        self.add('<circle class="%s" cx="%s" cy="%s" r="%s"/>' % (cls, self.px(x), self.px(y), self.pw(d / 2)))

    def hole(self, x, y):
        self.circle(x, y, 3.4, 'hole')

    def pad(self, x, y, d=1.8, on=True):
        self.circle(x, y, d, 'pad' if on else 'padoff')

    def flow(self, pts, label=None, lx=None, ly=None, anchor='start'):
        self.add('<polyline class="flow" points="%s"/>' % ' '.join('%s,%s' % (self.px(x), self.px(y)) for x, y in pts))
        if label:
            self.text(lx, ly, label, 's', anchor)

    def terminal(self, x, y, labels, entry='up', title=None):
        """A pluggable terminal header, one position per label ('name' or 'name|gpio'); its wires enter from the side `entry`."""
        n = len(labels)
        if entry in ('up', 'down'):
            w, h = n * PITCH, 10.0
            self.rect(x, y, w, h, 'term')
            for i, lab in enumerate(labels):
                cx = x + PITCH * (i + 0.5)
                self.circle(cx, y + (4.0 if entry == 'up' else 6.0), 3.6, 'screw')
                name, _, gpio = lab.partition('|')
                if entry == 'up':
                    self.text(cx, y + h + 1.6, name, 's')
                    if gpio:
                        self.text(cx, y + h + 3.4, gpio, 'gp')
                else:
                    self.text(cx, y - 1.0, name, 's')
                    if gpio:
                        self.text(cx, y - 2.8, gpio, 'gp')
            if title:
                self.text(x + w / 2, y - 1.0 if entry == 'up' else y + h + 1.8, title, '')
            return w, h
        w, h = 10.0, n * PITCH
        self.rect(x, y, w, h, 'term')
        for i, lab in enumerate(labels):
            cy = y + PITCH * (i + 0.5)
            self.circle(x + 6.0, cy, 3.6, 'screw')
            name, _, gpio = lab.partition('|')
            self.add('<text class="s" x="%s" y="%s" text-anchor="end">%s%s</text>' % (self.px(x - 1.0), round(cy * S + M + 4, 1), name, ('  ' + gpio) if gpio else ''))
        if title:
            self.text(x + w / 2, y - 1.2, title, '')
        return w, h

    def resistor(self, x, y, label, w=6.0, h=2.4):
        self.rect(x, y, w, h, 'res', 1.1)
        if label:
            self.text(x + w + 0.6, y + h / 2 - 0.4, label, '', 'start')

    def electrolytic(self, x, y, label):
        """A radial electrolytic capacitor, 6.3 mm."""
        self.circle(x + 3.15, y + 3.15, 6.3, 'cap')
        self.text(x + 3.15, y + 3.0, '+', 's')
        self.text(x + 3.15, y + 8.2, label, 's')

    def socket(self, x, y, w, h, title, left, right, note=None):
        """The room for a ready-made module: its outline and one female socket per pad, at the pad's own position (the pads of these
        modules are not on a 2.54 mm grid). `left` and `right` are lists of (label, y from the top of the module) at its two short ends."""
        self.rect(x, y, w, h, 'mod')
        self.text(x + w / 2, y + h / 2 - 0.8, title, '')
        if note:
            self.text(x + w / 2, y + h / 2 + 1.5, note, 's')
        for edge_x, pads, anchor in ((x, left, 'start'), (x + w, right, 'end')):
            sx = edge_x + (1.7 if anchor == 'start' else -1.7)
            for label, py in pads:
                self.rect(sx - 1.3, y + py - 1.3, 2.6, 2.6, 'sock', 0.3)
                self.pad(sx, y + py, 1.5)
                self.add('<text class="s" x="%s" y="%s" text-anchor="%s">%s</text>' % (
                    self.px(sx + (2.0 if anchor == 'start' else -2.0)), round((y + py) * S + M + 4, 1), anchor, label))

    def jst(self, x, y, title):
        """Micro JST 1.25 mm, 2 pins: the board's socket for the battery's plug (about 4 x 4.8 mm)."""
        self.rect(x, y, 4.0, 4.8, 'jst', 0.4)
        self.pad(x + 1.375, y + 2.4, 1.2)
        self.pad(x + 2.625, y + 2.4, 1.2)
        self.text(x + 2.0, y + 6.6, title, 's')

    def render(self, extra_h_px):
        width = round(self.w * S + 2 * M)
        height = round(self.h * S + 2 * M + extra_h_px)
        return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %d %d" width="%d" height="%d" role="img" aria-label="%s">\n%s\n'
                '<rect width="100%%" height="100%%" fill="#1a1a1a"/>\n%s\n</svg>\n' % (width, height, width, height, self.title, STYLE, '\n'.join(self.items)))


def frame(img):
    img.add('<text class="t" x="%s" y="%s">%s</text>' % (M, 20, img.title))
    img.add('<text class="s" x="%s" y="%s">%s</text>' % (M, M - 8, img.subtitle))
    img.rect(0, 0, img.w, img.h, 'board', 2.0)


def legend(img, y_mm):
    rows = [('term', 'Pluggable terminal, 5.08 mm (header on the board, plug with screws; wires from the M12 / M8 panel connector)'),
            ('pad', 'Pad to solder (leave unsoldered when a profile does not use it)'),
            ('res', 'Resistor or capacitor'),
            ('mod', 'Module soldered on its pins (the ESP board), or the room for a ready-made module'),
            ('sock', 'Female header socket: the module plugs in, nothing hangs off the board'),
            ('jst', 'Micro JST 1.25 mm 2-pin socket for the battery plug (use it or the screw terminal, not both)'),
            ('flow', 'Power path: Power in or the charger USB -> TP4056 -> MT3608 (5 V) -> Mini560 (3.3 V) -> every circuit')]
    for i, (cls, text) in enumerate(rows):
        y = y_mm + i * 2.2
        if cls == 'pad':
            img.add('<circle class="pad" cx="%s" cy="%s" r="8"/>' % (M + 15, round(y * S + M + 8, 1)))
        elif cls == 'flow':
            img.add('<polyline class="flow" points="%s,%s %s,%s"/>' % (M, round(y * S + M + 8, 1), M + 30, round(y * S + M + 8, 1)))
        else:
            img.add('<rect class="%s" x="%s" y="%s" width="30" height="16" rx="3"/>' % (cls, M, round(y * S + M, 1)))
        img.add('<text x="%s" y="%s">%s</text>' % (M + 40, round(y * S + M + 13, 1), text))


def power_chain(img, x, y, power_x, power_y, note_y):
    """The charger, step-up and step-down sockets (their pads as on the real modules), the capacitors on the 3.3 V rail, and the Power in
    terminal below the charger."""
    # TP4056, USB-C version, 26 x 17 mm: USB-C on the left end; IN+ and IN- beside it; OUT+, B+, B- and OUT- on the right end
    img.socket(x, y, 26.0, 17.0, 'TP4056 charger', [('IN+', 1.7), ('IN-', 14.6)],
               [('OUT+', 3.1), ('B+', 5.9), ('B-', 12.2), ('OUT-', 15.0)], 'USB-C on the left')
    # MT3608, about 32 x 16 mm: VIN on the left, VOUT on the right
    img.socket(x + 36.0, y, 32.0, 16.0, 'MT3608 step-up', [('VIN-', 4.8), ('VIN+', 11.5)], [('VOUT-', 4.0), ('VOUT+', 10.2)], 'adjust to 5 V')
    # Mini560, 17 x 11.5 mm: IN on the left (+ at the bottom), OUT on the right
    img.socket(x + 74.0, y + 2.0, 17.0, 11.5, 'Mini560', [('IN-', 2.2), ('IN+', 9.3)], [('OUT-', 2.2), ('OUT+', 9.3)], '5 V to 3.3 V')
    # the flow between them
    img.flow([(x + 27.4, y + 6.5), (x + 31.0, y + 6.5), (x + 31.0, y + 11.5), (x + 38.0, y + 11.5)])
    img.text(x + 29.5, y + 19.2, 'OUT+ OUT- to VIN', 's')
    img.flow([(x + 66.6, y + 10.5), (x + 70.0, y + 10.5), (x + 70.0, y + 11.3), (x + 75.2, y + 11.3)])
    # capacitors on the 3.3 V output
    img.electrolytic(x + 96.0, y + 2.0, '100 uF')
    img.resistor(x + 104.5, y + 3.4, '', 4.5, 2.2)
    img.text(x + 106.7, y + 7.8, '100 nF', 's')
    img.flow([(x + 89.4, y + 11.3), (x + 94.0, y + 11.3)], 'to 3V3 rail', x + 94.6, y + 13.8)
    # Power in, below the charger: 5 V into IN+ and IN-
    img.terminal(power_x, power_y, ['+', '-'], 'down', None)
    img.text(power_x + 5.0, power_y + 11.8, 'Power in (M8)', 's')
    img.rect(power_x + 14.0, power_y + 0.5, 12.0, 9.0, 'dc')
    img.text(power_x + 20.0, power_y + 5.0, 'DC jack', 's')
    img.flow([(power_x + 3.0, power_y), (power_x + 3.0, y + 20.8), (x - 2.4, y + 20.8), (x - 2.4, y + 1.7), (x + 0.2, y + 1.7)])
    img.text(power_x + 28.0, power_y + 4.0, "Power in 5 V, or the TP4056's own USB", 's', 'start')


def c3():
    img = Img(132, 92, 'Board 1: sensor node, SuperMini variant - 132 x 92 mm',
              'Placement only (proposed). The ESP, the sensors and the relay run at 3.3 V. Module and part sizes are approximate.')
    frame(img)
    for (x, y) in ((4, 4), (98, 4), (4, 88), (128, 88)):
        img.hole(x, y)

    img.terminal(8.0, 3.0, ['3V3', 'GND', 'OUT|G3'], 'up', 'XKC low (M12)')
    img.terminal(26.0, 3.0, ['3V3', 'GND', 'OUT|G4'], 'up', 'XKC high (M12)')
    img.terminal(44.0, 3.0, ['3V3', 'GND', 'TRIG/RX|G6', 'ECHO/TX|G7'], 'up', 'Radar A02YYUW (M12)')
    img.terminal(68.0, 3.0, ['3V3', 'GND', 'DATA|G5'], 'up', 'DHT11 / DHT22 (M12)')

    mx, my = 8.0, 26.0
    img.rect(mx, my, 22.5, 18.0, 'mod')
    left = ['5V', 'GND', '3V3', '4', '3', '2', '1', '0']
    right = ['5', '6', '7', '8', '9', '10', '20', '21']
    used = {'GND', '3V3', '4', '3', '1', '5', '6', '7'}
    for i in range(8):
        px = mx + 2.2 + i * 2.54
        img.pad(px, my + 1.4, 1.5, left[i] in used)
        img.pad(px, my + 16.6, 1.5, right[i] in used)
    img.text(mx + 11.25, my + 9.0, 'ESP32-C3 SuperMini', '')
    img.text(mx + 11.25, my + 11.4, 'USB-C towards the left edge', 's')
    img.text(mx + 11.25, my - 0.8, 'GPIO: ' + ' '.join(left), 'g')
    img.text(mx + 11.25, my + 19.8, 'GPIO: ' + ' '.join(right), 'g')

    img.text(40, 24.2, 'Battery divider (GPIO 1)', '', 'start')
    img.resistor(40, 25.4, 'R1 100 k', 5.0)
    img.resistor(40, 28.8, 'R2 100 k', 5.0)
    img.resistor(40, 32.2, 'C 100 nF', 5.0)
    img.resistor(40, 36.6, '10 k  DHT pull-up (optional)', 5.0)

    img.terminal(118.0, 8.0, ['+', '-'], 'right', None)
    img.text(115.0, 5.8, 'Battery', 's')
    img.jst(103.0, 9.0, 'Battery JST 1.25')

    power_chain(img, 8.0, 52.0, 8.0, 77.0, 74.4)
    img.text(66, 78.0, 'B+ and B- go to the battery connectors.', 's', 'start')
    img.text(66, 80.4, 'The 3.3 V rail feeds the ESP and the sensors.', 's', 'start')
    legend(img, 95.0)
    return img.render(185)


def esp32u():
    img = Img(132, 108, 'Board 1: pump board, ESP32-U variant - 132 x 108 mm',
              'Placement only (proposed). The ESP, the sensors and the relay run at 3.3 V. Module and part sizes are approximate.')
    frame(img)
    for (x, y) in ((4, 4), (100, 4), (4, 104), (128, 104)):
        img.hole(x, y)

    img.terminal(8.0, 3.0, ['3V3', 'GND', 'OUT|G26'], 'up', 'XKC low (M12)')
    img.terminal(26.0, 3.0, ['3V3', 'GND', 'OUT|G27'], 'up', 'XKC high (M12)')
    img.terminal(44.0, 3.0, ['3V3', 'GND', 'TRIG/RX|G18', 'ECHO/TX|G19'], 'up', 'Radar A02YYUW (M12)')
    img.terminal(68.0, 3.0, ['3V3', 'GND', 'DATA|G21'], 'up', 'DHT11 / DHT22 (M12)')

    mx, my = 8.0, 28.0
    img.rect(mx, my, 51.0, 28.0, 'mod')
    top = ['5V', 'CMD', 'D3', 'D2', '13', 'GND', '12', '14', '27', '26', '25', '33', '32', '35', '34', 'VN', 'VP', 'EN', '3V3']
    bottom = ['CLK', 'D0', 'D1', '15', '2', '0', '4', '16', '17', '5', '18', '19', 'GND', '21', 'RX', 'TX', '22', '23', 'GND']
    used_top = {'GND', '27', '26', '25', '33', '32', '34', '3V3'}
    used_bottom = {'18', '19', 'GND', '21', '22'}
    for i in range(19):
        px = mx + 2.2 + i * 2.54
        img.pad(px, my + 1.3, 1.5, top[i] in used_top)
        img.pad(px, my + 26.7, 1.5, bottom[i] in used_bottom)
        if top[i] in used_top:
            img.text(px, my + 4.4, top[i], 'g')
        if bottom[i] in used_bottom:
            img.text(px, my + 23.4, bottom[i], 'g')
    img.text(mx + 25.5, my + 13.0, 'ESP-32U DevKit, 38 pins', '')
    img.text(mx + 25.5, my + 15.6, 'USB towards the left edge', 's')

    img.terminal(118.0, 8.0, ['3V3', 'GND', 'SIG|G25'], 'right', None)
    img.text(123.0, 5.8, 'Relay (M8 3-pin)', 's')
    img.terminal(118.0, 29.0, ['R|G32', 'G|G33', 'B|G22', 'GND'], 'right', None)
    img.text(123.0, 26.4, 'RGB LED (common cathode)', 's')
    img.terminal(118.0, 54.0, ['+', '-'], 'right', None)
    img.text(123.0, 51.4, 'Battery', 's')
    img.jst(103.0, 55.0, 'Battery JST 1.25')

    img.text(66, 26.2, 'LED resistors', '', 'start')
    for i, (lab, val) in enumerate((('R', '150'), ('G', '100'), ('B', '100'))):
        img.resistor(66, 28.0 + i * 3.4, '%s  %s ohm' % (lab, val), 6.0, 2.4)
    img.text(66, 40.0, 'Battery divider (G34)', '', 'start')
    img.resistor(66, 41.8, 'R1 100 k', 5.0)
    img.resistor(66, 45.2, 'R2 100 k', 5.0)
    img.resistor(66, 48.6, 'C 100 nF', 5.0)

    power_chain(img, 8.0, 68.0, 8.0, 93.0, 90.4)
    img.text(66, 94.0, 'B+ and B- go to the battery connectors.', 's', 'start')
    img.text(66, 96.4, 'The 3.3 V rail feeds the ESP, the relay and the sensors.', 's', 'start')
    img.text(66, 98.8, 'Relay module outside the box; mains never on this board.', 's', 'start')
    legend(img, 111.0)
    return img.render(185)


if __name__ == '__main__':
    for name, svg in (('pcb-c3-supermini.svg', c3()), ('pcb-esp32u.svg', esp32u())):
        open(ROOT + 'docs/' + name, 'w', encoding='utf-8', newline='\n').write(svg)
        print('wrote', name)
