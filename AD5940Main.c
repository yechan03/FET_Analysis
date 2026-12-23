/*!
 *****************************************************************************
 @file:    AD5940Main.c
 @author:  $Author: nxu2 $
 @brief:   Used to control specific application and further process data.
 @version: $Revision: 766 $
 @date:    $Date: 2017-08-21 14:09:35 +0100 (Mon, 21 Aug 2017) $
 -----------------------------------------------------------------------------
Copyright (c) 2017-2019 Analog Devices, Inc. All Rights Reserved.
This software is proprietary to Analog Devices, Inc. and its licensors.
By using this software you agree to the terms of the associated
Analog Devices Software License Agreement.
*****************************************************************************/
#include "ADuCM3029.h"
#include "ad5940.h"
#include <stdio.h>
#include "string.h"
#include "math.h"
#include "Amperometric.h"

#define APPBUFF_SIZE 1000
uint32_t AppBuff[APPBUFF_SIZE];
float LFOSCFreq;
/* Initialize AD5940 basic blocks like clock */
static int32_t AD5940PlatformCfg(void)
{
  CLKCfg_Type clk_cfg;
  FIFOCfg_Type fifo_cfg;
	SEQCfg_Type seq_cfg;
  AGPIOCfg_Type gpio_cfg;
	LFOSCMeasure_Type LfoscMeasure;
  /* Use hardware reset */
  AD5940_HWReset();
  /* Platform configuration */
  AD5940_Initialize();
  /* Step1. Configure clock */
  clk_cfg.HFOSCEn = bTRUE;
  clk_cfg.HFXTALEn = bFALSE;
  clk_cfg.LFOSCEn = bTRUE;
  clk_cfg.HfOSC32MHzMode = bFALSE;
  clk_cfg.SysClkSrc = SYSCLKSRC_HFOSC;
  clk_cfg.SysClkDiv = SYSCLKDIV_1;
  clk_cfg.ADCCLkSrc = ADCCLKSRC_HFOSC;
  clk_cfg.ADCClkDiv = ADCCLKDIV_1;
  AD5940_CLKCfg(&clk_cfg);
  /* Step2. Configure FIFO and Sequencer*/
  fifo_cfg.FIFOEn = bFALSE;
  fifo_cfg.FIFOMode = FIFOMODE_FIFO;
  fifo_cfg.FIFOSize = FIFOSIZE_4KB;                      /* 4kB for FIFO, The reset 2kB for sequencer */
  fifo_cfg.FIFOSrc = FIFOSRC_DFT;
  fifo_cfg.FIFOThresh = 4;      
  AD5940_FIFOCfg(&fifo_cfg);                             /* Disable to reset FIFO. */
	fifo_cfg.FIFOEn = bTRUE;  
  AD5940_FIFOCfg(&fifo_cfg);                             /* Enable FIFO here */
  /* Configure sequencer and stop it */
  seq_cfg.SeqMemSize = SEQMEMSIZE_2KB;
  seq_cfg.SeqBreakEn = bFALSE;
  seq_cfg.SeqIgnoreEn = bFALSE;
  seq_cfg.SeqCntCRCClr = bTRUE;
  seq_cfg.SeqEnable = bFALSE;
  seq_cfg.SeqWrTimer = 0;
  AD5940_SEQCfg(&seq_cfg);
	
  /* Step3. Interrupt controller */
  AD5940_INTCCfg(AFEINTC_1, AFEINTSRC_ALLINT, bTRUE);           /* Enable all interrupt in Interrupt Controller 1, so we can check INTC flags */
  AD5940_INTCCfg(AFEINTC_0, AFEINTSRC_DATAFIFOTHRESH, bTRUE);   /* Interrupt Controller 0 will control GP0 to generate interrupt to MCU */
  AD5940_INTCClrFlag(AFEINTSRC_ALLINT);
  /* Step4: Reconfigure GPIO */
  gpio_cfg.FuncSet = GP6_SYNC|GP5_SYNC|GP4_SYNC|GP2_SYNC|GP1_SLEEP|GP0_INT;
  gpio_cfg.InputEnSet = 0;
  gpio_cfg.OutputEnSet = AGPIO_Pin0|AGPIO_Pin1|AGPIO_Pin4|AGPIO_Pin5|AGPIO_Pin6|AGPIO_Pin2;
  gpio_cfg.OutVal = 0;
  gpio_cfg.PullEnSet = 0;
  AD5940_AGPIOCfg(&gpio_cfg);
	
  AD5940_SleepKeyCtrlS(SLPKEY_UNLOCK);  /* Allow AFE to enter sleep mode. */
  /* Measure LFOSC frequency */
  LfoscMeasure.CalDuration = 1000.0;  /* 1000ms used for calibration. */
  LfoscMeasure.CalSeqAddr = 0;
  LfoscMeasure.SystemClkFreq = 16000000.0f; /* 16MHz in this firmware. */
  AD5940Err status = AD5940_LFOSCMeasure(&LfoscMeasure, &LFOSCFreq);
  if (status != AD5940ERR_OK) return status;
  if (!(LFOSCFreq > 5.0f && LFOSCFreq < 1000000.0f)) return AD5940ERR_APPERROR;
  printf("Freq:%f\n", LFOSCFreq); 
  return 0;
}

