// AD5941: HSDC/GATE_CHECK use a resistor. MOS_TRANSFER uses HEF4007 NMOS2.
#include "ad5940.h"
#include <stdio.h>

static int millivolts(uint32_t p, uint32_t n, float *out)
{
  AD5940_ADCMuxCfgS(p,n);
  AD5940_AFECtrlS(AFECTRL_ADCCNV,bTRUE);
  AD5940_Delay10us(500);
  float sum=0;
  for(unsigned i=0;i<16;i++){
    AD5940_INTCClrFlag(AFEINTSRC_SINC2RDY);
    unsigned t=0;
    while(!AD5940_INTCTestFlag(AFEINTC_1,AFEINTSRC_SINC2RDY)){
      if(++t>1000){
        printf("ADC_TIMEOUT mux=%x/%x sample=%u flags=%x\r\n",p,n,i,AD5940_INTCGetFlag(AFEINTC_1));
        return 0;
      }
      AD5940_Delay10us(1);
    }
    unsigned raw=AD5940_ReadReg(REG_AFE_SINC2DAT)&0xffff;
    if(raw<1024 || raw>64511){
      printf("ADC_RANGE mux=%x/%x sample=%u raw=%u\r\n",p,n,i,raw);
      return 0;
    }
    sum+=AD5940_ADCCode2Volt(raw,ADCPGA_1,1.82f);
  }
  AD5940_AFECtrlS(AFECTRL_ADCCNV,bFALSE);
  *out=sum*1000/16;
  return 1;
}

#ifdef GATE_CHECK
// Bench test only. CE0 -> high impedance DMM (+), AGND -> COM.
// No external RE0 connection. 9960 ohms between AIN2 and SE0.
static int gate_set(unsigned mv)
{
  const unsigned base=BITM_AFE_LPTIACON0_TIAPDEN | (LPTIARLOAD_10R<<10);
  const unsigned off=base|BITM_AFE_LPTIACON0_PAPDEN;
  const unsigned sw=LPTIASW(2)|LPTIASW(10); // CE0, PA unity feedback
  if(!mv){
    AD5940_WriteReg(REG_AFE_LPTIACON0,off);
    AD5940_WriteReg(REG_AFE_LPTIASW0,0);
    AD5940_WriteReg(REG_AFE_LPDACCON0,BITM_AFE_LPDACCON0_PWDEN);
    return (AD5940_ReadReg(REG_AFE_LPTIACON0)&3)==3 &&
           (AD5940_ReadReg(REG_AFE_LPDACCON0)&BITM_AFE_LPDACCON0_PWDEN);
  }
  if(mv<600 || mv>2100) return 0;
  // VZERO code zero, never routed to HSTIA. Correct for VBIAS > VZERO.
  unsigned code=((mv-200)*4096u+1100)/2200-1;
  LPDACCfg_Type cfg={.LpdacSel=LPDAC0,.LpDacSrc=LPDACSRC_MMR,
    .LpDacSW=LPDACSW_VBIAS2LPPA,.LpDacVzeroMux=LPDACVZERO_6BIT,
    .LpDacVbiasMux=LPDACVBIAS_12BIT,.LpDacRef=LPDACREF_2P5,
    .PowerEn=bTRUE,.DacData12Bit=code};
  AD5940_LPDACCfgS(&cfg);
  AD5940_Delay10us(200);
  AD5940_WriteReg(REG_AFE_LPTIASW0,sw);
  AD5940_WriteReg(REG_AFE_LPTIACON0,base);
  return (AD5940_ReadReg(REG_AFE_LPTIACON0)&3)==1 &&
    (AD5940_ReadReg(REG_AFE_LPTIASW0)&0x3fff)==sw &&
    (AD5940_ReadReg(REG_AFE_LPDACDAT0)&0x3ffff)==code;
}

