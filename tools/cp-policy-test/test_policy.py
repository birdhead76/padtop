#!/usr/bin/python3 -I
# SPDX-FileCopyrightText: 2026 birdhead76
# SPDX-License-Identifier: GPL-3.0-only
"""pad-cp-policy against a simulated charger, pump and battery (no hardware)."""
import importlib.machinery
import importlib.util
import sys
import unittest

PATH = 'rootfs/overlay/usr/local/bin/pad-cp-policy'
sys.dont_write_bytecode = True
loader = importlib.machinery.SourceFileLoader('policy', PATH)
spec = importlib.util.spec_from_loader('policy', loader)
m = importlib.util.module_from_spec(spec)
loader.exec_module(m)

T = m.CLS + '/tcpm-source-psy-sim'


class Sim:
    """Rough electrical model plus the limits of the kernel driver."""

    def __init__(self, soc=50.0, temp=25.0, pps=True, amax=3000000, vmax=11000000,
                 rcable=0.15, rpump=0.06):
        self.t = 0.0
        self.soc, self.temp, self.pps = soc, temp, pps
        self.amax, self.vmax, self.rc, self.rp = amax, vmax, rcable, rpump
        self.online, self.v, self.a = 1, 9.0, 3.0
        self.cp, self.reason, self.beat, self.ilim = False, 'never enabled', 0, 0
        self.on_t = 0
        self.ibat = self.gauge = self.iin = 0.0
        self.dietemp = 40.0
        self.last_pps = 0.0
        self.max_ibat = 0.0
        self.log, self.writes = [], []
        self.fail = set()
        self.dead = False
        self.physics(0.01)

    def ocv(self):
        return 3.55 + 0.0085 * self.soc

    def vbat(self):
        return self.ocv() + 0.06 * self.ibat

    def physics(self, dt):
        plugged = self.online > 0
        pump = 0.0
        if plugged and self.cp:
            icap = self.a - 0.5
            x = (self.v - 0.5 * self.rc - 2 * self.ocv() - 2 * 0.06 * 0.9) / \
                (self.rc + 4 * self.rp + 4 * 0.06)
            pump = max(0.0, min(x, icap))
        main = 0.9 if self.cp else (2.97 if plugged else -0.7)
        self.pump_i, self.ibat = pump, main + 2 * pump
        self.gauge += (self.ibat - self.gauge) * min(1.0, dt / 1.5)
        self.soc += self.ibat * dt / 3600 / 8.084 * 100
        self.max_ibat = max(self.max_ibat, self.ibat)

    def off(self, why):
        if self.cp:
            self.log.append('driver off: ' + why)
        self.cp, self.reason = False, why

    def driver(self):
        if self.online == 2 and self.t - self.last_pps > 10:
            self.online = 0             # source gives up: hard reset
            self.log.append('PPS timeout')
        if not self.cp:
            return
        margin = self.v - 2 * self.vbat()
        if self.online != 2:
            self.off('no PPS contract')
        elif self.t - self.beat > 5:
            self.off('policy stopped')
        elif margin < 0.05:
            self.off('input voltage too low')
        elif margin > 1.0:
            self.off('input voltage too high')
        elif self.gauge > 4.5:
            self.off('battery current too high')
        elif self.vbat() > 4.35:
            self.off('battery voltage at limit')
        elif not 15 <= self.temp <= 40:
            self.off('battery temperature out of range')
        elif self.pump_i < 0.02 and self.t - self.on_t > 10:
            self.off('did not start switching')

    def sleep(self, s):
        for _ in range(max(1, round(s / 0.1))):
            self.t += 0.1
            self.physics(0.1)
            self.driver()

    def now(self):
        return self.t

    def find(self, pattern):
        return T if 'tcpm' in pattern else 'usb_in_v'

    def read(self, path):
        d, _, n = path.rpartition('/')
        if n == 'usb_in_v':
            return str(int((self.v - 0.5 * self.rc) * 1e6))
        if d == m.BAT:
            if 'gauge' in self.fail:
                return None
            return str({'voltage_now': int(self.vbat() * 1e6),
                        'current_now': int(-self.gauge * 1e6),
                        'capacity': int(self.soc), 'temp': int(self.temp * 10)}[n])
        if d == T:
            sel = 'C PD [PD_PPS]' if self.pps else 'C [PD] PD_PPS'
            return str({'online': self.online, 'usb_type': sel,
                        'current_max': self.amax if self.online == 2 else 3000000,
                        'voltage_max': self.vmax if self.online == 2 else 9000000,
                        'voltage_now': int(self.v * 1e6),
                        'current_now': int(self.a * 1e6)}[n])
        if d == m.CP:
            if n == 'temp':
                return str(int(self.dietemp * 10)) if self.cp else None
            return 'enabled=%d\nswitching=%d\nwin_ov=0\nilim=0\noff_reason=%s' % (
                self.cp, self.cp and self.pump_i > 0.02, self.reason)
        if d == m.CHG:
            return '1' if self.online else '0'
        return None

    def write(self, path, value):
        self.writes.append((round(self.t, 1), path.rpartition('/')[2], value))
        d, _, n = path.rpartition('/')
        self.sleep(0.1)
        if d == T:
            if 'pps' in self.fail or not self.online:
                return False
            if n == 'online':
                if value == 2 and not self.pps:
                    return False
                self.online = value
                if value == 1:
                    self.v, self.a = 9.0, 3.0
            elif self.online != 2:
                return False
            elif n == 'voltage_now':
                if value > self.vmax or value * self.a < 10e6:
                    return False
                self.v = value / 1e6
            else:
                if value > self.amax or value * self.v < 10e6:
                    return False
                self.a = value / 1e6
            self.last_pps = self.t
            return True
        self.beat = self.t
        if n == 'input_current_limit':
            self.ilim = value
        elif value:
            if 'pump' in self.fail:
                self.reason = 'test'
                return False
            self.cp, self.on_t = True, self.t
        else:
            self.off('requested')
        return True


