/* DT71 APP 1.15 - experimental pulsed ESR mode (submodes 6 and 7 of "Measure").
 * Entered from main_loop at 0x08015588 through a BL; must return the mode, or 9 to skip stock drawing. */
#include <stdint.h>
#ifdef HOST
#define ENTRY
uint32_t rd(uint32_t a); void wr(uint32_t a, uint32_t v);
uint16_t *dmabuf(void); void irq_off(void); void irq_on(void);
extern void (*set_range)(uint32_t), (*oled_clear)(uint32_t);
extern void (*oled_str)(uint32_t, uint32_t, const char *);
extern struct st stt;
#define S (&stt)
#else
#define ENTRY __attribute__((used, section(".entry")))
#define rd(a) (*(volatile uint32_t *)(a))
#define wr(a, v) (*(volatile uint32_t *)(a) = (v))
#define irq_off() __asm volatile("cpsid i" ::: "memory")
#define irq_on() __asm volatile("cpsie i" ::: "memory")
#define set_range ((void (*)(uint32_t))0x0801450d)
#define oled_clear ((void (*)(uint32_t))0x08012ae1)
#define oled_str ((void (*)(uint32_t, uint32_t, const char *))0x08012b27)
#define S ((struct st *)0x20002000)            /* above the stock stack top 0x20001138 */
#endif
#define rd16(a) ((uint16_t)(rd((a) & ~3u) >> (((a) & 2) * 8)))

#define GPIOA_BSRR 0x48000018u
#define GPIOA_BRR  0x48000028u
#define OPAMP_CSR  0x40007800u
#define ADC_ISR    0x50040000u
#define ADC_CR     0x50040008u
#define ADC_CFGR   0x5004000cu
#define ADC_CFGR2  0x50040010u
#define ADC_SQR1   0x50040030u
#define ADC_DR     0x50040040u
#define ADC_CCR    0x50040308u
#define DMA_IFCR   0x40020004u
#define DMA_CCR1   0x40020008u
#define DMA_CNT1   0x4002000cu
#define DMA_CPAR1  0x40020010u
#define DMA_CMAR1  0x40020014u
#define TICK       0x20000d18u
#define PA4        0x10u

enum { N = 54, ON = 6, OFF = 28, TOP = 18, POST = 44, PULSES = 200, MAGIC = 0x45535231 };
/* device-specific, see README: reading of a known very-low-ESR capacitor minus its real ESR */
#ifndef BIAS_OHM
#define BIAS_OHM 0.23f
#endif
#ifndef LAG
#define LAG 17.0f
#endif
struct st {
    uint32_t magic, sum[N];
    uint16_t buf[N];
    uint8_t active, page, pre;
};

static void wait_ms(uint32_t n) { uint32_t t = rd(TICK); while (rd(TICK) - t < n) ; }
/* every hardware wait is bounded, so a wrong assumption cannot hang the device */
static int until(uint32_t a, uint32_t m, uint32_t v)
{
    for (int i = 0; i < 20000; i++) if ((rd(a) & m) == v) return 1;
    return 0;
}
static int adc_stop(void)
{
    if (rd(ADC_CR) & 4) { wr(ADC_CR, 0x10000000u | 0x10); return until(ADC_CR, 0x14, 0); }
    return 1;
}
static int adc_off(void)
{
    if (!adc_stop()) return 0;
    if (rd(ADC_CR) & 1) { wr(ADC_CR, 0x10000000u | 2); return until(ADC_CR, 3, 0); }
    return 1;
}
static int adc_on(void) { wr(ADC_ISR, 1); wr(ADC_CR, 0x10000000u | 1); return until(ADC_ISR, 1, 1); }

static char *num(char *p, int32_t v, int w)      /* right-aligned, clamped integer */
{
    int neg = v < 0; if (neg) v = -v;
    int i = w;
    do { p[--i] = '0' + v % 10; v /= 10; } while (v && i);
    if (v || (neg && !i)) { for (i = 0; i < w; i++) p[i] = '-'; return p + w; }
    if (neg) p[--i] = '-';
    while (i) p[--i] = ' ';
    return p + w;
}
static char *fix(char *p, float r)               /* "%6.2f"-like, 6 chars */
{
    int neg = r < 0;
    int32_t c = (int32_t)((neg ? -r : r) * 100.0f + 0.5f);
    num(p, c / 100, 3); if (neg && c) p[c < 1000 ? 1 : 0] = '-';
    p[3] = '.'; p[4] = '0' + c / 10 % 10; p[5] = '0' + c % 10;
    return p + 6;
}
static int32_t rnd(float x) { return (int32_t)(x < 0 ? x - 0.5f : x + 0.5f); }
static float mean(const uint32_t *s, int a, int b)
{
    uint32_t t = 0; for (int i = a; i < b; i++) t += s[i];
    return (float)t / (float)((b - a) * PULSES);
}

