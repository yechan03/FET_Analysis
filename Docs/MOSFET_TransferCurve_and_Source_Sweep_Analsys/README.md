# HEF4007UBF NMOS 전달 특성과 Source 전압 제어

AD5941으로 Gate와 Source의 설정값을 각각 바꾸면서 드레인–소스 전압(VDS)을 유지할 수 있는지 확인했다.
같은 NMOS에서 Gate를 올리는 실험과 Source를 올렸다가 내리는 실험을 진행하고, 두 경우의 채널 전류 변화를 비교했다.

[분석 엑셀](FET_특성조사.xlsx) · [전달 특성 및 gm 그래프](../../results/HEF4007_V8_100136.png) · [프로젝트 개요](../../README.md)

## 측정 회로

ADICUP3029가 SPI로 AD5941을 제어한다. 전원공급기 CH1은 칩의 VDD에 5 V를 공급하고 CH2는 분리했다.
Gate 전압은 CE0에서 인가하고, AIN2와 SE0 사이의 전압차를 일정하게 유지하면서 Source 쪽에서 전류를 읽었다.

```text
AD5941                                     HEF4007UBF · NMOS 2

LPDAC VBIAS → PA → CE0 ─── 9.96 kΩ ─────── Gate   (3)
HSDAC → 여기 증폭기 → AIN2 ─────────────── Drain  (5)
                                             ↓ ID
ADC ← HSTIA ← SE0 ──────────────────────── Source (4)
        ↑
    LPDAC VZERO

CH1 +5 V ───────────────────────────────── VDD    (14)
CH1 (−) ─── AD5941 AGND ────────────────── VSS    (7)
```

| 연결점 | 소자 핀 | 동작 |
| --- | --- | --- |
| CE0 · 빨간 클립 | 3번 Gate | PA를 전압 버퍼로 사용해 VBIAS를 직렬저항을 거쳐 전달 |
| AIN2 · P7의 9번 | 5번 Drain | D 스위치로 구동하고 P 스위치로 전압 감지 |
| SE0 · 초록 클립 | 4번 Source | N 스위치로 전압 감지, T 스위치로 전류를 HSTIA에 전달 |
| 공통 GND | 7번 VSS, 6·10번 미사용 Gate | CH1 음극과 보드 AGND를 연결 |

Source 4번은 VZERO를 기준으로 동작하므로 GND에 직결하지 않는다. RE0와 DE0는 미연결 상태로 둔다.
저항 단독 시험에서 AIN2와 SE0 사이에 사용한 부하는 제거한다. 위 회로의 9.96 kΩ은 Gate 직렬저항이다.

## 실험 순서

| 항목 | V8 · Gate Sweep | V9 · Source Sweep |
| --- | --- | --- |
| 확인할 동작 | Gate 전압에 따른 전달 특성과 gm | Gate 구동 전압 유지, Drain 추종 및 전류 복귀 |
| Gate 설정 | 0.40 → 2.10 → 0.40 V | 측정 구간에서 1.90 V 고정 |
| Source 설정 | 0.475 V 고정 | 0.475 → 0.81875 → 0.475 V, 간격 68.75 mV |
| VDS 목표 | 50 mV | 50 mV |
| 기록 | 상승 14점과 복귀 1점, 총 150개 | 상승·하강 11점, 총 110개 |
| 코드 | [mos_transfer.h](../../mos_transfer.h) | [mos_source.h](../../mos_source.h) |

두 실험 모두 낮은 Gate 전압에서 VDS와 OFF 기준 전류를 먼저 확인한다. 각 단계에서 첫 판독값은 안정화 확인에 쓰고 이후 10개를 기록한다.
V9에서 Source 전압을 올리면 VGS는 감소하고, Drain 전압은 VDS를 유지하기 위해 Source와 함께 상승한다.

## 빌드와 실행

[저장소 루트](../../)에서 실험에 해당하는 명령 하나를 실행한다. 실험 당시 환경은 Keil MDK 5.43, Arm Compiler 6.24, ADuCM302x_DFP 3.2.0, CMSIS 6.4.0이다.

```powershell
# V8 → build/mos_transfer/mos_transfer_v8.hex
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\build.ps1 -MosTransfer

# V9 → build/mos_source/mos_source_v9.hex
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\build.ps1 -MosSource
```

1. 전원을 끈 상태에서 배선을 확인한다. VS Code 기본 빌드인 `-Fet`은 이전 외부 Gate 제어 실험용이다.
2. 보드와 소자에 전원을 공급하고 선택한 HEX를 DAPLINK에 복사한다. 기존 MCU 펌웨어가 교체되며 기록 직후 측정이 시작될 수 있다.
3. 아래 명령에서 COM 포트를 맞춘 뒤 모니터를 열고 URST를 눌러 처음부터 기록한다.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\monitor.ps1 -Port COM3
```

UART는 230400 baud, 8N1이다. `build/uart_*.log`에서 V8은 `MOS_TRANSFER DONE`, V9는 `MOS_SOURCE DONE`을 확인한다.
`STOP`이 나오면 직전의 `FAIL` 또는 `RANGE` 행과 배선을 확인한다. 종료 시 AFE가 리셋되므로 설정 전압이 유지되지 않는다.

## 결과와 해석

- **V8** — 최대 ΔID는 42.418 µA, 최대 구간 gm은 128.2 µS였다. 상승 마지막 5점의 회귀선으로 추정한 유효 문턱전압은 약 1.267 V였다.
- **V9** — Source가 약 345 mV 상승하는 동안 전체 샘플의 CE0 변동폭은 0.22 mV, 추정 VDS 범위는 50.27~50.40 mV였다. ΔID는 시작 17.857 µA에서 최고 Source 설정 시 0.185 µA로 줄었고 복귀 후 17.794 µA였다.

엑셀에서 V8은 `TransferCurve`와 `samples`, V9는 `SourceSweep`과 `V9_samples`에서 요약과 원시 데이터를 확인할 수 있다.

- `VGS ≈ VCE0 − VSE0`. CE0는 Gate 직렬저항 앞의 전압이다. VDS는 SE0와 AIN2 사이의 차동 판독을 사용한다.
- `ΔID = (TIA_OFF − TIA) / RTIA`. 공칭 RTIA 1 kΩ을 사용한 OFF 기준 변화량이다. 절대 전류 정확도는 별도 교정이 필요하다.
- `gm ≈ (ID₂ − ID₁) / (VGS₂ − VGS₁)`. V8의 복귀점은 기울기와 문턱전압 추정에서 제외했다.

이 결과는 시험 범위에서 Gate와 Source를 개별 설정하면서 VDS를 유지할 수 있음을 보여준다. 세 단자의 절대전압을 모두 독립적으로 바꾼 실험은 아니다.

## 이전 실험과의 차이

초기 [FET100 실험](../../results/20261222_FET100/)은 CH2로 Gate 전압을 조절하고 RE0와 SE0의 전위차를 100 mV로 설정했다.
이때 사용한 공칭 RTIA는 2 kΩ이다. 초기 영점과 이득을 V8·V9의 전류 환산에 그대로 적용하지 않는다.
[저항 부하 시험 배선도](../../results/hsdc/HSDC_wiring.pdf)는 MOSFET 연결 전 전압 경로를 확인할 때 사용했다.
