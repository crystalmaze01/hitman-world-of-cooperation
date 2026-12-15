from datetime import datetime
import json
import unittest
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
from CheckSessionLog import timeline


def row(t,kind,body):
    return f'2026-01-02 00:00:{t}  +123.45  INFO  {kind}  | {body}\n'


class TimelineTest(unittest.TestCase):
    at = datetime(2026,1,2,0,0,10)
    pkt = 'ping=10ms loss=1.5% jitter=8ms pending=3 localDrops=9 avatarAge=56ms'
    old = ('together | link rtt 30 ms (best 6), ping 29 ms, loss 0.0%, jitter 0 ms, '
           'out 1 kbps, in 4 kbps, 0 unacked, 5 held a frame, 2 dropped, 0 came late '
           '| puppet drift avg 0.80 m, max 46.54 m')

    def test_fault_clock_and_counters(self):
        result=timeline([row('09.999','link',self.pkt),row('10.000','stats',self.old),
                         row('10.999','link',self.pkt),row('11.000','stats',self.old),
                         row('41.000','stats',self.old)],self.at)
        self.assertEqual([len(result[k]) for k in ('before','fault_second','after')],[1,2,1])
        new=result['before'][0]
        self.assertEqual((new['local_drop_counter'],new['estimated_loss_pct'],new['avatar_age_ms']),(9,1.5,56))
        self.assertEqual(result['after'][0]['ping_ms'],29)
        self.assertEqual(result['after'][0]['late_counter'],0)
        self.assertNotIn('avatar_age_ms',result['after'][0])

    def test_position_channels(self):
        check=('sync check: 30 NPCs in both games: 25 in the same place, 1 1-5 m apart, '
               '4 over 5 m; ... (part of the check was lost). Worst: fedcba9876543210 40.9 m (owner)')
        perf='pins: 12 NPCs, 7 poses put right (up to 0 deg), 9 already right, 2 unusable'
        result=timeline([row('07.100','check',check),row('07.200','stats',self.old),
                         row('07.300','perf',perf),row('07.400','perf',perf+', 4 distant verified by local root')],self.at)
        cross,local,old,new=result['before']
        self.assertTrue(cross['partial'])
        self.assertEqual(cross['cross_peer_max_m'],40.9)
        self.assertEqual(local['local_readback_max_m'],46.54)
        self.assertNotIn('cross_peer_max_m',local)
        self.assertNotIn('distant',old)
        self.assertEqual(new['distant'],4)
        self.assertNotIn('fedcba',json.dumps(result))

    def test_menu_callbacks_and_redaction(self):
        lines=[row('03.000','hub','accepted menu action=0 page=0'),
               row('04.000','start','build for game 3.290 / Fix 73'),
               row('04.001','hub','accepted menu action=9 page=0'),
               row('04.002','hub','accepted menu action=9 page=2'),
               row('04.003','hub','accepted menu action=9 page=1'),
               row('04.004','follow','waiting for live menu, epoch=81'),
               row('04.005','hub','controller event=1 page=0 fields=0 type=void'),
               row('04.006','hub','address PRIVATE_CONTENT'),
               row('04.007','chat','accepted menu action=9 page=0'),
               row('04.008','stats',self.old+' PRIVATE_CONTENT'),
               row('10.006','hub','accepted menu action=0 page=0'),
               row('11.000','start','build for game 3.290 / Fix 73'),
               row('12.000','link',self.pkt)]
        result=timeline(lines,self.at)
        self.assertEqual(result['menu_before'],{'main.settings':1,'pause.settings':1,
                         'follow.waiting':1,'main.idle_logged':1})
        self.assertEqual(result['fix'],73)
        self.assertEqual(result['after'],[])
        self.assertNotIn('PRIVATE_CONTENT',json.dumps(result))

    def test_main_menu_only_separates_acceptance_from_save(self):
        lines=[row('04.000','hub','accepted menu action=17 page=0'),
               row('04.100','hub','saved option=1 value=1 page=0'),
               row('05.000','hub','saved option=7 value=0 page=2'),
               row('05.100','hub','saved option=6 value=1 page=1'),
               row('05.200','hub','saved option=9 value=1 page=0')]
        result=timeline(lines,self.at)
        self.assertEqual(result['menu_before'],{'main.option':1,'main.saved.follow':1,'pause.saved.auto':1})
        self.assertEqual(result['before'],[])

    def test_no_data(self):
        for bad in ([], [row('06.000','link','partial')], [row('88.000','link',self.pkt)]):
            with self.assertRaises(ValueError):
                timeline(bad,self.at)

    def test_midnight(self):
        s=row('59.900','link',self.pkt).replace('02 00:00','01 23:59')
        self.assertEqual(timeline([s],self.at)['before'][0]['ms_from_fault_second'],-10100)


if __name__=='__main__':
    unittest.main()