static int burst(struct st *s)
{
    uint32_t cfgr = rd(ADC_CFGR), cfgr2 = rd(ADC_CFGR2), sqr = rd(ADC_SQR1), ccr = rd(ADC_CCR);
    uint32_t dccr = rd(DMA_CCR1), cmar = rd(DMA_CMAR1), csr = rd(OPAMP_CSR);
    int ok = 1;
    for (int i = 0; i < N; i++) s->sum[i] = 0;

    /* op-amp: same x8 PGA, but normal power mode (OPALPM may change only while disabled) */
    wr(OPAMP_CSR, csr & ~1u);
    wr(OPAMP_CSR, csr & ~3u);
    wr(OPAMP_CSR, (csr & ~2u) | 1u);

    if (adc_off()) {
        wr(DMA_CCR1, dccr & ~1u);
        wr(ADC_CCR, ccr & ~0x3f0000u);           /* 16 MHz ADC clock */
        wr(ADC_CFGR2, 0);                        /* no oversampling */
        wr(ADC_SQR1, 8u << 6);                   /* one channel: IN8 = op-amp output */
        ok = adc_on();
    } else ok = 0;

    wr(GPIOA_BSRR, PA4);                         /* optional pre-charge for large capacitors */
    if (s->pre) wait_ms(s->pre);
    wr(GPIOA_BRR, PA4);
    wait_ms(2);

    for (int k = 0; ok && k < PULSES; k++) {
        uint32_t t = rd(TICK);
        while (rd(TICK) == t) ;                  /* one pulse per millisecond */
        wr(ADC_CFGR, 0x80003000u);               /* re-arm one-shot DMA: CONT, OVRMOD */
        wr(ADC_CFGR, 0x80003001u);
        wr(DMA_CCR1, 0);
        wr(DMA_IFCR, 0xf);
        wr(DMA_CNT1, N);
#ifndef HOST
        wr(DMA_CMAR1, (uint32_t)s->buf);
#endif
        wr(DMA_CCR1, 0x581);                     /* 16-bit, memory increment, enable */
        irq_off();
        wr(ADC_ISR, 0x1c);
        wr(ADC_CR, 0x10000000u | 1 | 4);
        int g = 4000;
        while (rd(DMA_CNT1) > N - ON && --g) ;
        wr(GPIOA_BSRR, PA4);
        while (rd(DMA_CNT1) > N - OFF && --g) ;
        wr(GPIOA_BRR, PA4);
        irq_on();
        while (rd(DMA_CNT1) && --g) ;
        ok = adc_stop() && g > 0;
#ifdef HOST
        for (int i = 0; i < N; i++) s->sum[i] += dmabuf()[i];
#else
        for (int i = 0; i < N; i++) s->sum[i] += ((volatile uint16_t *)s->buf)[i];
#endif
    }

    /* put everything back; DMA must restart at item 0 or battery and signal would swap */
    adc_off();
    wr(DMA_CCR1, 0);
    wr(DMA_IFCR, 0xf);
    wr(DMA_CNT1, 2);
    wr(DMA_CMAR1, cmar);
    wr(ADC_CFGR, cfgr & ~1u);
    wr(ADC_CFGR2, cfgr2);
    wr(ADC_SQR1, sqr);
    wr(ADC_CCR, ccr);
    wr(OPAMP_CSR, csr & ~3u);                    /* disable first, only then change the power mode */
    wr(OPAMP_CSR, csr & ~1u);
    wr(OPAMP_CSR, csr);
    adc_on();
    wr(ADC_CFGR, cfgr);
    wr(DMA_CCR1, dccr | 1u);
    wr(ADC_ISR, 0x1c);
    wr(ADC_CR, 0x10000000u | 1 | 4);
    return ok;
}

static float asf(uint32_t u) { union { uint32_t u; float f; } x = { u }; return x.f; }