def go(sim, seconds, hook=None):
    p = m.Policy(sim, sim.log.append)
    end = sim.t + seconds
    while sim.t < end:
        if hook:
            hook(sim, p)
        p.once()
        sim.sleep(m.LOOP_S)
    return p


class TestPolicy(unittest.TestCase):
    def reasons(self, s):
        return [x for x in s.log if x.startswith(('stop', 'driver', 'PPS'))]

    def test_reaches_target_and_holds(self):
        s = Sim(soc=30)
        p = go(s, 300)
        self.assertTrue(p.active, self.reasons(s))
        self.assertAlmostEqual(s.ibat, 4.0, delta=0.35)
        self.assertLess(s.max_ibat, 4.4)
        self.assertEqual(self.reasons(s), [])

    def test_cables_and_pumps(self):
        for rc in (0.05, 0.15, 0.3):
            for rp in (0.03, 0.06, 0.12):
                for soc in (3, 40, 60):
                    with self.subTest(rc=rc, rp=rp, soc=soc):
                        s = Sim(soc=soc, rcable=rc, rpump=rp)
                        p = go(s, 200)
                        self.assertTrue(p.active, self.reasons(s))
                        self.assertLess(s.max_ibat, 4.45)

    def test_no_pps_is_left_alone(self):
        s = Sim(pps=False)
        go(s, 60)
        self.assertEqual(s.writes, [])

    def test_stops_when_full(self):
        s = Sim(soc=62)
        p = go(s, 2400)
        self.assertFalse(p.active)
        self.assertEqual(p.latched, 'nearly full, PM8150B finishes', self.reasons(s))
        self.assertFalse(s.cp)
        self.assertEqual((s.online, s.v), (1, 9.0))
        self.assertEqual(sum(w[1:] == ('online', 2) for w in s.writes), 1)

    def test_unplug_then_plug(self):
        s = Sim()

        def hook(s, p):
            if 60 < s.t < 70:
                s.online = 0
            elif s.t >= 70 and s.online == 0:
                s.online = 1
        p = go(s, 120, hook)
        self.assertTrue(p.active)
        self.assertIn('stop: unplugged', s.log)

    def test_too_hot(self):
        s = Sim()

        def hook(s, p):
            if s.t > 60:
                s.temp = 39.5
        p = go(s, 90, hook)
        self.assertFalse(p.active or s.cp)
        self.assertEqual(s.online, 1)

    def test_warm_lowers_current(self):
        s = Sim()

        def hook(s, p):
            if s.t > 100:
                s.temp = 37.5
        go(s, 200, hook)
        self.assertLess(s.ibat, 2.8)

    def test_gauge_failure(self):
        s = Sim()

        def hook(s, p):
            if s.t > 60:
                s.fail.add('gauge')
        p = go(s, 80, hook)
        self.assertFalse(p.active or s.cp)

    def test_source_refuses_later(self):
        s = Sim()

        def hook(s, p):
            if s.t > 60:
                s.fail.add('pps')
        go(s, 80, hook)
        self.assertFalse(s.cp)

    def test_pump_refuses(self):
        s = Sim()
        s.fail.add('pump')
        p = go(s, 60)
        self.assertFalse(p.active)
        self.assertEqual(s.online, 1)
        self.assertEqual(sum(w[1:] == ('online', 1) for w in s.writes), 2)

    def test_driver_fault_is_not_retried(self):
        s = Sim()

        def hook(s, p):
            if 60 < s.t < 62:
                s.off('reverse current')
        p = go(s, 120, hook)
        self.assertFalse(p.active or s.cp)
        self.assertEqual(p.latched, 'driver: reverse current')

    def test_small_pps_range(self):
        s = Sim(vmax=5900000)
        p = go(s, 30)
        self.assertFalse(p.active or s.cp)
        self.assertEqual(s.online, 1)

    def test_policy_killed(self):
        s = Sim()
        go(s, 60)
        self.assertTrue(s.cp)
        s.sleep(6)
        self.assertFalse(s.cp)

    def test_pps_test(self):
        s = Sim()
        self.assertEqual(m.Policy(s, s.log.append).pps_test(), 0)
        self.assertFalse(any(w[1] == 'input_current_limit' for w in s.writes))
        self.assertEqual((s.online, s.cp), (1, False))
        s = Sim(pps=False)
        self.assertEqual(m.Policy(s, s.log.append).pps_test(), 1)
        self.assertEqual(s.writes, [])


if __name__ == '__main__':
    unittest.main()
