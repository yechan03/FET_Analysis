// HEF4007 NMOS2 only: CE0 via 10k -> G, AIN2 -> D, SE0 -> S.
// Included only in the MOS_TRANSFER build of hsdc.c.
enum { SOURCE_CODE=8,
#ifdef MOS_DIAG
  GATE_LOW=475,
#else
  GATE_LOW=400,
#endif
   GATE_HIGH=2100, HS_ZERO=0x7b9, HS_50=0x838 };
#define SOURCE_MV (200.0f + SOURCE_CODE * 34.375f)
#define RTIA_KOHM 1.0f  // nominal, no 10k calibration transfer
static unsigned gate_code(unsigned mv)
{
  unsigned c=((mv-200)*4096u+1100)/2200;
  return c-(c>SOURCE_CODE*64);
}

static int mos_init(void)
{
  // VZERO sets the HSTIA reference. VBIAS only drives the CE0 buffer.
  // Never sum VBIAS into the high-speed excitation path.
  AD5940_AFECtrlS(AFECTRL_DCBUFPWR,bFALSE);
  LPDACCfg_Type dac={.LpdacSel=LPDAC0,.LpDacSrc=LPDACSRC_MMR,
    .LpDacSW=LPDACSW_VBIAS2LPPA|LPDACSW_VZERO2HSTIA,
    .LpDacVzeroMux=LPDACVZERO_6BIT,.LpDacVbiasMux=LPDACVBIAS_12BIT,
    .LpDacRef=LPDACREF_2P5,.PowerEn=bTRUE,.DacData6Bit=SOURCE_CODE,
    .DacData12Bit=gate_code(GATE_LOW)};
  AD5940_LPDACCfgS(&dac);
  AD5940_Delay10us(1000);
  AD5940_WriteReg(REG_AFE_LPTIASW0,LPTIASW(2)|LPTIASW(10));
  AD5940_WriteReg(REG_AFE_LPTIACON0,BITM_AFE_LPTIACON0_TIAPDEN|(LPTIARLOAD_10R<<10));
  return (AD5940_ReadReg(REG_AFE_LPDACSW0)&63)==0x31 &&
         (AD5940_ReadReg(REG_AFE_LPTIASW0)&0x3fff)==0x404 &&
         (AD5940_ReadReg(REG_AFE_LPTIACON0)&3)==1;
}

typedef struct {float tia,ds,gs,src;} MosSample;
static int mos_read(MosSample *s,unsigned mv)
{
  float sd,gate,src;
  if(!millivolts(ADCMUXP_HSTIA_P,ADCMUXN_HSTIA_N,&s->tia)) return 0;
  if(s->tia < -180 || s->tia > 100){
    printf("TIA_RANGE mV=%.2f\r\n",s->tia);
#ifdef MOS_DIAG
    // Snapshot only; never advance to another setpoint after a range fault.
    float out,neg;
    if(millivolts(ADCMUXP_VSE0,ADCMUXN_VREF1P1,&src) &&
       millivolts(ADCMUXP_HSTIA_P,ADCMUXN_VREF1P1,&out) &&
       millivolts(ADCMUXP_VSET1P1,ADCMUXN_HSTIA_N,&neg))
      printf("FAULT Vs_est=%.2f TIAout_est=%.2f TIAin_est=%.2f mV\r\n",
        1110+src,1110+out,1110-neg);
#endif
    return 0;
  }
  if(!millivolts(ADCMUXP_VSE0,ADCMUXN_AIN2,&sd) ||
     !millivolts(ADCMUXP_VSE0,ADCMUXN_VREF1P1,&src) ||
     !millivolts(ADCMUXP_VCE0,ADCMUXN_VREF1P1,&gate)) return 0;
  s->src=1110+src;
  s->gs=gate-src;
  s->ds=-sd;
  // Pin ADC readings have offset. Bounds are fault checks, not calibration.
  float err=s->gs-(mv-SOURCE_MV);
  if(s->src<350 || s->src>600 || sd>60 || sd< -150 || err>130 || err< -130){
    printf("PIN_RANGE Vs_est=%.1f Vds_raw=%.1f Vgs_est=%.1f gate_set=%u mV\r\n",
           s->src,s->ds,s->gs,mv);return 0;
  }
  return 1;
}