ENTRY uint32_t esr_hook(void)
{
    struct st *s = S;
    uint32_t mode = rd16(0x20000128u), sub = rd16(0x2000012au);
    if (s->magic != MAGIC) { s->magic = MAGIC; s->active = s->page = s->pre = 0; }
    if (mode != 0 || sub < 6) {
        if (s->active) { s->active = 0; s->pre = 0; if (!mode) oled_clear(0); }
        return mode;
    }
    if (!s->active) { s->active = 1; s->page = 0; oled_clear(0); oled_str(0, 0, "ESR ...         "); }
    if (rd16(0x2000012cu) != 3) set_range(3);    /* PA4 -> 1k -> tips, op-amp x8 */
    wr(GPIOA_BRR, PA4);

    char l0[17], l1[17], *p;
    if (sub == 6 || s->page == 0) {
        int ok = burst(s);
        /* leaving its bottom rail the op-amp needs ~8 us and then settles, so use only the late part (seen on the real device) */
        float base = mean(s->sum, 0, ON), top = mean(s->sum, TOP, OFF), post = mean(s->sum, POST, N);
        float charge = post - base, slope = charge / (OFF - ON);
        /* centre of the top window minus the effective (op-amp delayed) edge, in samples (from the model) */
        float d = (top - base - slope * LAG) / 8.0f;
        float r = 1000.0f * d / (4096.0f - d);
        float gain = asf(rd(0x20000394u)), offs = asf(rd(0x20000374u));   /* stock 3-rd range calibration */
        if (gain > 0.5f && gain < 1.5f && offs > -20.0f && offs < 20.0f) r = r * gain + offs;
        /* Op-amp input offset: the stock calibration was made from the bottom rail, which hides it. A charged capacitor
         * lifts the signal off the rail and the offset adds to the step. 0.23 Ohm fits this device: 0.24 read on a 0.01 part. */
        if (base > 20.0f) r -= BIAS_OHM;
        const char *msg = 0;
        if (!ok) msg = "ESR HW ERROR    ";
        else if (base > 2200.0f) msg = "ESR DISCHARGE   ";
        else if (top > 3900.0f) msg = "ESR OPEN        ";
        /* keep the baseline off the op-amp's bottom rail */
        if (base > 2200.0f || top > 3900.0f) s->pre = 0;
        else if (base > 600.0f) s->pre /= 2;
        else if (base < 150.0f && s->pre < 60) s->pre += 4;
        /* Verdict: the largest nominal value this ESR is still acceptable for (ESR x C <= 100 Ohm*uF, about twice
         * a new general-purpose part). Not compared with the measured C: a dried-out 1000 uF looks like a fine 100 uF. */
        static const uint16_t nom[] = { 2200, 1500, 1000, 680, 470, 330, 220, 150, 100, 68, 47, 33, 22, 15, 10 };
        const char *v = "GOOD IF <=    uF";
        unsigned k = 0;
        while (k < 15 && r * nom[k] > 105.0f) k++;
        if (charge < 0.4f) v = "SHORT OR >2000uF";
        else if (k == 15) v = "BAD IF >= 10uF  ";
        if (msg) v = "                ";
        for (int i = 0; i < 16; i++) { l0[i] = msg ? msg[i] : "ESR           uF"[i]; l1[i] = v[i]; }
        l0[16] = l1[16] = 0;
        if (!msg) {
            fix(l0 + 3, r);
            if (charge < 0.4f) l0[11] = l0[12] = l0[13] = '-';
            else {
                num(l0 + 10, rnd((OFF - ON) * 1.5625f * (4096.0f - top / 8.0f) / 1000.0f * 8.0f / charge), 4);
                if (k < 15) num(l1 + 10, nom[k], 4);
            }
        }
    }
    if (sub >= 7) {                              /* averaged waveform, 6 samples a page, counts x10 */
        for (int row = 0; row < 2; row++) {
            p = row ? l1 : l0; *p++ = row ? ' ' : 'A' + s->page;
            for (int i = 0; i < 3; i++) p = num(p, (int32_t)((s->sum[s->page * 6 + row * 3 + i] * 10 + PULSES / 2) / PULSES), 5);
            *p = 0;
        }
        if (++s->page >= N / 6) s->page = 0;
    } else s->page = 0;
    oled_str(0, 0, l0); oled_str(0, 1, l1);
    /* stock tick counter raises "ready" at 999: next pass in 0.3 s, or 1 s for the waveform pages */
#ifdef HOST
    wr(0x20000040u, sub == 6 ? 700 : 1);
#else
    *(volatile uint16_t *)0x20000040u = sub == 6 ? 700 : 1;
#endif
    return 9;
}
