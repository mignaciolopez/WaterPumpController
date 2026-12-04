"""Draws docs/wiring-esp32u.svg and docs/wiring-c3-supermini.svg from the pins in the two profiles (src/app/profiles).
Run it again after changing a pin there: python tools/wiring_svg.py. The parts, resistors and notes are written in this file."""
import re

import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace(os.sep, '/') + '/'

STYLE = """<style>
  :root { --bg:#ffffff; --fg:#1f2328; --muted:#656d76; --box:#f6f8fa; --boxline:#8c959f; --board:#e6f4ea; --boardline:#2da44e;
          --pwr:#cf222e; --gnd:#57606a; --sig:#0969da; --warn:#bf8700; --warnbg:#fff8c5; }
  @media (prefers-color-scheme: dark) {
    :root { --bg:#0d1117; --fg:#e6edf3; --muted:#8b949e; --box:#161b22; --boxline:#6e7681; --board:#0f2d1c; --boardline:#3fb950;
            --pwr:#ff7b72; --gnd:#8b949e; --sig:#58a6ff; --warn:#d29922; --warnbg:#3b2e0a; }
  }
  text { font-family: -apple-system, "Segoe UI", Roboto, Helvetica, Arial, sans-serif; font-size: 13px; fill: var(--fg); }
  .t { font-size: 18px; font-weight: 600; }
  .s { font-size: 12px; fill: var(--muted); }
  .p { font-size: 12px; font-family: ui-monospace, Consolas, monospace; }
  .box { fill: var(--box); stroke: var(--boxline); stroke-width: 1.5; }
  .board { fill: var(--board); stroke: var(--boardline); stroke-width: 2.5; }
  .warn { fill: var(--warnbg); stroke: var(--warn); stroke-width: 1.5; }
  .pwr { stroke: var(--pwr); stroke-width: 2.5; fill: none; }
  .gnd { stroke: var(--gnd); stroke-width: 2.5; fill: none; }
  .sig { stroke: var(--sig); stroke-width: 2.5; fill: none; }
  .dash { stroke: var(--muted); stroke-width: 2; fill: none; stroke-dasharray: 7 6; }
  .part { fill: var(--bg); stroke: var(--boxline); stroke-width: 1.5; }
  .dpwr { fill: var(--pwr); } .dgnd { fill: var(--gnd); } .dsig { fill: var(--sig); }
  .rsv { fill: var(--muted); }
</style>"""


class Svg:
    def __init__(self, w, h, title, desc):
        self.w, self.h = w, h
        self.items = []
        self.title, self.desc = title, desc

    def add(self, s):
        self.items.append(s)

    def rect(self, x, y, w, h, cls, rx=6):
        self.add('<rect class="%s" x="%s" y="%s" width="%s" height="%s" rx="%s"/>' % (cls, x, y, w, h, rx))

    def text(self, x, y, s, cls='', anchor='start'):
        s = s.replace('&', '&amp;').replace('<', '&lt;')
        self.add('<text%s x="%s" y="%s" text-anchor="%s">%s</text>' % (' class="%s"' % cls if cls else '', x, y, anchor, s))

    def line(self, pts, cls):
        self.add('<polyline class="%s" points="%s"/>' % (cls, ' '.join('%s,%s' % p for p in pts)))

    def dot(self, x, y, cls):
        self.add('<circle class="%s" cx="%s" cy="%s" r="4"/>' % (cls, x, y))

    def ground(self, x, y):
        self.line([(x, y), (x, y + 8)], 'gnd')
        for i, half in enumerate((12, 8, 4)):
            self.line([(x - half, y + 8 + i * 5), (x + half, y + 8 + i * 5)], 'gnd')

    def resistor(self, x, y, w, label, vertical=False):
        if vertical:
            self.add('<rect class="part" x="%s" y="%s" width="18" height="%s" rx="3"/>' % (x - 9, y, w))
            self.text(x + 16, y + w / 2 + 4, label, 'p')
        else:
            self.add('<rect class="part" x="%s" y="%s" width="%s" height="18" rx="3"/>' % (x, y - 9, w))
            self.text(x + w / 2, y - 14, label, 'p', 'middle')

    def render(self):
        return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %d %d" width="%d" height="%d" role="img" aria-labelledby="t d">\n'
                '<title id="t">%s</title>\n<desc id="d">%s</desc>\n%s\n<rect width="100%%" height="100%%" fill="var(--bg)"/>\n%s\n</svg>\n'
                % (self.w, self.h, self.w, self.h, self.title, self.desc, STYLE, '\n'.join(self.items)))