#ifdef MOS_DIAG
// No transfer sweep. Test VZERO and coupling with gate near source only.
static int mos_diag(void)
{
  printf("MOS_DIAG V2 DCBUF=ON source=475mV nominal RTIA=1k\r\n");
  printf("REG afe=%x bias=%x rtia=%x lp=%x sw=%x data=%x\r\n",
    AD5940_ReadReg(REG_AFE_AFECON),AD5940_ReadReg(REG_AFE_HSTIACON),
    AD5940_ReadReg(REG_AFE_HSRTIACON),AD5940_ReadReg(REG_AFE_LPTIACON0),
    AD5940_ReadReg(REG_AFE_LPDACSW0),AD5940_ReadReg(REG_AFE_LPDACDAT0));
  if(!(AD5940_ReadReg(REG_AFE_AFECON)&AFECTRL_DCBUFPWR) ||
     (AD5940_ReadReg(REG_AFE_HSTIACON)&3)!=HSTIABIAS_VZERO0 ||
     (AD5940_ReadReg(REG_AFE_HSRTIACON)&15)!=HSTIARTIA_1K){
    printf("HS_CONFIG_FAIL\r\n");return 0;
  }
  static const unsigned vg[]={475,525,475};
  for(unsigned i=0;i<3;i++){
    unsigned code=gate_code(vg[i]);
    AD5940_LPDAC0WriteS(code,SOURCE_CODE);
    AD5940_Delay10us(5000);
    if((AD5940_ReadReg(REG_AFE_LPDACDAT0)&0x3ffff)!=((SOURCE_CODE<<12)|code) ||
       (AD5940_ReadReg(REG_AFE_HSDACDAT)&4095)!=HS_ZERO ||
       (AD5940_ReadReg(REG_AFE_LPTIACON0)&3)!=1){
      printf("DIAG_REG_FAIL\r\n");return 0;
    }
    for(unsigned j=0;j<10;j++){
      MosSample q;
      if(!mos_read(&q,vg[i])) return 0;
      printf("D%u gate_set=%u Vs_est=%.2f Vgs_est=%.2f Vds_raw=%.2f TIA=%.2f mV\r\n",
        i+1,vg[i],q.src,q.gs,q.ds,q.tia);
      AD5940_Delay10us(100000);
    }
  }
  return 1;
}
#else
#ifdef MOS_SOURCE
#include "mos_source.h"
#endif
static int mos_run(void)
{
#ifdef MOS_SOURCE
  printf("MOS_SOURCE V9 SPI=3.25MHz sweep_Vg_mV=1900 Vds_target_mV=50 RTIA_nom=1k\r\n");
#else
  static const unsigned gates[]={400,1000,1400,1550,1650,1700,1750,1800,1850,1900,1950,2000,2050,2100,400};
  printf("MOS_TRANSFER V8 SPI=3.25MHz Vs_nom_mV=475 Vds_target_mV=50 RTIA_nom=1k\r\n");
#endif
  if((AD5940_ReadReg(REG_AFE_HSTIACON)&3)!=HSTIABIAS_VZERO0 ||
     (AD5940_ReadReg(REG_AFE_HSRTIACON)&15)!=HSTIARTIA_1K ||
     (AD5940_ReadReg(REG_AFE_AFECON)&AFECTRL_DCBUFPWR)){
    printf("HS_CONFIG_FAIL\r\n");return 0;
  }
  // Keep gate below source during VDS precheck. Reference is the OFF current
  // at the actual sweep bias. It is not a calibrated absolute leakage reading.
  AD5940_WriteReg(REG_AFE_HSDACDAT,HS_ZERO);
  AD5940_Delay10us(50000);
  MosSample z;
  float short_mv;
  if(!millivolts(ADCMUXP_VSET1P1,ADCMUXN_VREF1P1,&short_mv) ||
     !mos_read(&z,GATE_LOW)) return 0;
  // Offset estimate only. Reject gross errors before applying the next bias.
  printf("ZERO short_mV=%.2f Vds_est=%.2f TIA_net=%.2f\r\n",
         short_mv,z.ds+short_mv,z.tia-short_mv);
  if(z.ds+short_mv < -20 || z.ds+short_mv > 20 ||
     z.tia-short_mv < -15 || z.tia-short_mv > 15){
    printf("ZERO_CHECK_FAIL\r\n");return 0;
  }
  printf("PRECHECK Vs_est=%.2f Vds_raw=%.2f TIA=%.2f mV\r\n",z.src,z.ds,z.tia);
  AD5940_WriteReg(REG_AFE_HSDACDAT,HS_50);
  AD5940_Delay10us(20000);
  float base=0,ds0=0;
  for(unsigned i=0;i<8;i++){
    MosSample q;
    if(!mos_read(&q,GATE_LOW)) return 0;
    base+=q.tia/8;ds0+=q.ds/8;
    AD5940_Delay10us(10000);
  }
  printf("OFF TIA_mV=%.3f Vds_raw_mV=%.3f delta_mV=%.3f\r\n",base,ds0,ds0-z.ds);
  if(ds0+short_mv<30 || ds0+short_mv>70 || ds0-z.ds<35 || ds0-z.ds>65 || base-z.tia>15 || base-z.tia< -15){
    printf("BIAS_CHECK_FAIL\r\n");return 0;
  }
#ifdef MOS_SOURCE
  return source_sweep(base,ds0);
#else
  printf("step,n,Vg_set_mV,Vgs_est_mV,Vs_est_mV,Vds_raw_mV,TIA_mV,dId_nom_uA\r\n");
  for(unsigned i=0;i<sizeof gates/sizeof gates[0];i++){
    unsigned mv=gates[i];
    if(mv<GATE_LOW || mv>GATE_HIGH) return 0;
    unsigned code=gate_code(mv);
    AD5940_LPDAC0WriteS(code,SOURCE_CODE);
    AD5940_Delay10us(2000);
    if((AD5940_ReadReg(REG_AFE_LPDACDAT0)&0x3ffff)!=((SOURCE_CODE<<12)|code) ||
       (AD5940_ReadReg(REG_AFE_HSDACDAT)&4095)!=HS_50){
      printf("DAC_READBACK_FAIL step=%u\r\n",i+1);return 0;
    }
    float total=0;
    for(unsigned j=0;j<=10;j++){
      MosSample q;
      if(!mos_read(&q,mv)) return 0;
      float id=(base-q.tia)/RTIA_KOHM;
      if(q.ds-ds0>20 || q.ds-ds0< -20 || id>120 || id< -20){
        printf("SWEEP_RANGE gate=%u dId_nom_uA=%.2f Vds_raw=%.2f\r\n",mv,id,q.ds);return 0;
      }
      if(j){ // first reading is a settling and guard check
        total+=id;
        printf("%u,%u,%u,%.2f,%.2f,%.2f,%.3f,%.3f\r\n",
          i+1,j,mv,q.gs,q.src,q.ds,q.tia,id);
      }
      AD5940_Delay10us(50000);
    }
    printf("MEAN step=%u Vg_mV=%u dId_nom_uA=%.3f\r\n",i+1,mv,total/10);
  }
  return 1;
#endif
}
#endif
