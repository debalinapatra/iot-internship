"""
Week 6 - IoT System Optimization (discrete-event simulation)
Author: Debalina Patra, ETCE 2nd Year

Compares the factory monitoring system BEFORE optimization (design of Weeks 3 and 4)
and AFTER optimization, for different numbers of machine nodes, packet loss and a broker outage.

BEFORE : every reading goes sensor -> broker -> edge unit -> broker -> actuator -> broker -> sensor
         (3 broker passes), fixed 3 s retry timeout, 3 attempts, 200-byte messages.
AFTER  : report-by-exception, area gateway with local fan control and 1 s batching,
         QoS1-style retries with exponential back-off, store-and-forward during outages,
         light-sleep power settings.

All values come from this model; they are not measurements on real hardware.
"""
import heapq, random, math, json, csv, sys

# ------------------------- model parameters (assumptions) -------------------------
P = dict(
    T=150.0,            # simulated seconds of sampling
    interval=2.0,       # sampling interval of every node (s)
    wl_delay=(0.015, 0.045),   # wireless hop delay range (s)
    wired_delay=(0.001, 0.003),
    wired_loss=0.001,
    broker_svc=0.004,   # broker/gateway service time per message (s)  -> 250 msg/s capacity
    broker_item=0.0001, # extra service time per item in a batch (s)
    qmax=500,           # broker queue limit (messages)
    edge_proc=0.003,    # edge unit processing (s)
    act_proc=0.002,     # actuator processing (s)
    # BEFORE
    ack_timeout=3.0, attempts=3, msg_bytes=200,
    # AFTER
    deadband=0.5, heartbeat=30.0, batch=1.0, backoff0=0.15, max_retry=4,
    batch_head=60, item_bytes=24, nodes_per_gw=20,
    # fan rule (Week 4)
    on_limit=30.0, off_limit=28.0,
    # power assumptions (typical ESP32 values, must be measured on real hardware)
    i_idle_before=80.0, i_idle_after=25.0, i_tx=200.0, t_tx=0.02, battery_mah=2000.0,
    rbe=True, agg=True, rto='exp',   # switches used for the ablation test (AFTER system)
)

class Sim:
    def __init__(s, seed):
        s.t = 0.0; s.q = []; s.c = 0; s.rng = random.Random(seed)
    def at(s, t, fn, *a):
        heapq.heappush(s.q, (t, s.c, fn, a)); s.c += 1
    def run(s, tend):
        while s.q and s.q[0][0] <= tend:
            t, _, fn, a = heapq.heappop(s.q); s.t = t; fn(*a)

class Broker:
    def __init__(s, sim, outage):
        s.sim = sim; s.free = 0.0; s.busy = 0.0; s.count = 0; s.sub = 0; s.drops = 0
        s.bytes = 0; s.outage = outage
    def down(s, t):
        return s.outage is not None and s.outage[0] <= t < s.outage[1]
    def submit(s, t, items=1, nbytes=0):
        s.sub += 1
        if s.down(t):
            s.drops += 1; return None
        qlen = max(0.0, (s.free - t) / P['broker_svc'])
        if qlen >= P['qmax']:
            s.drops += 1; return None
        svc = P['broker_svc'] + P['broker_item'] * (items - 1)
        start = max(t, s.free); fin = start + svc
        s.free = fin
        s.busy += max(0.0, min(fin, P['T']) - min(start, P['T']))    # busy time inside the test window
        if fin <= P['T']:                                          # count only messages finished inside the window
            s.count += 1; s.bytes += nbytes
        return fin

def make_nodes(sim, N, loss):
    nodes = []
    for i in range(N):
        ev = sim.rng.uniform(20, 80)
        nodes.append(dict(id=i, off=sim.rng.uniform(0, P['interval']), phi=sim.rng.uniform(0, 6.28),
                          ev=(ev, ev + 60.0), win=[], tx=0, fan=False,
                          last_sent=None, last_sent_t=-1e9, detect=None, exec_t=None, edge_fan=False))
    return nodes

def measure(sim, nd, t):
    temp = 26.5 + 0.8 * math.sin(2 * math.pi * t / 600 + nd['phi'])
    if nd['ev'][0] <= t < nd['ev'][1]: temp += 5.0
    temp += sim.rng.gauss(0, 0.15)
    nd['win'].append(temp); nd['win'] = nd['win'][-3:]
    return sum(nd['win']) / len(nd['win'])           # moving average of 3