def profile_pins(name):
    s = open(ROOT + 'src/app/profiles/%s.h' % name, encoding='utf-8').read()
    pins = {}
    for key in ('pumpRelayPin', 'xkcLowPin', 'xkcHighPin', 'distanceRxPin', 'distanceTxPin', 'weatherPin', 'ledRedPin', 'ledGreenPin',
                'ledBluePin', 'batteryPin'):
        m = re.search(r'/\*\s*%s\s*\*/\s*(kNoPin|\d+)' % key, s)
        pins[key] = None if m is None or m.group(1) == 'kNoPin' else int(m.group(1))
    pins['hostname'] = re.search(r'/\*\s*hostname\s*\*/\s*"([^"]+)"', s).group(1)
    return pins


def part_box(g, x, y, w, rows, title, subtitle=None):
    """A part with its terminals on the right edge: rows = [(y, label, kind)]; returns nothing, draws box and labels."""
    top = min(r[0] for r in rows) - 24
    bottom = max(r[0] for r in rows) + 14
    g.rect(x, top, w, bottom - top, 'box')
    g.text(x + 10, top + 17, title, '')
    if subtitle:
        g.text(x + 10, top + 31, subtitle, 's')
    for ry, label, kind in rows:
        g.text(x + w - 12, ry + 4, label, 'p', 'end')
        g.dot(x + w, ry, 'd' + kind)