static int gate_check(float zero_mv, float gain)
{
  static const unsigned levels[]={0,600,1100,1600,2100,1100,0};
  float ref_i=0,ref_v=0;
  printf("GATECHECK V2 50mV held; CE0 OFF,600,1100,1600,2100,1100,OFF mV\r\n");
  // Start at the validated compensated zero, leaving LP controls untouched.
  AD5940_WriteReg(REG_AFE_HSDACDAT,0x7b9);
  AD5940_Delay10us(10000);
  float sd0,tia0;
  if(!millivolts(ADCMUXP_VSE0,ADCMUXN_AIN2,&sd0) ||
     !millivolts(ADCMUXP_HSTIA_P,ADCMUXN_HSTIA_N,&tia0)) return 0;
  printf("ZERO AIN2-SE0_mV=%.2f TIA_mV=%.2f\r\n",-sd0,tia0);
  if(sd0>150 || sd0< -150 || tia0>350 || tia0< -350){
    printf("ZERO_RANGE\r\n");return 0;
  }
  AD5940_WriteReg(REG_AFE_HSDACDAT,0x838);
  AD5940_Delay10us(10000);
  for(unsigned i=0;i<sizeof levels/sizeof levels[0];i++){
    unsigned mv=levels[i];
    int configured=(i==0 || gate_set(mv));
    printf("STEP %u CE0_%s set_mV=%u\r\n",i+1,mv?"ON":"OFF",mv);
    printf("REG hs=%x lp=%x sw=%x ctrl=%x data=%x\r\n",
      AD5940_ReadReg(REG_AFE_HSDACDAT),AD5940_ReadReg(REG_AFE_LPTIACON0),
      AD5940_ReadReg(REG_AFE_LPTIASW0),AD5940_ReadReg(REG_AFE_LPDACCON0),
      AD5940_ReadReg(REG_AFE_LPDACDAT0));
    if(!configured){printf("GATE_CONFIG_FAIL\r\n");return 0;}
    if(i) AD5940_Delay10us(200000);
    float v=0,cur=0,ce=0;
    for(unsigned j=0;j<12;j++){
      float sd,tia,gate=0;
      unsigned hs=AD5940_ReadReg(REG_AFE_HSDACDAT)&4095;
      unsigned lp=AD5940_ReadReg(REG_AFE_LPTIACON0);
      if(hs!=0x838 || (lp&3)!=(mv?1u:3u)){
        printf("REG_MISMATCH step=%u n=%u hs=%x lp=%x\r\n",i+1,j+1,hs,lp);
        return 0;
      }
      if(!millivolts(ADCMUXP_VSE0,ADCMUXN_AIN2,&sd) ||
         !millivolts(ADCMUXP_HSTIA_P,ADCMUXN_HSTIA_N,&tia)) return 0;
      if(sd>150 || sd< -150 || tia>350 || tia< -350){
        printf("RANGE sd=%.2f tia=%.2f\r\n",sd,tia);return 0;
      }
      // Internal ADC is diagnostic only. OFF has no valid gate voltage.
      if(mv && !millivolts(ADCMUXP_VCE0,ADCMUXN_VREF1P1,&gate)) return 0;
      float ua=(zero_mv-tia)/gain;
      printf("step=%u n=%u AIN2-SE0_mV=%.2f TIA_mV=%.3f I_uA=%.4f",i+1,j+1,-sd,tia,ua);
      if(mv) printf(" CE0-ref_mV=%.2f",gate);
      printf("\r\n");
      v-=sd;cur+=ua;ce+=gate;
      AD5940_Delay10us(100000);
    }
    v/=12;cur/=12;
    if(!i){ref_i=cur;ref_v=v;}
    printf("MEAN step=%u mean_uA=%.4f delta_nA=%.1f delta_mV=%.3f",i+1,cur,(cur-ref_i)*1000,v-ref_v);
    if(mv) printf(" CE0-ref_mV=%.2f",ce/12);
    printf("\r\n");
  }
  return 1;
}
#endif

#ifdef MOS_TRANSFER
#include "mos_transfer.h"
#endif

#ifdef MOS_ISO
#include "mos_iso.h"
#endif

