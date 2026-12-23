// USB-only diagnostic. No external drive, no SE0 or AIN2 connection to TIA.
#ifdef MOS_PATH
#include "mos_path.h"
#endif
static int isolated_test(void)
{
  #ifdef MOS_PATH
  printf("INIT OK\r\n");
  #else
  printf("MOS_ISO V3 internal only; volts reported in mV\r\n");
  #endif
  const unsigned disable=AFECTRL_EXTBUFPWR|AFECTRL_INAMPPWR|AFECTRL_HSDACPWR|AFECTRL_WG;
  AD5940_AFECtrlS(disable,bFALSE);
  SWMatrixCfg_Type sw={.Dswitch=SWD_OPEN,.Pswitch=SWP_OPEN,.Nswitch=SWN_OPEN,.Tswitch=SWT_TRTIA};
  AD5940_SWMatrixCfgS(&sw);
  HSTIACfg_Type tia={.HstiaBias=HSTIABIAS_1P1,.HstiaCtia=16,
    .HstiaDeRload=HSTIADERLOAD_OPEN,.HstiaDeRtia=HSTIADERTIA_TODE,.HstiaRtiaSel=HSTIARTIA_1K};
  if(AD5940_HSTIACfgS(&tia)!=AD5940ERR_OK) return 0;
  ADCBaseCfg_Type adc={.ADCMuxP=ADCMUXP_VSET1P1,.ADCMuxN=ADCMUXN_VREF1P1,.ADCPga=ADCPGA_1};
  AD5940_ADCBaseCfgS(&adc);
  ADCFilterCfg_Type filter={.ADCAvgNum=ADCAVGNUM_16,.ADCRate=ADCRATE_800KHZ,
    .ADCSinc2Osr=ADCSINC2OSR_22,.ADCSinc3Osr=ADCSINC3OSR_4,.Sinc2NotchEnable=bTRUE};
  AD5940_ADCFilterCfgS(&filter);
  AD5940_INTCCfg(AFEINTC_1,AFEINTSRC_SINC2RDY,bTRUE);
  AD5940_AFECtrlS(AFECTRL_ADCPWR|AFECTRL_SINC2NOTCH|AFECTRL_HSTIAPWR,bTRUE);
  AD5940_Delay10us(10000);
  unsigned d=AD5940_ReadReg(REG_AFE_DSWSTA),p=AD5940_ReadReg(REG_AFE_PSWSTA),
      n=AD5940_ReadReg(REG_AFE_NSWSTA),t=AD5940_ReadReg(REG_AFE_TSWSTA);
  printf("ISO D/P/N/T hex %x %x %x %x\r\n",d,p,n,t);
  if(d||p||n||t!=SWT_TRTIA){printf("FAIL ISO switches\r\n");return 0;}
  // Use same REF on both ADC inputs to estimate common ADC offset.
  static const unsigned steps[]={0,26,20,14,8,0};
  for(unsigned i=0;i<sizeof steps/sizeof steps[0];i++){
    unsigned z=steps[i];
    if(z){
      LPDACCfg_Type cfg={.LpdacSel=LPDAC0,.LpDacSrc=LPDACSRC_MMR,
        .LpDacSW=LPDACSW_VZERO2HSTIA,.LpDacVzeroMux=LPDACVZERO_6BIT,
        .LpDacVbiasMux=LPDACVBIAS_12BIT,.LpDacRef=LPDACREF_2P5,
        .PowerEn=bTRUE,.DacData6Bit=z,.DacData12Bit=z*64};
      AD5940_LPDACCfgS(&cfg);
      AD5940_AFECtrlS(AFECTRL_DCBUFPWR,bTRUE);
      AD5940_Delay10us(1000);
      unsigned data=AD5940_ReadReg(REG_AFE_LPDACDAT0),route=AD5940_ReadReg(REG_AFE_LPDACSW0);
      if((data&0x3ffff)!=((z<<12)|(z*64)) || (route&63)!=0x21){
        printf("FAIL DAC step=%u data=%x sw=%x\r\n",i+1,data,route);
        return 0;
      }
    }
    unsigned sel=z?HSTIABIAS_VZERO0:HSTIABIAS_1P1;
    AD5940_WriteReg(REG_AFE_HSTIACON,sel);
    if(!z) AD5940_AFECtrlS(AFECTRL_DCBUFPWR,bFALSE);
    AD5940_Delay10us(20000);
    unsigned afe=AD5940_ReadReg(REG_AFE_AFECON),lp=AD5940_ReadReg(REG_AFE_LPTIACON0),
             bias=AD5940_ReadReg(REG_AFE_HSTIACON);
    if((afe&disable) || (lp&3)!=3 || (bias&3)!=sel){
      printf("FAIL ISO step=%u afe=%x active=%x lp=%x bias=%x expected=%x id=%x\r\n",
        i+1,afe,afe&disable,lp,bias,sel,AD5940_GetADIID());
      return 0;
    }
#ifdef MOS_PATH
    if(z==8) return mos_path(sw);
#endif
    for(unsigned j=0;j<3;j++){
      float zero,diff,out,neg;
      if(!millivolts(ADCMUXP_VSET1P1,ADCMUXN_VREF1P1,&zero) ||
         !millivolts(ADCMUXP_HSTIA_P,ADCMUXN_HSTIA_N,&diff) ||
         !millivolts(ADCMUXP_HSTIA_P,ADCMUXN_VREF1P1,&out) ||
         !millivolts(ADCMUXP_VSET1P1,ADCMUXN_HSTIA_N,&neg)) return 0;
      printf("ISO step=%u src=%s set=%.2f short=%.2f diff=%.2f out_ref=%.2f ref_in=%.2f residual=%.2f\r\n",
        i+1,z?"VZERO":"REF",z?200+34.375*z:1110.0,zero,diff,out,neg,diff-out-neg+zero);
      AD5940_Delay10us(30000);
    }
  }
  return 1;
}
