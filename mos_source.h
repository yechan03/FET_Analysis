// V9: only VZERO changes in the acquisition loop. VBIAS stays above
// every VZERO, so its one-code correction is constant over both legs.
static int source_sweep(float base, float ds0)
{
  static const unsigned codes[]={8,10,12,14,16,18,16,14,12,10,8};
  const unsigned gate=gate_code(1900);
  printf("step,n,zero_code,Vs_set_mV,CE0_est_mV,SE0_est_mV,AIN2_est_mV,Vgs_est_mV,Vds_est_mV,TIA_mV,dId_nom_uA,short_mV\r\n");
  for(unsigned i=0;i<sizeof codes/sizeof codes[0];i++){
    unsigned z=codes[i];
    if(z<8 || z>18 || gate<=64*z) return 0;
    float target=200.0f+34.375f*z;
    AD5940_LPDAC0WriteS(gate,z);
    AD5940_Delay10us(20000);
    if((AD5940_ReadReg(REG_AFE_LPDACDAT0)&0x3ffff)!=((z<<12)|gate) ||
       (AD5940_ReadReg(REG_AFE_HSDACDAT)&4095)!=HS_50 ||
       (AD5940_ReadReg(REG_AFE_HSTIACON)&3)!=HSTIABIAS_VZERO0 ||
       (AD5940_ReadReg(REG_AFE_AFECON)&AFECTRL_DCBUFPWR)){
      printf("DAC_READBACK_FAIL step=%u\r\n",i+1);return 0;
    }
    float sg=0,ss=0,sd=0,sds=0,si=0;
    for(unsigned j=0;j<=10;j++){
      float tia,off,g,s,d,rev;
      if(!millivolts(ADCMUXP_HSTIA_P,ADCMUXN_HSTIA_N,&tia)) return 0;
      if(tia < -180 || tia>100){
        printf("TIA_RANGE step=%u raw=%.2f\r\n",i+1,tia);return 0;
      }
      if(!millivolts(ADCMUXP_VSET1P1,ADCMUXN_VREF1P1,&off) ||
         !millivolts(ADCMUXP_VSE0,ADCMUXN_AIN2,&rev) ||
         !millivolts(ADCMUXP_VCE0,ADCMUXN_VREF1P1,&g) ||
         !millivolts(ADCMUXP_VSE0,ADCMUXN_VREF1P1,&s) ||
         !millivolts(ADCMUXP_AIN2,ADCMUXN_VREF1P1,&d)) return 0;
      // ADC measures S-D + offset. Absolute estimates assume 1110 mV REF.
      float ds=off-rev,id=(base-tia)/RTIA_KOHM;
      g+=1110-off;s+=1110-off;d+=1110-off;
      if(g<1800 || g>2000 || s<target-70 || s>target+70 ||
         ds<30 || ds>70 || -rev-ds0>20 || -rev-ds0< -20 ||
         d-s-ds>20 || d-s-ds< -20 || id>120 || id< -20){
        printf("SOURCE_RANGE step=%u n=%u CE=%.2f SE=%.2f D=%.2f DS=%.2f dI=%.3f\r\n",
               i+1,j,g,s,d,ds,id);return 0;
      }
      if(j){
        sg+=g;ss+=s;sd+=d;sds+=ds;si+=id;
        printf("%u,%u,%u,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.3f,%.3f,%.2f\r\n",
               i+1,j,z,target,g,s,d,g-s,ds,tia,id,off);
      }
      AD5940_Delay10us(50000);
    }
    printf("MEAN step=%u CE0=%.2f Vs=%.2f Vd=%.2f Vgs=%.2f Vds=%.2f dId_nom_uA=%.3f\r\n",
           i+1,sg/10,ss/10,sd/10,(sg-ss)/10,sds/10,si/10);
  }
  return 1;
}