static int test(void)
{
  AD5940_HWReset();
  AD5940_Initialize();
#ifdef MOS_PATH
  printf("MOS_PATH V7 USB only SPI=3.25MHz\r\n");
#endif
  unsigned id=AD5940_GetADIID();
  if(id!=AD5940_ADIID){
    printf("FAIL ADIID got=%x expected=%x reread=%x\r\n",id,AD5940_ADIID,AD5940_GetADIID());
    return 0;
  }
  CLKCfg_Type clk={.ADCClkDiv=ADCCLKDIV_1,.ADCCLkSrc=ADCCLKSRC_HFOSC,
    .SysClkDiv=SYSCLKDIV_1,.SysClkSrc=SYSCLKSRC_HFOSC,.HFOSCEn=bTRUE,.LFOSCEn=bTRUE};
  AD5940_CLKCfg(&clk);
#if defined(MOS_PATH) || defined(MOS_V8)
  const unsigned target=3u|(LPTIARLOAD_10R<<10);
  unsigned ready=0;
  for(unsigned attempt=1;attempt<=2;attempt++){
    AD5940_WriteReg(REG_AFE_LPTIASW0,0);
    AD5940_WriteReg(REG_AFE_LPTIACON0,target);
    unsigned first=AD5940_ReadReg(REG_AFE_LPTIACON0);
    AD5940_Delay10us(100);
    unsigned mid=AD5940_ReadReg(REG_AFE_LPTIACON0);
    AD5940_Delay10us(900);
    unsigned last=AD5940_ReadReg(REG_AFE_LPTIACON0);
    unsigned sw=AD5940_ReadReg(REG_AFE_LPTIASW0);
    unsigned check=AD5940_GetADIID();
    printf("INIT try=%u target=%x first=%x ms1=%x ms10=%x sw=%x id=%x\r\n",
      attempt,target,first,mid,last,sw,check);
    if(check!=AD5940_ADIID){printf("FAIL INIT ADIID\r\n");return 0;}
    if(mid==target && last==target && !(sw&0x3fff)){ready=1;break;}
  }
  if(!ready){printf("FAIL INIT LP_CONFIG\r\n");return 0;}
#else
  AD5940_WriteReg(REG_AFE_LPTIASW0,0);
  AD5940_WriteReg(REG_AFE_LPTIACON0,3u|(LPTIARLOAD_10R<<10)); // PA and LPTIA off
  unsigned lp_init=AD5940_ReadReg(REG_AFE_LPTIACON0);
  if((lp_init&3)!=3){
    printf("FAIL INIT LPTIACON0=%x expected_low_bits=3 reread=%x\r\n",lp_init,AD5940_ReadReg(REG_AFE_LPTIACON0));
    return 0;
  }
#endif
  AFERefCfg_Type ref={.HpBandgapEn=bTRUE,.Hp1V1BuffEn=bTRUE,.Hp1V8BuffEn=bTRUE,
    .LpBandgapEn=bTRUE,.LpRefBufEn=bTRUE};
  AD5940_REFCfgS(&ref);
  AD5940_AFEPwrBW(AFEPWR_LP,AFEBW_250KHZ);
#ifdef MOS_ISO
  return isolated_test();
#else
#ifdef MOS_TRANSFER
  if(!mos_init()){printf("LP_CONFIG_FAIL\r\n");return 0;}
  const unsigned bias=HSTIABIAS_VZERO0,rtia=HSTIARTIA_1K;
#else
  const unsigned bias=HSTIABIAS_1P1,rtia=HSTIARTIA_10K;
#endif
  HSLoopCfg_Type hs={
    .HsDacCfg={.ExcitBufGain=EXCITBUFGAIN_2,.HsDacGain=HSDACGAIN_1,.HsDacUpdateRate=27},
    .HsTiaCfg={.HstiaBias=bias,.HstiaCtia=16,.HstiaDeRload=HSTIADERLOAD_OPEN,
      .HstiaDeRtia=HSTIADERTIA_TODE,.HstiaRtiaSel=rtia},
    .SWMatCfg={.Dswitch=SWD_AIN2,.Pswitch=SWP_AIN2,.Nswitch=SWN_SE0,.Tswitch=SWT_TRTIA|SWT_SE0LOAD},
    .WgCfg={.WgType=WGTYPE_MMR,.WgCode=0x7B9}
  };
  AD5940_HSLoopCfgS(&hs);
  ADCBaseCfg_Type adc={.ADCMuxP=ADCMUXP_VSE0,.ADCMuxN=ADCMUXN_AIN2,.ADCPga=ADCPGA_1};
  AD5940_ADCBaseCfgS(&adc);
  ADCFilterCfg_Type f={.ADCAvgNum=ADCAVGNUM_16,.ADCRate=ADCRATE_800KHZ,
    .ADCSinc2Osr=ADCSINC2OSR_22,.ADCSinc3Osr=ADCSINC3OSR_4,.Sinc2NotchEnable=bTRUE};
  AD5940_ADCFilterCfgS(&f);
  AD5940_INTCCfg(AFEINTC_1,AFEINTSRC_SINC2RDY,bTRUE);
#ifdef MOS_DIAG
  AD5940_AFECtrlS(AFECTRL_DCBUFPWR,bTRUE);
#endif
  AD5940_AFECtrlS(AFECTRL_DACREFPWR|AFECTRL_ADCPWR|AFECTRL_SINC2NOTCH|AFECTRL_HSTIAPWR,bTRUE);
  AD5940_Delay10us(1000);
  unsigned d=AD5940_ReadReg(REG_AFE_DSWSTA),p=AD5940_ReadReg(REG_AFE_PSWSTA),
    n=AD5940_ReadReg(REG_AFE_NSWSTA),t=AD5940_ReadReg(REG_AFE_TSWSTA);
  printf("HSDC D/P/N/T hex %x %x %x %x\r\n",d,p,n,t);
  if(d!=4 || p!=4 || n!=0x100 || t!=0x110) return 0;
  AD5940_AFECtrlS(AFECTRL_EXTBUFPWR|AFECTRL_INAMPPWR|AFECTRL_HSDACPWR|AFECTRL_WG,bTRUE);
#ifdef MOS_DIAG
  return mos_diag();
#elif defined(MOS_TRANSFER)
  return mos_run();
#else
  // Fixed two-point calibration, uart_20261222_182640_805.log, 9960 ohm load.
  // DMM +0.3 and +100.0 mV. Effective gain includes ADC and TIA.
  const float zero_mv=-31.237976f, gain_mv_per_ua=11.272183f;
#ifdef GATE_CHECK
  return gate_check(zero_mv,gain_mv_per_ua);
#else
  static const struct { unsigned code, target; } steps[]={
    {0x7B9,0},{0x7F9,25},{0x838,50},{0x877,75},{0x8B6,100},{0x7B9,0}
  };
  printf("HSDC CURRENT 9960 ohm reference, 6 steps, 12 samples each\r\n");
  for(unsigned i=0;i<sizeof steps/sizeof steps[0];i++){
    float sum_ua=0;
    AD5940_WriteReg(REG_AFE_HSDACDAT,steps[i].code);
    AD5940_Delay10us(10000);
    if((AD5940_ReadReg(REG_AFE_HSDACDAT)&4095)!=steps[i].code) return 0;
    for(unsigned j=0;j<12;j++){
      float sd,tia;
      if(!millivolts(ADCMUXP_VSE0,ADCMUXN_AIN2,&sd) ||
         !millivolts(ADCMUXP_HSTIA_P,ADCMUXN_HSTIA_N,&tia)) return 0;
      const float current_ua=(zero_mv-tia)/gain_mv_per_ua;
      printf("code=%x target_mV=%u AIN2-SE0_mV=%.2f TIA_mV=%.3f I_uA=%.4f\r\n",steps[i].code,steps[i].target,-sd,tia,current_ua);
      if(sd>150 || sd< -150 || tia>350 || tia< -350) return 0;
      sum_ua+=current_ua;
      AD5940_Delay10us(100000);
    }
    printf("MEAN step=%u target_mV=%u mean_uA=%.4f\r\n",i+1,steps[i].target,sum_ua/12);
  }
  return 1;
#endif
#endif
#endif
}
void AD5940_Main(void)
{
  int ok=test();
#ifdef MOS_TRANSFER
  AD5940_LPDAC0WriteS(gate_code(GATE_LOW),SOURCE_CODE);
  AD5940_WriteReg(REG_AFE_HSDACDAT,HS_ZERO);
  AD5940_Delay10us(200);
#ifdef MOS_SOURCE
  printf("MOS_SOURCE %s\r\n",ok?"DONE":"STOP");
#elif defined(MOS_DIAG)
  printf("MOS_DIAG %s\r\n",ok?"DONE":"STOP");
#else
  printf("MOS_TRANSFER %s\r\n",ok?"DONE":"STOP");
#endif
#endif
  AD5940_HWReset();
  printf("HSDC %s - AFE reset\r\n",ok?"DONE":"STOP");
  for(;;){}
}

