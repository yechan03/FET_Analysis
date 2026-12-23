/* USB only. Start with V3's isolated 475 mV state. No gate sweep. */
static int path_sample(const char *name, SWMatrixCfg_Type sw)
{
  AD5940_Delay10us(5000);
  unsigned d=AD5940_ReadReg(REG_AFE_DSWSTA),p=AD5940_ReadReg(REG_AFE_PSWSTA),
           n=AD5940_ReadReg(REG_AFE_NSWSTA),t=AD5940_ReadReg(REG_AFE_TSWSTA);
  printf("PATH %s D/P/N/T=%x/%x/%x/%x afe=%x\r\n",name,d,p,n,t,AD5940_ReadReg(REG_AFE_AFECON));
  if(d!=sw.Dswitch || p!=sw.Pswitch || n!=sw.Nswitch || t!=sw.Tswitch) return 0;
  for(unsigned i=0;i<3;i++){
    float diff,zero;
    if(!millivolts(ADCMUXP_HSTIA_P,ADCMUXN_HSTIA_N,&diff)) return 0;
    if(diff < -180 || diff > 100){
      printf("TIA_RANGE stage=%s raw_mV=%.2f\r\n",name,diff);
      return 0;
    }
    if(!millivolts(ADCMUXP_VSET1P1,ADCMUXN_VREF1P1,&zero)) return 0;
    printf("%s raw=%.2f short=%.2f net=%.2f mV\r\n",name,diff,zero,diff-zero);
    AD5940_Delay10us(3000);
  }
  return 1;
}

static int mos_path(SWMatrixCfg_Type sw)
{
  if(!path_sample("BASE",sw)) return 0;
  sw.Tswitch |= SWT_SE0LOAD;
  AD5940_SWMatrixCfgS(&sw);
  if(!path_sample("SE0_LOAD",sw)) return 0;
  AD5940_WriteReg(REG_AFE_LPDACSW0,LPDACSW_VBIAS2LPPA|AD5940_ReadReg(REG_AFE_LPDACSW0));
  AD5940_WriteReg(REG_AFE_LPTIASW0,LPTIASW(2)|LPTIASW(10));
  AD5940_WriteReg(REG_AFE_LPTIACON0,BITM_AFE_LPTIACON0_TIAPDEN|(LPTIARLOAD_10R<<10));
  unsigned route=AD5940_ReadReg(REG_AFE_LPDACSW0),pa=AD5940_ReadReg(REG_AFE_LPTIASW0),
           lp=AD5940_ReadReg(REG_AFE_LPTIACON0);
  if((route&63)!=0x31 || (pa&0x3fff)!=0x404 || (lp&3)!=1){
    printf("FAIL CE0_PA route=%x pa=%x lp=%x\r\n",route,pa,lp);
    return 0;
  }
  if(!path_sample("CE0_PA",sw)) return 0;
  sw.Nswitch=SWN_SE0;
  AD5940_SWMatrixCfgS(&sw);
  if(!path_sample("N_SE0",sw)) return 0;
  sw.Dswitch=SWD_AIN2;
  sw.Pswitch=SWP_AIN2;
  AD5940_SWMatrixCfgS(&sw);
  if(!path_sample("DP_AIN2",sw)) return 0;
  HSDACCfg_Type dac={.ExcitBufGain=EXCITBUFGAIN_2,.HsDacGain=HSDACGAIN_1,.HsDacUpdateRate=27};
  WGCfg_Type wg={.WgType=WGTYPE_MMR,.WgCode=0x7b9};
  AD5940_HSDacCfgS(&dac);
  AD5940_WGCfgS(&wg);
  AD5940_AFECtrlS(AFECTRL_DACREFPWR,bTRUE);
  unsigned code=AD5940_ReadReg(REG_AFE_HSDACDAT);
  if((code&4095)!=0x7b9){printf("FAIL HSDACDAT=%x\r\n",code);return 0;}
  if(!path_sample("DAC_REF",sw)) return 0;
  AD5940_AFECtrlS(AFECTRL_HSDACPWR|AFECTRL_WG,bTRUE);
  if(!path_sample("HSDAC",sw)) return 0;
  AD5940_AFECtrlS(AFECTRL_EXTBUFPWR|AFECTRL_INAMPPWR,bTRUE);
  return path_sample("EXC_LOOP",sw);
}
