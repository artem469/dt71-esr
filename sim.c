/* Host model: ADC+DMA+op-amp around source 3V/1k -> (Rs_lead+ESR+C). Runs the real esr.c logic. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define HOST
#ifndef SRC
#define SRC "esr.c"
#endif
#include SRC
struct st stt; static uint16_t db[128];
#define LEAD 10.36   /* tips+path, removed by the stock calibration of this device */
#define VOS 0.72e-3
static double rail; /* time spent with the op-amp output on the bottom rail */
static double C, ESR, vc, vo, t, conv; static int pa4, nconv; static double tick_t;
static uint32_t cr=0x10000005,isr=1,cfgr=0x80003003u,cfgr2=0x11d,sqr=0x401,ccr=0x1c0000,dccr=0x5a1,cnt=2,cmar=0x20000030,csr=0x80000000u|0x2b;
static uint32_t tick=5; static int range=11, mode, sub, bad; static double noise=1.0;
static double gauss(void){double a=0;for(int i=0;i<12;i++)a+=rand()/(double)RAND_MAX;return a-6;}
static void step(double dt){ double vs=pa4?3:0,i=(vs-vc)/(1000+ESR+LEAD); vc+=i*dt/C; double v=vc+i*(ESR+LEAD);
  double tau=(csr&2)?3.2e-6:1.3e-6; static double dead; double tgt=(v-VOS)*8; if(tgt>3)tgt=3; if(tgt<0.00015)tgt=0.00015; if(vo<0.004&&tgt<0.004)dead=8.4e-6; else if(dead>0){dead-=dt;tgt=vo;} vo+=(tgt-vo)*(1-exp(-dt/tau)); t+=dt; tick_t+=dt; if(tick_t>=1e-3){tick_t-=1e-3;tick++;}
  if((cr&4)&&cnt&&(dccr&1)&&(cfgr&1)&&!(ccr&0x3f0000)){ conv+=dt; if(conv>=1.5625e-6){conv-=1.5625e-6; double x=vo/3*4096+noise*gauss(); int c=(int)floor(x+.5); if(c<0)c=0; if(c>4095)c=4095; db[nconv++]=c; cnt--; } } }
static void adv(double d){ while(d>0){ double m=((cr&4)||pa4)?1e-7:2e-6; double h=d>m?m:d; step(h); d-=h; } }
static int fast;
uint32_t rd(uint32_t a){ if(a==TICK&&fast){} adv(a==TICK&&!pa4?4e-6:1.9e-7);
 switch(a){case ADC_CR:return cr;case ADC_ISR:return isr;case ADC_CFGR:return cfgr;case ADC_CFGR2:return cfgr2;case ADC_SQR1:return sqr;case ADC_CCR:return ccr;
 case DMA_CCR1:return dccr;case DMA_CNT1:return cnt;case DMA_CMAR1:return cmar;case OPAMP_CSR:return csr;case TICK:return tick;
 case 0x20000128:return mode|sub<<16;case 0x2000012c:return range;case 0x20000394:{float f=1.020f;uint32_t u;memcpy(&u,&f,4);return u;}case 0x20000374:{float f=-10.324f;uint32_t u;memcpy(&u,&f,4);return u;}}
 printf("bad read %08x\n",a);bad++;return 0;}
#define CHK(c) do{if(!(c)){printf("RULE VIOLATION: %s\n",#c);bad++;}}while(0)
void wr(uint32_t a,uint32_t v){ adv(1.2e-7);
 switch(a){case GPIOA_BSRR:if(v==16)pa4=1;break;case GPIOA_BRR:if(v==16)pa4=0;break;
 case OPAMP_CSR:if((v^csr)&2)CHK(!(csr&1));csr=v;break;
 case ADC_CR:if(v&0x10)cr&=~4u;else if(v&2){CHK(!(cr&4));cr&=~7u;}else{if(v&4)CHK(cr&1);if((v&4)){nconv=0;conv=0;}cr=(cr|v);if(v&1)isr|=1;}break;
 case ADC_ISR:isr&=~v;break;case ADC_CFGR:CHK(!(cr&4));cfgr=v;break;case ADC_CFGR2:CHK(!(cr&4));cfgr2=v;break;case ADC_SQR1:CHK(!(cr&4));sqr=v;break;
 case ADC_CCR:CHK(!(cr&1));ccr=v;break;case DMA_CCR1:dccr=v;break;case DMA_CNT1:CHK(!(dccr&1));cnt=v;break;case DMA_CMAR1:CHK(!(dccr&1));cmar=v;break;
 case DMA_IFCR:case 0x20000040:break;default:printf("bad write %08x\n",a);bad++;}}
uint16_t*dmabuf(void){return db;} void irq_off(void){} void irq_on(void){}
static void sr(uint32_t r){range=r;csr=0x80000000u|0x2b;pa4=1;adv(5e-4);} static char L[2][20]; static void oc(uint32_t v){}
static void os(uint32_t x,uint32_t y,const char*s){if(strlen(s)!=16){printf("len %zu [%s]\n",strlen(s),s);bad++;}strncpy(L[y],s,19);}
void(*set_range)(uint32_t)=sr;void(*oled_clear)(uint32_t)=oc;void(*oled_str)(uint32_t,uint32_t,const char*)=os;
int main(int ac,char**av){int sel=atoi(av[1]); double cs[]={10e-6,22e-6,47e-6,100e-6,470e-6,1000e-6,2052e-6},es[]={0.01,0.1,0.47,1,5,30};
 uint32_t c0=cfgr,c2=cfgr2,s0=sqr,cc=ccr,d0=dccr,m0=cmar;
 for(int i=sel;i<7&&i==sel;i++)for(int j=0;j<6;j++){C=cs[i];ESR=es[j];vc=vo=0;range=11;mode=0;sub=6;memset(&stt,0xa5,sizeof stt);
  for(int k=0;k<8;k++){CHK(esr_hook()==9);adv(0.25);}
  printf("C=%5.0fu ESR=%5.2f -> [%s] [%s]\n",C*1e6,ESR,L[0],L[1]);
  CHK(cfgr==c0&&cfgr2==c2&&sqr==s0&&ccr==cc&&dccr==d0&&cmar==m0&&cnt==2&&(cr&5)==5&&csr==(0x80000000u|0x2b)&&!pa4);}
 if(sel<7){printf("problems: %d\n",bad);return bad;}
 sub=6;C=1e-12;ESR=1e7;esr_hook();printf("open  [%s]\n",L[0]); C=470e-6;ESR=.1;vc=1.5;esr_hook();printf("charged [%s]\n",L[0]);
 double rs[]={0,.47,1.8,3.6,10};for(int k=0;k<5;k++){C=1e3;ESR=rs[k];vc=0;vo=0;esr_hook();esr_hook();printf("resistor %.2f [%s] [%s]\n",rs[k],L[0],L[1]);}
 C=1e3;ESR=0;sub=7;stt.page=0;for(int k=0;k<N/6;k++){esr_hook();printf("short wave [%s] [%s]\n",L[0],L[1]);}
 C=470e-6;ESR=.1;for(int k=0;k<N/6;k++){esr_hook();printf("wave [%s] [%s]\n",L[0],L[1]);}
 sub=0;CHK(esr_hook()==0);mode=3;CHK(esr_hook()==3);printf("problems: %d\n",bad);return bad;}
