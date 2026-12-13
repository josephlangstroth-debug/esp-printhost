// Spike: count itersolve evaluations and steps per stepper for the real Klipper chelper code (pinned fork source), x86 reference.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include <stddef.h>
#include <time.h>
#include "itersolve.h"
#include "stepcompress.h"
#include "trapq.h"
#include "serialqueue.h"

// stubs for serialqueue
struct command_queue *serialqueue_alloc_commandqueue(void) { return malloc(16); }
void serialqueue_free_commandqueue(struct command_queue *cq) { free(cq); }
static long g_msgs;
void serialqueue_send_batch(struct serialqueue *sq, struct command_queue *cq, struct list_head *msgs) {
    while (!list_empty(msgs)) {
        struct queue_message *qm = list_first_entry(msgs, struct queue_message, node);
        list_del(&qm->node); free(qm); g_msgs++;
    }
}

extern struct stepper_kinematics *cartesian_stepper_alloc(char axis);
extern struct stepper_kinematics *extruder_stepper_alloc(void);
extern void extruder_set_pressure_advance(struct stepper_kinematics *sk, double print_time, double pa, double smooth_time);

static long g_evals; static long ev[4];
static sk_calc_callback orig_cb[8];
static int nsk;
#define WRAP(n) static double wrap##n(struct stepper_kinematics *sk, struct move *m, double t){ g_evals++; ev[n]++; return orig_cb[n](sk,m,t);}
WRAP(0) WRAP(1) WRAP(2) WRAP(3)
static sk_calc_callback wraps[4] = {wrap0, wrap1, wrap2, wrap3};

struct stepper { struct stepper_kinematics *sk; struct stepcompress *sc; double step_dist; };
static struct stepper mk(struct stepper_kinematics *sk, double step_dist, int oid) {
    struct stepper s; s.sk = sk; s.step_dist = step_dist;
    s.sc = stepcompress_alloc(oid);
    stepcompress_fill(s.sc, (uint32_t)(0.000025*168e6), 1, 2);
    itersolve_set_stepcompress(sk, s.sc, step_dist);
    orig_cb[nsk] = sk->calc_position_cb; sk->calc_position_cb = wraps[nsk]; nsk++;
    return s;
}
static double now_s(void){ struct timespec ts; clock_gettime(CLOCK_MONOTONIC,&ts); return ts.tv_sec+ts.tv_nsec*1e-9; }

static uint64_t fnv(uint64_t h, uint64_t v){ for(int i=0;i<8;i++){ h ^= (v>>(8*i))&0xff; h *= 1099511628211ULL; } return h; }
static struct pull_history_steps hist[200000];
static void report(const char *label, struct stepper *st, int n, long evals, double secs) {
    printf("%s\n", label);
    uint64_t dig = 1469598103934665603ULL;
    for (int i=0;i<n;i++) {
        long steps=0, cmds=0;
        int c = stepcompress_extract_old(st[i].sc, hist, 200000, 0, UINT64_MAX);
        uint64_t d = 1469598103934665603ULL;
        for (int j=0;j<c;j++){ steps += labs(hist[j].step_count); cmds++;
            d = fnv(d, hist[j].first_clock); d = fnv(d, hist[j].last_clock); d = fnv(d,(uint64_t)hist[j].start_position);
            d = fnv(d,(uint64_t)(int64_t)hist[j].step_count); d = fnv(d,(uint64_t)(int64_t)hist[j].interval); d = fnv(d,(uint64_t)(int64_t)hist[j].add); }
        dig = fnv(dig, d);
        printf("    stepper %d: steps=%ld cmds=%ld evals=%ld evals/step=%.2f digest=%016llx\n", i, steps, cmds, ev[i], ev[i]/(double)(steps?steps:1), (unsigned long long)d);
    }
    printf("    scenario digest %016llx\n", (unsigned long long)dig);
}

// append a trapezoid: start_v -> cruise_v -> end_v over dist with accel; returns end time
static double trap(struct trapq *tq, double t, double sx,double sy,double sz, double rx,double ry,double rz,
                   double dist, double sv, double cv, double ev, double accel) {
    double ad = (cv*cv - sv*sv)/(2*accel), dd = (cv*cv-ev*ev)/(2*accel);
    double cd = dist-ad-dd;
    double at = (cv-sv)/accel, ct = cd/cv, dt = (cv-ev)/accel;
    trapq_append(tq, t, at, ct, dt, sx,sy,sz, rx,ry,rz, sv, cv, accel);
    return t+at+ct+dt;
}

static void flush_all(struct steppersync *ss, struct stepper *st, int n, double end) {
    // mimic toolhead: 0.5 s batches
    double ft = 0;
    while (ft < end + 0.1) {
        ft += 0.5;
        for (int i=0;i<n;i++) itersolve_generate_steps(st[i].sk, ft);
        steppersync_flush(ss, (uint64_t)(ft*168e6) , 0);
    }
}