def c3():
    p = profile_pins('Esp32C3SuperMini')
    g = Svg(960, 665, 'ESP32-C3 SuperMini sensor node wiring (%s.local)' % p['hostname'],
            'The SuperMini with two XKC_Y23 sensors, a DHT11 and an A02YYUW distance sensor on the left, and the battery divider on GPIO 1 on the right.')
    bx, by, bw, bh = 380, 60, 200, 520
    g.rect(bx, by, bw, bh, 'board', 10)
    g.text(bx + bw / 2, by + 28, 'ESP32-C3 SuperMini', 't', 'middle')
    g.text(bx + bw / 2, by + 46, '%s.local - sensor node' % p['hostname'], 's', 'middle')
    g.text(bx + bw / 2, by + bh - 36, 'USB-C: console, power, first flash', 's', 'middle')
    g.text(bx + bw / 2, by + bh - 20, '(hold BOOT while plugging in the first time)', 's', 'middle')

    y3v3, ygnd = 110, 140
    ys = {'xkcLowPin': 190, 'xkcHighPin': 260, 'weatherPin': 330, 'distanceTxPin': 430, 'distanceRxPin': 460}
    # board pins, left side
    g.text(bx + 12, y3v3 + 4, '3V3', 'p')
    g.dot(bx, y3v3, 'dpwr')
    g.text(bx + 12, ygnd + 4, 'GND', 'p')
    g.dot(bx, ygnd, 'dgnd')
    for key, y in ys.items():
        g.text(bx + 12, y + 4, 'GPIO %d' % p[key], 'p')
        g.dot(bx, y, 'dsig')

    # rails between the parts and the board
    v, gn = 320, 345
    g.line([(bx, y3v3), (v, y3v3), (v, 515)], 'pwr')
    g.line([(bx, ygnd), (gn, ygnd), (gn, 515)], 'gnd')
    g.text(v - 6, y3v3 - 8, '3V3', 's', 'end')
    g.text(gn + 4, ygnd + 22, 'GND', 's')

    px, pw = 40, 200
    parts = [
        ('XKC_Y23 - low', 'start level', [(176, 'VCC', 'pwr'), (190, 'OUT', 'sig'), (204, 'GND', 'gnd')], 'xkcLowPin'),
        ('XKC_Y23 - high', 'stop level', [(246, 'VCC', 'pwr'), (260, 'OUT', 'sig'), (274, 'GND', 'gnd')], 'xkcHighPin'),
        ('DHT11', 'temperature, humidity', [(316, 'VCC', 'pwr'), (330, 'DATA', 'sig'), (344, 'GND', 'gnd')], 'weatherPin'),
    ]
    for title, sub, rows, key in parts:
        part_box(g, px, 0, pw, rows, title, sub)
        for ry, label, kind in rows:
            if kind == 'sig':
                g.line([(px + pw, ry), (bx, ry)], 'sig')
            elif kind == 'pwr':
                g.line([(px + pw, ry), (v, ry)], 'pwr')
                g.dot(v, ry, 'dpwr')
            else:
                g.line([(px + pw, ry), (gn, ry)], 'gnd')
                g.dot(gn, ry, 'dgnd')
    # the A02YYUW
    rows = [(400, 'VCC', 'pwr'), (430, 'RX (trigger)', 'sig'), (460, 'TX (echo)', 'sig'), (490, 'GND', 'gnd')]
    part_box(g, px, 0, pw, rows, 'A02YYUW', 'distance, pulse mode')
    g.line([(px + pw, 400), (v, 400)], 'pwr')
    g.dot(v, 400, 'dpwr')
    g.line([(px + pw, 430), (bx, 430)], 'sig')
    g.line([(px + pw, 460), (bx, 460)], 'sig')
    g.line([(px + pw, 490), (gn, 490)], 'gnd')
    g.dot(gn, 490, 'dgnd')
    g.text(px + 4, 540, "ESP32 pins are 3.3 V only. Check each module's", 's')
    g.text(px + 4, 556, 'supply and output voltage; use a divider or', 's')
    g.text(px + 4, 572, 'level shifter where needed.', 's')
    g.text(px + 4, 596, 'DHT11: a bare sensor needs 4.7-10 kOhm from', 's')
    g.text(px + 4, 612, 'DATA to 3V3 (most breakout boards have it).', 's')
    g.text(px + 4, 636, 'In a sealed box each sensor is an M12 4-pin port:', 's')
    g.text(px + 4, 652, 'pin 1 3V3, pin 2 GND, pin 3 signal 1, pin 4 signal 2.', 's')
    # battery divider, right side
    gy = 190
    g.text(bx + bw - 12, gy + 4, 'GPIO %d' % p['batteryPin'], 'p', 'end')
    g.dot(bx + bw, gy, 'dsig')
    nx = 700
    g.rect(620, 28, 300, 52, 'box')
    g.text(630, 46, 'Li-ion pack 3.7 V, 5200 mAh', '')
    g.text(630, 62, '2 x 18650 in parallel', 's')
    g.text(630, 74, '', 's')
    g.dot(nx, 80, 'dpwr')
    g.text(nx + 10, 94, '+', 'p')
    g.text(nx + 36, 94, '(4.2 V full)', 's')
    g.line([(nx, 80), (nx, 108)], 'pwr')
    g.resistor(nx, 108, 44, 'R1 100 kOhm', True)
    g.line([(nx, 152), (nx, 260)], 'sig')
    g.dot(nx, gy, 'dsig')
    g.line([(bx + bw, gy), (nx, gy)], 'sig')
    g.resistor(nx, 220, 44, 'R2 100 kOhm', True)
    g.line([(nx, 264), (nx, 300)], 'gnd')
    g.ground(nx, 300)
    cx = nx + 90
    g.line([(nx, gy), (cx, gy), (cx, 218)], 'sig')
    g.dot(cx, gy, 'dsig')
    g.line([(cx - 14, 218), (cx + 14, 218)], 'gnd')
    g.line([(cx - 14, 226), (cx + 14, 226)], 'gnd')
    g.line([(cx, 226), (cx, 300)], 'gnd')
    g.ground(cx, 300)
    g.text(cx + 20, 226, '100 nF', 'p')
    g.text(620, 346, 'The pin sees about half of the battery voltage', 's')
    g.text(620, 362, '(divider ratio 2: 2.1 V at 4.2 V). Battery - goes to', 's')
    g.text(620, 378, 'the board GND. Measure at the battery, never at the', 's')
    g.text(620, 394, 'charger\'s 5 V input.', 's')
    g.rect(620, 420, 300, 70, 'box')
    g.text(632, 440, 'GPIO %d: ADC1, not a strapping pin' % p['batteryPin'], '')
    g.text(632, 456, 'With no battery the pin reads about 0 V,', 's')
    g.text(632, 470, 'and the board still boots normally.', 's')
    # solar
    g.rect(620, 510, 130, 44, 'box')
    g.text(630, 530, 'Solar panel', '')
    g.text(630, 546, '14 W', 's')
    g.rect(790, 510, 130, 44, 'box')
    g.text(800, 530, 'Charger', '')
    g.text(800, 546, 'Li-ion, solar input', 's')
    g.line([(750, 532), (790, 532)], 'pwr')
    g.text(630, 580, 'The charger feeds the battery pack above.', 's')
    g.text(630, 596, 'How the pack powers the board depends on', 's')
    g.text(630, 612, 'your charger module (not drawn).', 's')
    g.text(740, 634, 'Red: 3V3 or battery +. Grey: GND. Blue: signal.', 's', 'middle')
    return g