def run(system, N, loss, outage=None, seed=1):
    sim = Sim(seed); broker = Broker(sim, outage)
    nodes = make_nodes(sim, N, loss)
    R = dict(tele=[], resp=[], missed=0, events=0, sent=0, delivered_ids=set(), gen=0, items_stored=0)
    def wl():
        return None if sim.rng.random() < loss else sim.rng.uniform(*P['wl_delay'])
    def wd():
        return None if sim.rng.random() < P['wired_loss'] else sim.rng.uniform(*P['wired_delay'])
    def note_detect(nd, t, val):
        if nd['detect'] is None and val > P['on_limit'] and nd['ev'][0] <= t < nd['ev'][1]:
            nd['detect'] = t
    def note_exec(nd, t, on):
        if on and nd['detect'] is not None and nd['exec_t'] is None and t >= nd['detect']:
            nd['exec_t'] = t

    # ================= BEFORE =================
    if system == 'before':
        done = {}
        def b_send(now, nd, rid, t0, val):
            nd['tx'] += 1
            d = wl()
            if d is None: return
            sim.at(now + d, b_broker1, nd, rid, t0, val)
        def b_broker1(nd, rid, t0, val):
            fin = broker.submit(sim.t, 1, P['msg_bytes'])
            if fin is None: return
            sim.at(fin, b_after1, nd, rid, t0, val)
        def b_after1(nd, rid, t0, val):
            if rid not in R['delivered_ids']:
                R['delivered_ids'].add(rid); R['tele'].append(sim.t - t0)
            d = wd()
            if d is None: return
            sim.at(sim.t + d + P['edge_proc'], b_edge, nd, rid, t0, val)
        def b_edge(nd, rid, t0, val):
            if val > P['on_limit']: nd['edge_fan'] = True
            elif val < P['off_limit']: nd['edge_fan'] = False
            d = wd()
            if d is None: return
            sim.at(sim.t + d, b_broker2, nd, rid, t0, nd['edge_fan'])
        def b_broker2(nd, rid, t0, fan):
            fin = broker.submit(sim.t, 1, P['msg_bytes'])
            if fin is None: return
            sim.at(fin, b_after2, nd, rid, t0, fan)
        def b_after2(nd, rid, t0, fan):
            d = wl()
            if d is None: return
            sim.at(sim.t + d + P['act_proc'], b_actuator, nd, rid, t0, fan)
        def b_actuator(nd, rid, t0, fan):
            note_exec(nd, sim.t, fan)
            d = wl()
            if d is None: return
            sim.at(sim.t + d, b_broker3, nd, rid, t0)
        def b_broker3(nd, rid, t0):
            fin = broker.submit(sim.t, 1, P['msg_bytes'])
            if fin is None: return
            sim.at(fin, b_after3, nd, rid, t0)
        def b_after3(nd, rid, t0):
            d = wl()
            if d is None: return
            sim.at(sim.t + d, lambda: done.__setitem__(rid, sim.t - t0))
        def b_check(nd, rid, t0, val, k):
            if rid in done: return
            if k <= P['attempts']:
                b_send(sim.t, nd, rid, t0, val)
                sim.at(sim.t + P['ack_timeout'], b_check, nd, rid, t0, val, k + 1)
        def b_sample(nd, t):
            val = measure(sim, nd, t); R['gen'] += 1
            note_detect(nd, t, val)
            rid = (nd['id'], round(t, 3))
            b_send(t, nd, rid, t, val)
            sim.at(t + P['ack_timeout'], b_check, nd, rid, t, val, 2)
        for nd in nodes:
            t = nd['off']
            while t < P['T']:
                sim.at(t, b_sample, nd, t); t += P['interval']
        sim.run(P['T'] + 40)

    # ================= AFTER =================
    else:
        ngw = math.ceil(N / P['nodes_per_gw'])
        gws = [dict(buf=[], fan={}, seen=set(), cmdseen=set()) for _ in range(ngw)]
        def rel_send(nd, uid, deliver_fn, k=0):
            """QoS1-style: resend with exponential back-off until the acknowledgement arrives"""
            st = rel_send.state.setdefault(uid, dict(acked=False, sent=0))
            kmax = P['max_retry'] if P['rto'] == 'exp' else 2
            if st['acked'] or k > kmax: return
            if nd is not None: nd['tx'] += 1
            d = wl()
            if d is not None:
                sim.at(sim.t + d, deliver_fn, uid, nd)
            wait = P['backoff0'] * (2 ** k) if P['rto'] == 'exp' else P['ack_timeout']
            sim.at(sim.t + wait, rel_send, nd, uid, deliver_fn, k + 1)
        rel_send.state = {}
        def ack_back(uid):
            d = wl()
            if d is not None:
                sim.at(sim.t + d, lambda: rel_send.state[uid].__setitem__('acked', True))
        def g_receive(uid, nd):
            gw = gws[nd['id'] // P['nodes_per_gw']]
            ack_back(uid)                                   # ACK to the sensor
            if uid in gw['seen']: return
            gw['seen'].add(uid)
            _, t0, val = uid[0], uid[1], uid[2]
            if P['agg']:
                gw['buf'].append((nd['id'], t0))            # telemetry, sent later in a batch
            else:                                           # no batching: one broker message per item
                d2 = wd()
                if d2 is not None and not broker.down(sim.t):
                    fin = broker.submit(sim.t + d2, 1, P['batch_head'] + P['item_bytes'])
                    if fin is not None:
                        R['tele'].append(fin - t0); R['items_stored'] += 1
            sim.at(sim.t + P['edge_proc'], g_control, nd, gw, t0, val)
        def g_control(nd, gw, t0, val):
            cur = gw['fan'].get(nd['id'], False)
            new = cur
            if val > P['on_limit']: new = True
            elif val < P['off_limit']: new = False
            if new != cur:
                gw['fan'][nd['id']] = new
                cid = ('c', nd['id'], round(sim.t, 4), new)
                rel_send(None, cid, a_receive_factory(nd, new, cid))
        def a_receive_factory(nd, new, cid):
            def a_receive(uid, _nd):
                note_exec(nd, sim.t + P['act_proc'], new)
                d = wl()
                if d is not None:
                    sim.at(sim.t + d, lambda: rel_send.state[uid].__setitem__('acked', True))
            return a_receive
        def flush(gi):
            gw = gws[gi]
            if gw['buf']:
                if not broker.down(sim.t):
                    d = wd()
                    if d is not None:
                        items = gw['buf']; gw['buf'] = []
                        nb = P['batch_head'] + P['item_bytes'] * len(items)
                        fin = broker.submit(sim.t + d, len(items), nb)
                        if fin is None:
                            gw['buf'] = items + gw['buf']        # keep (store-and-forward)
                        else:
                            for (nid, t0) in items:
                                R['tele'].append(fin - t0); R['items_stored'] += 1
            if sim.t < P['T'] + 30: sim.at(sim.t + P['batch'], flush, gi)
        def a_sample(nd, t):
            val = measure(sim, nd, t); R['gen'] += 1
            note_detect(nd, t, val)
            ls = nd['last_sent']
            send = (not P['rbe']) or (ls is None or abs(val - ls) >= P['deadband'] or t - nd['last_sent_t'] >= P['heartbeat']
                    or ((val > P['on_limit']) != (ls > P['on_limit'])) or ((val < P['off_limit']) != (ls < P['off_limit'])))
            if send:
                nd['last_sent'] = val; nd['last_sent_t'] = t; R['sent'] += 1
                uid = (nd['id'], t, val)
                rel_send(nd, uid, g_receive)
        for gi in range(ngw): sim.at(P['batch'], flush, gi)
        for nd in nodes:
            t = nd['off']
            while t < P['T']:
                sim.at(t, a_sample, nd, t); t += P['interval']
        sim.run(P['T'] + 40)

    # ---------------- metrics ----------------
    for nd in nodes:
        if nd['detect'] is not None:
            R['events'] += 1
            if nd['exec_t'] is None or nd['exec_t'] - nd['detect'] > 30: R['missed'] += 1
            else: R['resp'].append(nd['exec_t'] - nd['detect'])
    tx = sum(nd['tx'] for nd in nodes) / N
    i_idle = P['i_idle_before'] if system == 'before' else P['i_idle_after']
    cur = i_idle + tx * (P['i_tx'] - i_idle) * P['t_tx'] / P['T']
    def pct(a, q):
        if not a: return float('nan')
        a = sorted(a); return a[min(len(a) - 1, int(q * len(a)))]
    tele = R['tele']; resp = R['resp']
    if system == 'before':
        delivery = 100.0 * len(R['delivered_ids']) / max(1, R['gen'])
    else:
        delivery = 100.0 * R['items_stored'] / max(1, R['sent'])
    return dict(system=system, N=N, loss=loss, outage=bool(outage),
        broker_msg_s=broker.count / P['T'], broker_util=100 * broker.busy / P['T'],
        drops_pct=100 * broker.drops / max(1, broker.sub), traffic_kbps=broker.bytes * 8 / 1000 / P['T'],
        tele_mean_ms=1000 * sum(tele) / max(1, len(tele)), tele_p95_ms=1000 * pct(tele, 0.95),
        delivery_pct=delivery, events=R['events'], missed=R['missed'],
        resp_mean_ms=1000 * sum(resp) / max(1, len(resp)), resp_p95_ms=1000 * pct(resp, 0.95),
        resp_max_ms=1000 * max(resp) if resp else float('nan'),
        node_tx=tx, node_ma=cur, battery_h=P['battery_mah'] / cur)

def pooled(system, N, loss, outage=None, seeds=(1, 2, 3)):
    rs = [run(system, N, loss, outage, s) for s in seeds]
    out = dict(system=system, N=N, loss=loss, outage=bool(outage))
    for k in rs[0]:
        if k in out: continue
        vals = [r[k] for r in rs if r[k] == r[k]]
        out[k] = sum(vals) / len(vals) if vals else float('nan')
    return out

if __name__ == '__main__':
    rows = []
    def log(msg):
        print(msg); sys.stdout.flush()
    log("== A. Load test: loss 5 %, N nodes ==")
    for N in (20, 50, 100, 150, 200):
        for sysm in ('before', 'after'):
            r = pooled(sysm, N, 0.05); r['test'] = 'A_load'; rows.append(r)
            log(f"{sysm:6s} N={N:3d} broker={r['broker_msg_s']:6.1f} msg/s util={r['broker_util']:5.1f}% drop={r['drops_pct']:5.1f}% "
                f"tele={r['tele_mean_ms']:8.0f} ms alarm resp={r['resp_mean_ms']:7.0f} ms (p95 {r['resp_p95_ms']:7.0f}) missed={r['missed']:.1f}/{r['events']:.0f} "
                f"traffic={r['traffic_kbps']:6.1f} kbps  node={r['node_ma']:5.1f} mA")
    log("== B. Loss test: N=100 ==")
    for L in (0.05, 0.15, 0.30):
        for sysm in ('before', 'after'):
            r = pooled(sysm, 100, L); r['test'] = 'B_loss'; rows.append(r)
            log(f"{sysm:6s} loss={int(L*100):2d}% alarm resp={r['resp_mean_ms']:7.0f} ms (p95 {r['resp_p95_ms']:7.0f}) missed={r['missed']:.1f}/{r['events']:.0f} delivery={r['delivery_pct']:5.1f}%")
    log("== C. Broker outage 10 s (t=50..60 s): N=100, loss 5 % ==")
    for sysm in ('before', 'after'):
        r = pooled(sysm, 100, 0.05, outage=(50.0, 60.0)); r['test'] = 'C_outage'; rows.append(r)
        log(f"{sysm:6s} alarm resp={r['resp_mean_ms']:7.0f} ms (p95 {r['resp_p95_ms']:7.0f}, max {r['resp_max_ms']:7.0f}) missed={r['missed']:.1f}/{r['events']:.0f} delivery={r['delivery_pct']:5.1f}%")
    log("== D. Ablation: N=150, loss 15 % (one optimization removed at a time) ==")
    r = pooled('before', 150, 0.15); r['test'] = 'D_ablation'; r['variant'] = 'Before optimization'; rows.append(r)
    log(f"Before optimization          broker={r['broker_msg_s']:6.1f} msg/s traffic={r['traffic_kbps']:6.1f} kbps alarm resp={r['resp_mean_ms']:7.0f} ms (p95 {r['resp_p95_ms']:7.0f}) node tx={r['node_tx']:.0f}")
    for name, kw in (('Full optimization', {}), ('- no report-by-exception', dict(rbe=False)),
                     ('- no batching at gateway', dict(agg=False)), ('- fixed 3 s retry (no back-off)', dict(rto='fixed'))):
        P.update(rbe=True, agg=True, rto='exp'); P.update(kw)
        r = pooled('after', 150, 0.15); r['test'] = 'D_ablation'; r['variant'] = name; rows.append(r)
        log(f"{name:30s} broker={r['broker_msg_s']:6.1f} msg/s traffic={r['traffic_kbps']:6.1f} kbps alarm resp={r['resp_mean_ms']:7.0f} ms (p95 {r['resp_p95_ms']:7.0f}) node tx={r['node_tx']:.0f}")
    P.update(rbe=True, agg=True, rto='exp')
    with open('results.csv', 'w', newline='') as f:
        keys = ['test', 'variant', 'system', 'N', 'loss', 'outage'] + [k for k in rows[0] if k not in ('test', 'variant', 'system', 'N', 'loss', 'outage')]
        w = csv.DictWriter(f, fieldnames=keys, restval=''); w.writeheader()
        for r in rows: w.writerow({k: (round(v, 3) if isinstance(v, float) else v) for k, v in r.items()})