/* !!Change the application parameters here if you want to change it to none-default value */
void AD5940AMPStructInit(void)
{
  AppAMPCfg_Type *pAMPCfg;
  
  AppAMPGetCfg(&pAMPCfg);
	pAMPCfg->WuptClkFreq = LFOSCFreq;
  /* Configure general parameters */
  pAMPCfg->SeqStartAddr = 0;
  pAMPCfg->MaxSeqLen = 512;     /* @todo add checker in function */  
  pAMPCfg->RcalVal = 10000.0;
  pAMPCfg->NumOfData = -1;      /* Never stop until you stop it manually by AppAMPCtrl() function */	
	
	
	/* Configure measurement parameters */
  pAMPCfg->AmpODR = 1;          	/* Time between samples in seconds */
  pAMPCfg->FifoThresh = 1;      		/* Number of measurements before alerting host microcontroller */
	
  pAMPCfg->SensorBias = 0;   			/* Sensor bias voltage between reference and sense electrodes*/
#ifdef FET100
  pAMPCfg->LptiaRtiaSel = LPTIARTIA_2K;
#else
  pAMPCfg->LptiaRtiaSel = LPTIARTIA_20K;
#endif
  pAMPCfg->ADCPgaGain = ADCPGA_1;
	pAMPCfg->LpTiaRl = LPTIARLOAD_10R;
	pAMPCfg->Vzero = 1100;        		/* Vzero voltage. Voltage on Sense electrode. Unit is mV*/
	
	pAMPCfg->ADCRefVolt = 1.82;		/* Measure voltage on Vref_1V8 pin */
}

#ifndef FET100
static const unsigned bias_mv[] = {0, 50, 100, 150, 200, 300, 0};
enum { SETTLE = 10, AVERAGE = 10, STEPS = sizeof bias_mv / sizeof bias_mv[0] };

#endif
static AD5940Err set_bias(AppAMPCfg_Type *cfg, unsigned mv)
{
  // Same VZERO and positive-bias correction as AppAMPSeqCfgGen.
  unsigned zero = (unsigned)((cfg->Vzero - 200.0f) / DAC6BITVOLT_1LSB);
  unsigned delta = (unsigned)(mv / DAC12BITVOLT_1LSB);
  unsigned bias = zero * 64 + (delta ? delta - 1 : 0);
  if (zero > 63 || bias > 4095 || mv > 300) return AD5940ERR_APPERROR;
  if (AD5940_WakeUp(10) > 10) return AD5940ERR_WAKEUP;
  AD5940_SleepKeyCtrlS(SLPKEY_LOCK);
  AD5940_LPDAC0WriteS(bias, zero);
  uint32_t readback = AD5940_ReadReg(REG_AFE_LPDACDAT0) & 0x3ffffu;
  AD5940_SleepKeyCtrlS(SLPKEY_UNLOCK);
  if (readback != ((zero << 12) | bias)) return AD5940ERR_APPERROR;
  cfg->SensorBias = mv;
  return AD5940ERR_OK;
}