def u32():
    p = profile_pins('Esp32UDevKit')
    g = Svg(960, 560, 'ESP32-U pump board wiring (%s.local)' % p['hostname'],
            'The ESP-32U DevKit with the pump relay module on GPIO 25 and the RGB status LED on GPIO 32, 33 and 22. The sensors are on another board.')
    bx, by, bw, bh = 380, 60, 200, 360
    g.rect(bx, by, bw, bh, 'board', 10)
    g.text(bx + bw / 2, by + 28, 'ESP-32U DevKit', 't', 'middle')
    g.text(bx + bw / 2, by + 46, '%s.local - pump board' % p['hostname'], 's', 'middle')
    g.text(bx + bw / 2, by + bh - 36, 'micro-USB (CP2102): power, console,', 's', 'middle')
    g.text(bx + bw / 2, by + bh - 20, 'flashing. External antenna on U.FL.', 's', 'middle')

    # LED, left
    ygnd = 130
    ys = {'ledRedPin': 190, 'ledGreenPin': 260, 'ledBluePin': 330}
    g.text(bx + 12, ygnd + 4, 'GND', 'p')
    g.dot(bx, ygnd, 'dgnd')
    for key, y in ys.items():
        g.text(bx + 12, y + 4, 'GPIO %d' % p[key], 'p')
        g.dot(bx, y, 'dsig')
    px, pw = 40, 150
    rows = [(190, 'R', 'sig'), (260, 'G', 'sig'), (330, 'B', 'sig'), (400, 'common', 'gnd')]
    part_box(g, px, 0, pw, rows, 'RGB LED', 'common cathode')
    for (label, value, key), (ry, _, _) in zip((('R', '150 Ohm', 'ledRedPin'), ('G', '100 Ohm', 'ledGreenPin'), ('B', '100 Ohm', 'ledBluePin')), rows):
        g.line([(px + pw, ry), (bx, ry)], 'sig')
        g.resistor(240, ry, 90, value)
    g.line([(px + pw, 400), (300, 400)], 'gnd')
    g.ground(300, 400)
    g.line([(bx, ygnd), (300, ygnd)], 'gnd')
    g.ground(300, ygnd)
    g.text(px + 4, 470, 'The LED\'s long leg goes to GND.', 's')
    g.text(px + 4, 486, 'Yellow = red plus some green (adjust ledYellowGreen).', 's')

    # relay, right
    ry = {'VCC': 160, 'GND': 190, 'IN': 230}
    g.text(bx + bw - 12, ry['VCC'] + 4, 'VIN (5 V)', 'p', 'end')
    g.dot(bx + bw, ry['VCC'], 'dpwr')
    g.text(bx + bw - 12, ry['GND'] + 4, 'GND', 'p', 'end')
    g.dot(bx + bw, ry['GND'], 'dgnd')
    g.text(bx + bw - 12, ry['IN'] + 4, 'GPIO %d' % p['pumpRelayPin'], 'p', 'end')
    g.dot(bx + bw, ry['IN'], 'dsig')
    rx, rw = 660, 250
    g.rect(rx, 90, rw, 240, 'box')
    g.text(rx + 12, 110, 'Relay module', '')
    g.text(rx + 12, 126, 'active HIGH, off at boot', 's')
    for name, kind in (('VCC', 'pwr'), ('GND', 'gnd'), ('IN', 'sig')):
        y = ry[name]
        g.dot(rx, y, 'd' + kind)
        g.text(rx + 10, y + 4, name, 'p')
        g.line([(bx + bw, y), (rx, y)], kind)
    for label, x in (('COM', rx + 60), ('NO', rx + 130), ('NC', rx + 200)):
        g.dot(x, 330, 'rsv' if label == 'NC' else 'dpwr')
        g.text(x, 318, label, 'p', 'middle')
    g.rect(rx, 420, rw, 70, 'warn')
    g.text(rx + 12, 440, 'Mains side', '')
    g.text(rx + 12, 456, 'Live in to COM, NO to the pump. Use a proper relay', 's')
    g.text(rx + 12, 470, 'module, an enclosure and a fuse. Keep it apart.', 's')
    g.line([(rx + 60, 330), (rx + 60, 420)], 'dash')
    g.line([(rx + 130, 330), (rx + 130, 420)], 'dash')
    g.text(rx + 52, 378, 'mains live in', 's', 'end')
    g.text(rx + 138, 396, 'to the pump', 's')

    # the node link
    g.text(bx + bw / 2 + 12, 462, 'No sensors on this board', '')
    g.line([(bx + bw / 2, 430), (bx + bw / 2, 490)], 'dash')
    g.rect(bx - 20, 490, bw + 40, 46, 'box')
    g.text(bx + bw / 2, 510, 'Sensor node (WaterTank.local)', '', 'middle')
    g.text(bx + bw / 2, 526, 'WiFi: level, weather, XKC states', 's', 'middle')
    g.text(480, 552, 'Dashed: not a wire (WiFi, mains). Red: supply. Grey: GND. Blue: signal.', 's', 'middle')
    return g


if __name__ == '__main__':
    for name, g in (('wiring-c3-supermini.svg', c3()), ('wiring-esp32u.svg', u32())):
        open(ROOT + 'docs/' + name, 'w', encoding='utf-8', newline='\n').write(g.render())
        print('wrote', name)