static void scenario(const char *label, int which) {
    nsk = 0; g_evals = 0; memset(ev,0,sizeof ev);
    struct trapq *tq = trapq_alloc();
    struct trapq *etq = trapq_alloc();
    struct stepper st[3];
    struct stepcompress *scl[3];
    int n;
    double t = 1.0, secs;
    if (which == 0) { // X homing 275 mm @50
        st[0] = mk(cartesian_stepper_alloc('x'), 1/320.0, 1); n=1;
        itersolve_set_trapq(st[0].sk, tq);
        t = trap(tq, 1.0, 0,0,0, 1,0,0, 275, 0, 50, 0, 3000);
    } else if (which == 1) { // Z homing 275 mm @15 accel 200
        st[0] = mk(cartesian_stepper_alloc('z'), 1/3200.0, 1); n=1;
        itersolve_set_trapq(st[0].sk, tq);
        t = trap(tq, 1.0, 0,0,0, 0,0,1, 275, 0, 15, 0, 200);
    } else if (which == 2) { // diagonal travel 100 mm @200, accel 3000: X and Y
        st[0] = mk(cartesian_stepper_alloc('x'), 1/320.0, 1);
        st[1] = mk(cartesian_stepper_alloc('y'), 1/320.0, 2); n=2;
        itersolve_set_trapq(st[0].sk, tq); itersolve_set_trapq(st[1].sk, tq);
        double r = sqrt(0.5), px=10, py=10;
        itersolve_set_position(st[0].sk, px,py,0); itersolve_set_position(st[1].sk, px,py,0);
        for (int k=0;k<10;k++) { double sg = (k%2)?-1:1; t = trap(tq, t, px,py,0, sg*r,sg*r,0, 100, 0, 200, 0, 3000); px += sg*100*r; py += sg*100*r; }
    } else if (which == 3) { // print: 40 mm squares at 60 mm/s, junction 5 mm/s, X,Y + E with PA
        st[0] = mk(cartesian_stepper_alloc('x'), 1/320.0, 1);
        st[1] = mk(cartesian_stepper_alloc('y'), 1/320.0, 2);
        st[2] = mk(extruder_stepper_alloc(), 1/2298.03, 3); n=3;
        itersolve_set_trapq(st[0].sk, tq); itersolve_set_trapq(st[1].sk, tq); itersolve_set_trapq(st[2].sk, etq);
        extruder_set_pressure_advance(st[2].sk, 0.0, 0.03, 0.02);
        double ex = 0; double xs[4]={1,0,-1,0}, ys[4]={0,1,0,-1};
        double x=10,y=10, tt=t;
        itersolve_set_position(st[0].sk, x,y,0); itersolve_set_position(st[1].sk, x,y,0);
        for (int k=0;k<40;k++) {
            int d = k%4; double ratio=0.01;
            double t0 = tt;
            tt = trap(tq, tt, x,y,0, xs[d],ys[d],0, 40, 5, 60, 5, 3000);
            // extruder trapq: x=E pos, y flag
            double acc = 3000*ratio, sv = 5*ratio, cv = 60*ratio;
            double ad=(60.*60-25)/(2*3000.), dd=ad, cd=40-ad-dd;
            trapq_append(etq, t0, (60-5)/3000.0, cd/60, (60-5)/3000.0, ex,0,0, 1,1,0, sv,cv,acc);
            ex += 40*ratio; x += 40*xs[d]; y += 40*ys[d];
        }
        t = tt;
    } else if (which == 4) { // print with many short segments: 0.5 mm @ 60 mm/s (curves), junction speed 30
        st[0] = mk(cartesian_stepper_alloc('x'), 1/320.0, 1);
        st[1] = mk(cartesian_stepper_alloc('y'), 1/320.0, 2);
        st[2] = mk(extruder_stepper_alloc(), 1/2298.03, 3); n=3;
        itersolve_set_trapq(st[0].sk, tq); itersolve_set_trapq(st[1].sk, tq); itersolve_set_trapq(st[2].sk, etq);
        extruder_set_pressure_advance(st[2].sk, 0.0, 0.03, 0.02);
        double ex=0, x=50,y=50, tt=t, ang=0;
        itersolve_set_position(st[0].sk, x,y,0); itersolve_set_position(st[1].sk, x,y,0);
        for (int k=0;k<2000;k++) {
            double rx=cos(ang), ry=sin(ang); ang += 0.02;
            double t0=tt, ratio=0.0165;
            tt = trap(tq, tt, x,y,0, rx,ry,0, 0.5, 40, 40, 40, 3000);
            trapq_append(etq, t0, 0, 0.5/40, 0, ex,0,0, 1,1,0, 40*ratio,40*ratio,0);
            ex += 0.5*ratio; x += 0.5*rx; y += 0.5*ry;
        }
        t = tt;
    }
    for (int i=0;i<n;i++) scl[i]=st[i].sc;
    struct steppersync *ss = steppersync_alloc(NULL, scl, n, 500);
    steppersync_set_time(ss, 0.0, 168e6);
    double t0 = now_s();
    flush_all(ss, st, n, t);
    secs = now_s()-t0;
    // per stepper breakdown is merged; report total
    report(label, st, n, g_evals, secs);
}

int main(void) {
    scenario("X home 275mm@50 a3000", 0);
    scenario("Z home 275mm@15 a200", 1);
    scenario("diag travel 10x100mm@200", 2);
    scenario("print 40mm sq@60 +E/PA", 3);
    scenario("short segs 0.5mm@40 +E/PA", 4);
    return 0;
}