#ifdef FET100
static AD5940Err measure_fet(AppAMPCfg_Type *cfg)
{
  const float rtia = cfg->RtiaCalValue.Magnitude;
  if (!(rtia > 1000 && rtia < 3000)) return AD5940ERR_APPERROR;
  AD5940Err status = set_bias(cfg, 0);
  if (status != AD5940ERR_OK) return status;
  printf("# FET100 rtia_ohm=%.3f keep CH2 at 0 V until READY\r\n", rtia);
  printf("sample,set_mV,adc_raw,adc_mV,current_uA,corrected_uA,phase\r\n");
  status = AppAMPCtrl(AMPCTRL_START, 0);
  if (status != AD5940ERR_OK) return status;
  unsigned n = 0;
  float sum = 0, offset = 0;
  for (;;) {
    if (!AD5940_GetMCUIntFlag()) continue;
    AD5940_ClrMCUIntFlag();
    uint32_t count = APPBUFF_SIZE;
    status = AppAMPISR(AppBuff, &count);
    if (status != AD5940ERR_OK) return status;
    for (unsigned i = 0; i < count; ++i) {
      unsigned raw = AppBuff[i] & 0xffffu;
      float mv = AppAMPCalcVoltage(raw) * 1000.0f;
      float ua = AppAMPCalcCurrent(raw);
      if (!(mv > -750 && mv < 750)) {
        AD5940Err reset = set_bias(cfg, 0);
        printf("# RANGE_STOP adc_mV=%.3f zero_status=%d lower CH2\r\n", mv, (int)reset);
        return AD5940ERR_APPERROR;
      }
      if (n < 20) {
        printf("%u,0,%u,%.6f,%.6f,,%s\r\n", n, raw, mv, ua, n < 10 ? "SETTLE" : "ZERO");
        if (n >= 10) sum += ua;
        if (++n == 20) {
          offset = sum / 10;
          status = set_bias(cfg, 100);
          if (status != AD5940ERR_OK) return status;
          printf("# offset_uA=%.6f set_mV=100\r\n", offset);
          break; // discard FIFO words acquired before the change
        }
      } else {
        printf("%u,100,%u,%.6f,%.6f,%.6f,%s\r\n", n, raw, mv, ua, ua-offset,
               n < 30 ? "SETTLE" : "RUN");
        if (++n == 30) printf("# READY verify VDS and VGS with DMM\r\n");
      }
    }
  }
}
#else
static AD5940Err sweep(AppAMPCfg_Type *cfg)
{
  float rtia = cfg->RtiaCalValue.Magnitude;
  if (!(rtia > 0 && rtia < 1e6f)) return AD5940ERR_APPERROR;
  AD5940Err status = set_bias(cfg, 0);
  if (status != AD5940ERR_OK) return status;
  printf("# sweep,load_kohm=9.96,rtia_ohm=%.3f,settle=%u,average=%u\r\n",
         rtia, SETTLE, AVERAGE);
  printf("step,set_mV,index,adc_raw,adc_mV,current_uA\r\n");
  printf("# AVG,step,set_mV,mean_uA,zero_uA,corrected_uA,ideal_uA,error_uA\r\n");
  status = AppAMPCtrl(AMPCTRL_START, 0);
  if (status != AD5940ERR_OK) return status;
  float offset = 0;
  for (unsigned step = 0; step < STEPS; ++step) {
    unsigned mv = bias_mv[step];
    if (step) {
      status = set_bias(cfg, mv);
      if (status != AD5940ERR_OK) return status;
    }
    printf("# STEP %u set_mV=%u\r\n", step, mv);
    float sum = 0;
    for (unsigned n = 0; n < SETTLE + AVERAGE;) {
      if (!AD5940_GetMCUIntFlag()) continue;
      AD5940_ClrMCUIntFlag();
      uint32_t count = APPBUFF_SIZE;
      status = AppAMPISR(AppBuff, &count);
      if (status != AD5940ERR_OK) return status;
      // Any surplus words predate the next DAC update.
      for (unsigned i = 0; i < count && n < SETTLE + AVERAGE; ++i, ++n) {
        unsigned raw = AppBuff[i] & 0xffffu;
        float current = AppAMPCalcCurrent(raw);
        printf("%u,%u,%u,%u,%.6f,%.6f\r\n", step, mv, n, raw,
               AppAMPCalcVoltage(raw)*1000.0f, current);
        if (n >= SETTLE) {
          if (raw == 0 || raw == 65535) return AD5940ERR_APPERROR;
          sum += current;
        }
      }
    }
    float mean = sum / AVERAGE;
    if (step == 0) offset = mean;
    float ideal = mv / 9.96f;
    printf("AVG,%u,%u,%.6f,%.6f,%.6f,%.6f,%.6f\r\n",
           step, mv, mean, offset, mean-offset, ideal, mean-offset-ideal);
  }
  return AppAMPCtrl(AMPCTRL_STOPNOW, 0);
}

#endif

void AD5940_Main(void)
{
  AppAMPCfg_Type *cfg;
  AD5940Err status = AD5940PlatformCfg();
  if (status != AD5940ERR_OK) goto fail;
  AD5940AMPStructInit();
  status = AppAMPGetCfg(&cfg);
  if (status != AD5940ERR_OK) goto fail;
  status = AppAMPInit(AppBuff, APPBUFF_SIZE);
  if (status != AD5940ERR_OK) goto fail;
#ifdef FET100
  status = measure_fet(cfg);
#else
  status = sweep(cfg);
  if (status == AD5940ERR_OK) {
    printf("# DONE set_mV=0; URST to repeat\r\n");
    for (;;) __WFI();
  }
#endif
  AppAMPCtrl(AMPCTRL_SHUTDOWN, 0);
fail:
  printf("# AFE error %d\r\n", (int)status);
  for (;;) __WFI();
}
